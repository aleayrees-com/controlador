#include "TunerCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>

namespace stomper {
namespace {

constexpr const char* noteNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr double pi = 3.14159265358979323846;
constexpr double monoFallbackConfidenceThreshold = 0.90;
constexpr double laneFallbackMinConfidence = 0.96;
constexpr double laneFallbackMaxSecondConfidence = 0.35;
constexpr double laneFallbackMaxMatchedSecondConfidence = 0.45;
constexpr double resonanceFallbackMinEnergy = 0.32;
constexpr double resonanceFallbackMaxSecondConfidence = 1.05;
constexpr double resonanceFallbackMaxNonHarmonicConfidence = 0.50;
constexpr double resonanceFallbackMinHarmonicConfidence = 0.40;
constexpr double weakGStrumMinConfidence = 0.12;
constexpr double weakGStrumMinEnergy = 0.035;
constexpr double weakGStrumSignalRatioScale = 0.35;
constexpr int lowResonanceMaxMidi = 45;
constexpr int thirdHarmonicMidiDistance = 19;
constexpr int guitarGMidi = 55;

bool isFinitePositive(double value) {
  return std::isfinite(value) && value > 0.0;
}

double calculateRms(const float* buffer, int bufferSize) {
  double sum = 0.0;
  for (int i = 0; i < bufferSize; ++i) {
    sum += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
  }
  return std::sqrt(sum / static_cast<double>(bufferSize));
}

double parabolicInterpolate(const std::vector<double>& values, int index, int maxIndex) {
  const double left = index > 1 ? values[static_cast<std::size_t>(index - 1)] : values[static_cast<std::size_t>(index)];
  const double center = values[static_cast<std::size_t>(index)];
  const double right = index + 1 <= maxIndex ? values[static_cast<std::size_t>(index + 1)] : values[static_cast<std::size_t>(index)];
  const double denominator = left - (2.0 * center) + right;

  if (!std::isfinite(left) || !std::isfinite(center) || !std::isfinite(right) || std::abs(denominator) < 0.000000000001) {
    return static_cast<double>(index);
  }

  return static_cast<double>(index) + ((left - right) / (2.0 * denominator));
}

std::optional<PitchInfo> calculateYinCandidate(const float* buffer, int bufferSize, double sampleRate, const TunerOptions& options, double rms) {
  const int analysisSize = std::min(bufferSize, options.analysisSize);
  const int minLag = std::max(2, static_cast<int>(std::floor(sampleRate / options.maxFrequency)));
  const int maxLag = std::min({bufferSize - 2, analysisSize - 2, static_cast<int>(std::ceil(sampleRate / options.minFrequency))});

  if (maxLag <= minLag) {
    return std::nullopt;
  }

  std::vector<double> differences(static_cast<std::size_t>(maxLag + 1), 0.0);
  for (int lag = 1; lag <= maxLag; ++lag) {
    double sum = 0.0;
    const int limit = analysisSize - lag;
    for (int i = 0; i < limit; ++i) {
      const double delta = static_cast<double>(buffer[i]) - static_cast<double>(buffer[i + lag]);
      sum += delta * delta;
    }
    differences[static_cast<std::size_t>(lag)] = sum;
  }

  std::vector<double> normalized(static_cast<std::size_t>(maxLag + 1), 1.0);
  double runningSum = 0.0;
  for (int lag = 1; lag <= maxLag; ++lag) {
    runningSum += differences[static_cast<std::size_t>(lag)];
    normalized[static_cast<std::size_t>(lag)] = runningSum > 0.0 ? (differences[static_cast<std::size_t>(lag)] * static_cast<double>(lag)) / runningSum : 1.0;
  }

  int selectedLag = -1;
  for (int lag = minLag; lag <= maxLag; ++lag) {
    if (normalized[static_cast<std::size_t>(lag)] < options.yinThreshold) {
      while (lag + 1 <= maxLag && normalized[static_cast<std::size_t>(lag + 1)] < normalized[static_cast<std::size_t>(lag)]) {
        ++lag;
      }
      selectedLag = lag;
      break;
    }
  }

  if (selectedLag < 0) {
    double bestValue = std::numeric_limits<double>::infinity();
    for (int lag = minLag; lag <= maxLag; ++lag) {
      const double value = normalized[static_cast<std::size_t>(lag)];
      if (value < bestValue) {
        bestValue = value;
        selectedLag = lag;
      }
    }
  }

  const double refinedLag = parabolicInterpolate(normalized, selectedLag, maxLag);
  const double frequency = sampleRate / refinedLag;
  if (!isFinitePositive(frequency)) {
    return std::nullopt;
  }

  const double confidence = std::max(0.0, std::min(1.0, 1.0 - normalized[static_cast<std::size_t>(selectedLag)]));
  return PitchInfo{frequency, confidence, confidence, rms};
}

double frequencyForMidi(int midi, double concertA) {
  return concertA * std::pow(2.0, static_cast<double>(midi - 69) / 12.0);
}

std::string labelForMidi(int midi) {
  const int noteIndex = ((midi % 12) + 12) % 12;
  const int octave = (midi / 12) - 1;
  return std::string(noteNames[noteIndex]) + std::to_string(octave);
}

TuningString makeString(int midi, double concertA) {
  const int noteIndex = ((midi % 12) + 12) % 12;
  TuningString string;
  string.name = noteNames[noteIndex];
  string.label = labelForMidi(midi);
  string.midi = midi;
  string.frequency = frequencyForMidi(midi, concertA);
  return string;
}

std::array<int, 6> profileMidiNotes(TuningProfile profile) {
  switch (profile) {
    case TuningProfile::Bass4Standard: return {28, 33, 38, 43, -1, -1};
    case TuningProfile::Bass5Standard: return {23, 28, 33, 38, 43, -1};
    case TuningProfile::Auto:
    case TuningProfile::GuitarStandard:
    default: return {40, 45, 50, 55, 59, 64};
  }
}

double goertzelPowerAt(const float* buffer, int bufferSize, double sampleRate, double frequency) {
  if (buffer == nullptr || bufferSize <= 0 || !isFinitePositive(sampleRate) || !isFinitePositive(frequency) || frequency >= sampleRate * 0.48) {
    return 0.0;
  }

  const double omega = (2.0 * pi * frequency) / sampleRate;
  const double coefficient = 2.0 * std::cos(omega);
  double previous = 0.0;
  double previous2 = 0.0;

  for (int i = 0; i < bufferSize; ++i) {
    const double sample = static_cast<double>(buffer[i]);
    const double current = sample + (coefficient * previous) - previous2;
    previous2 = previous;
    previous = current;
  }

  const double power = (previous2 * previous2) + (previous * previous) - (coefficient * previous * previous2);
  const double denominator = static_cast<double>(bufferSize) * static_cast<double>(bufferSize);
  return std::max(0.0, power / denominator);
}

struct PolyCandidate {
  int cents = 0;
  double score = 0.0;
};

PolyCandidate analyseStringCandidate(const float* buffer,
                                     int bufferSize,
                                     double sampleRate,
                                     const TuningString& string,
                                     const TunerOptions& monoOptions,
                                     const PolyTunerOptions& polyOptions) {
  PolyCandidate best;
  const int fineStep = std::max(1, polyOptions.centsStep);
  const int coarseStep = std::max(4, fineStep * 4);
  const int range = std::max(coarseStep, polyOptions.centsRange);

  const auto scoreAt = [&](int cents) {
    const double frequency = string.frequency * std::pow(2.0, static_cast<double>(cents) / 1200.0);
    const double fundamental = goertzelPowerAt(buffer, bufferSize, sampleRate, frequency);
    const double second = frequency * 2.0 <= monoOptions.maxFrequency ? goertzelPowerAt(buffer, bufferSize, sampleRate, frequency * 2.0) : 0.0;
    const double third = frequency * 3.0 <= monoOptions.maxFrequency ? goertzelPowerAt(buffer, bufferSize, sampleRate, frequency * 3.0) : 0.0;
    return fundamental + std::min(second * 0.32, fundamental * 1.20) + std::min(third * 0.18, fundamental * 0.80);
  };

  for (int cents = -range; cents <= range; cents += coarseStep) {
    const double score = scoreAt(cents);
    if (score > best.score) {
      best.score = score;
      best.cents = cents;
    }
  }

  const int fineStart = std::max(-range, best.cents - coarseStep);
  const int fineEnd = std::min(range, best.cents + coarseStep);
  for (int cents = fineStart; cents <= fineEnd; cents += fineStep) {
    const double score = scoreAt(cents);
    if (score > best.score) {
      best.score = score;
      best.cents = cents;
    }
  }

  return best;
}

struct ProfileAnalysis {
  TuningProfile profile = TuningProfile::GuitarStandard;
  std::vector<PolyStringState> strings;
  int activeCount = 0;
  double totalConfidence = 0.0;
  double strongestScore = 0.0;
  double secondScore = 0.0;
};

ProfileAnalysis analyseProfile(const float* buffer,
                               int bufferSize,
                               double sampleRate,
                               TuningProfile profile,
                               const TunerOptions& monoOptions,
                               const PolyTunerOptions& polyOptions,
                               double rms) {
  ProfileAnalysis analysis;
  analysis.profile = profile;
  const auto strings = stringsForProfile(profile, monoOptions.concertA);
  std::vector<PolyCandidate> candidates;
  candidates.reserve(strings.size());

  for (const auto& string : strings) {
    candidates.push_back(analyseStringCandidate(buffer, bufferSize, sampleRate, string, monoOptions, polyOptions));
  }

  for (const auto& candidate : candidates) {
    if (candidate.score > analysis.strongestScore) {
      analysis.secondScore = analysis.strongestScore;
      analysis.strongestScore = candidate.score;
    } else if (candidate.score > analysis.secondScore) {
      analysis.secondScore = candidate.score;
    }
  }

  const double totalScore = std::accumulate(candidates.begin(), candidates.end(), 0.0, [](double sum, const PolyCandidate& candidate) {
    return sum + candidate.score;
  });

  std::vector<bool> strictActive(candidates.size(), false);
  int strictActiveCount = 0;
  for (std::size_t i = 0; i < candidates.size(); ++i) {
    const auto& candidate = candidates[i];
    const double confidence = analysis.strongestScore > 0.0 ? candidate.score / analysis.strongestScore : 0.0;
    const double signalRatio = rms > 0.0 ? candidate.score / (rms * rms) : 0.0;
    strictActive[i] = confidence >= polyOptions.minStringConfidence && signalRatio >= polyOptions.minSignalRatio;
    if (strictActive[i]) {
      ++strictActiveCount;
    }
  }

  analysis.strings.reserve(strings.size());
  for (std::size_t i = 0; i < strings.size(); ++i) {
    const auto& candidate = candidates[i];
    const double confidence = analysis.strongestScore > 0.0 ? candidate.score / analysis.strongestScore : 0.0;
    const double signalRatio = rms > 0.0 ? candidate.score / (rms * rms) : 0.0;
    const double energy = totalScore > 0.0 ? candidate.score / totalScore : 0.0;
    const bool weakGInFullStrum = profile == TuningProfile::GuitarStandard
      && strings[i].midi == guitarGMidi
      && strictActiveCount >= 4
      && confidence >= weakGStrumMinConfidence
      && energy >= weakGStrumMinEnergy
      && signalRatio >= polyOptions.minSignalRatio * weakGStrumSignalRatioScale;
    const bool active = strictActive[i] || weakGInFullStrum;
    PolyStringState stringState;
    stringState.string = strings[i];
    stringState.active = active;
    stringState.energy = energy;
    stringState.confidence = confidence;
    stringState.cents = candidate.cents;
    stringState.absCents = std::abs(candidate.cents);
    stringState.direction = candidate.cents == 0 ? "center" : candidate.cents > 0 ? "sharp" : "flat";
    stringState.inTune = active && stringState.absCents <= inTuneCents;
    if (active) {
      ++analysis.activeCount;
      analysis.totalConfidence += confidence;
    }
    analysis.strings.push_back(stringState);
  }

  return analysis;
}

ProfileAnalysis chooseProfile(const float* buffer,
                              int bufferSize,
                              double sampleRate,
                              const TunerOptions& monoOptions,
                              const PolyTunerOptions& polyOptions,
                              double rms) {
  if (polyOptions.profile != TuningProfile::Auto) {
    return analyseProfile(buffer, bufferSize, sampleRate, polyOptions.profile, monoOptions, polyOptions, rms);
  }

  auto best = analyseProfile(buffer, bufferSize, sampleRate, TuningProfile::GuitarStandard, monoOptions, polyOptions, rms);
  for (const auto profile : {TuningProfile::Bass4Standard, TuningProfile::Bass5Standard}) {
    auto candidate = analyseProfile(buffer, bufferSize, sampleRate, profile, monoOptions, polyOptions, rms);
    const double candidateScore = static_cast<double>(candidate.activeCount) * 10.0 + candidate.totalConfidence;
    const double bestScore = static_cast<double>(best.activeCount) * 10.0 + best.totalConfidence;
    if (candidateScore > bestScore) {
      best = std::move(candidate);
    }
  }

  return best;
}

bool monoNoteMatchesProfileString(const TunerState& mono, const std::vector<PolyStringState>& strings) {
  if (!mono.active || !mono.note) {
    return false;
  }

  return std::any_of(strings.begin(), strings.end(), [&](const PolyStringState& stringState) {
    return stringState.string.midi == mono.note->midi;
  });
}

bool collapseToMonoString(PolyTunerState& state, const TunerState& mono) {
  if (!mono.active || !mono.note) {
    return false;
  }

  const bool matched = std::any_of(state.strings.begin(), state.strings.end(), [&](const PolyStringState& stringState) {
    return stringState.string.midi == mono.note->midi;
  });
  if (!matched) {
    return false;
  }

  for (auto& stringState : state.strings) {
    const bool isMonoString = stringState.string.midi == mono.note->midi;
    stringState.active = isMonoString;
    stringState.energy = isMonoString ? 1.0 : 0.0;
    stringState.confidence = isMonoString ? mono.confidence : 0.0;
    stringState.cents = isMonoString ? mono.note->cents : 0;
    stringState.absCents = isMonoString ? mono.note->absCents : 0;
    stringState.direction = isMonoString ? mono.note->direction : "center";
    stringState.inTune = isMonoString && mono.note->inTune;
  }

  state.activeStringCount = 1;
  return true;
}

const PolyStringState* strongestActiveString(const std::vector<PolyStringState>& strings, double& secondConfidence) {
  const PolyStringState* best = nullptr;
  secondConfidence = 0.0;
  for (const auto& stringState : strings) {
    if (!stringState.active) {
      continue;
    }

    if (best == nullptr || stringState.confidence > best->confidence) {
      if (best != nullptr) {
        secondConfidence = best->confidence;
      }
      best = &stringState;
    } else if (stringState.confidence > secondConfidence) {
      secondConfidence = stringState.confidence;
    }
  }

  return best;
}

bool monoNoteMatchesString(const TunerState& mono, const PolyStringState& stringState) {
  return mono.active && mono.note && mono.note->midi == stringState.string.midi;
}

const PolyStringState* activeStringByMidi(const std::vector<PolyStringState>& strings, int midi) {
  const PolyStringState* best = nullptr;
  for (const auto& stringState : strings) {
    if (!stringState.active || stringState.string.midi != midi) {
      continue;
    }

    if (best == nullptr || stringState.confidence > best->confidence) {
      best = &stringState;
    }
  }
  return best;
}

const PolyStringState* stringByMidi(const std::vector<PolyStringState>& strings, int midi) {
  auto it = std::find_if(strings.begin(), strings.end(), [midi](const PolyStringState& stringState) {
    return stringState.string.midi == midi;
  });
  return it != strings.end() ? &(*it) : nullptr;
}

bool hasThirdHarmonicLane(const PolyStringState& stringState, const std::vector<PolyStringState>& strings) {
  const auto* harmonic = stringByMidi(strings, stringState.string.midi + thirdHarmonicMidiDistance);
  return harmonic != nullptr && harmonic->confidence >= resonanceFallbackMinHarmonicConfidence;
}

bool hasStrongNonHarmonicLane(const PolyStringState& stringState, const std::vector<PolyStringState>& strings) {
  const int harmonicMidi = stringState.string.midi + thirdHarmonicMidiDistance;
  return std::any_of(strings.begin(), strings.end(), [&](const PolyStringState& candidate) {
    return candidate.active
      && candidate.string.midi != stringState.string.midi
      && candidate.string.midi != harmonicMidi
      && candidate.confidence >= resonanceFallbackMaxNonHarmonicConfidence;
  });
}

bool isLowStringHarmonicResonance(const PolyStringState* strongestString,
                                  const std::vector<PolyStringState>& strings,
                                  double secondConfidence) {
  return strongestString != nullptr
    && strongestString->string.midi <= lowResonanceMaxMidi
    && strongestString->confidence >= laneFallbackMinConfidence
    && strongestString->energy >= resonanceFallbackMinEnergy
    && secondConfidence <= resonanceFallbackMaxSecondConfidence
    && hasThirdHarmonicLane(*strongestString, strings)
    && !hasStrongNonHarmonicLane(*strongestString, strings);
}

bool isMonoLowStringHarmonicResonance(const TunerState& mono,
                                      const std::vector<PolyStringState>& strings,
                                      double secondConfidence) {
  if (!mono.active || !mono.note || mono.note->midi > lowResonanceMaxMidi || mono.confidence < monoFallbackConfidenceThreshold) {
    return false;
  }

  const auto* monoString = activeStringByMidi(strings, mono.note->midi);
  if (monoString == nullptr
      || monoString->confidence < 0.70
      || monoString->energy < resonanceFallbackMinEnergy
      || secondConfidence > resonanceFallbackMaxSecondConfidence) {
    return false;
  }

  return hasThirdHarmonicLane(*monoString, strings) && !hasStrongNonHarmonicLane(*monoString, strings);
}

TunerState stateFromPolyString(const PolyStringState& stringState, double concertA, double rms) {
  const double frequency = stringState.string.frequency * std::pow(2.0, static_cast<double>(stringState.cents) / 1200.0);
  TunerState state;
  state.active = true;
  state.frequency = frequency;
  state.clarity = stringState.confidence;
  state.confidence = stringState.confidence;
  state.rms = rms;
  state.note = frequencyToNote(frequency, concertA);
  return state;
}

} // namespace

std::optional<NoteInfo> frequencyToNote(double frequency, double concertA) {
  if (!isFinitePositive(frequency) || !isFinitePositive(concertA)) {
    return std::nullopt;
  }

  const int midi = static_cast<int>(std::round(12.0 * std::log2(frequency / concertA) + 69.0));
  const int noteIndex = ((midi % 12) + 12) % 12;
  const int octave = (midi / 12) - 1;
  const double targetFrequency = concertA * std::pow(2.0, static_cast<double>(midi - 69) / 12.0);
  const int cents = static_cast<int>(std::round(1200.0 * std::log2(frequency / targetFrequency)));
  const int absCents = std::abs(cents);

  NoteInfo note;
  note.name = noteNames[noteIndex];
  note.octave = octave;
  note.label = note.name + std::to_string(octave);
  note.midi = midi;
  note.frequency = frequency;
  note.targetFrequency = targetFrequency;
  note.cents = cents;
  note.absCents = absCents;
  note.direction = cents == 0 ? "center" : cents > 0 ? "sharp" : "flat";
  note.inTune = absCents <= inTuneCents;
  return note;
}

std::vector<TuningString> stringsForProfile(TuningProfile profile, double concertA) {
  const auto midis = profileMidiNotes(profile == TuningProfile::Auto ? TuningProfile::GuitarStandard : profile);
  std::vector<TuningString> strings;
  strings.reserve(midis.size());
  for (const int midi : midis) {
    if (midi >= 0) {
      strings.push_back(makeString(midi, concertA));
    }
  }
  return strings;
}

int dominantInputChannelIndex(const float* const* inputChannelData, int numInputChannels, int numSamples) {
  if (inputChannelData == nullptr || numInputChannels <= 0 || numSamples <= 0) {
    return -1;
  }

  int bestChannel = -1;
  double bestEnergy = 0.0;
  for (int channel = 0; channel < numInputChannels; ++channel) {
    const auto* input = inputChannelData[channel];
    if (input == nullptr) {
      continue;
    }

    double energy = 0.0;
    for (int sample = 0; sample < numSamples; ++sample) {
      energy += static_cast<double>(input[sample]) * static_cast<double>(input[sample]);
    }

    if (energy > bestEnergy) {
      bestEnergy = energy;
      bestChannel = channel;
    }
  }

  return bestChannel;
}

int selectTunerInputChannelIndex(const float* const* inputChannelData, int numInputChannels, int numSamples, int preferredInputChannel) {
  if (inputChannelData == nullptr || numInputChannels <= 0 || numSamples <= 0) {
    return -1;
  }

  if (preferredInputChannel >= 0) {
    return preferredInputChannel < numInputChannels && inputChannelData[preferredInputChannel] != nullptr ? preferredInputChannel : -1;
  }

  return dominantInputChannelIndex(inputChannelData, numInputChannels, numSamples);
}

float tunerAnalysisGainForPeak(float peak) {
  if (!std::isfinite(peak) || peak <= 0.0f) {
    return 1.0f;
  }

  constexpr float targetPeak = 0.18f;
  constexpr float maxGain = 64.0f;
  if (peak >= targetPeak) {
    return 1.0f;
  }
  return std::clamp(targetPeak / peak, 1.0f, maxGain);
}

std::optional<PitchInfo> detectPitch(const float* buffer, int bufferSize, double sampleRate, const TunerOptions& options) {
  if (buffer == nullptr || bufferSize <= 0 || !isFinitePositive(sampleRate)) {
    return std::nullopt;
  }

  const double rms = calculateRms(buffer, bufferSize);
  if (rms < options.rmsThreshold) {
    return std::nullopt;
  }

  const auto candidate = calculateYinCandidate(buffer, bufferSize, sampleRate, options, rms);
  if (!candidate || candidate->confidence < options.clarityThreshold) {
    return std::nullopt;
  }

  return candidate;
}

TunerState getTunerState(const float* buffer, int bufferSize, double sampleRate, const TunerOptions& options) {
  const auto pitch = detectPitch(buffer, bufferSize, sampleRate, options);
  if (!pitch) {
    return {};
  }

  TunerState state;
  state.active = true;
  state.frequency = pitch->frequency;
  state.clarity = pitch->clarity;
  state.confidence = pitch->confidence;
  state.rms = pitch->rms;
  state.note = frequencyToNote(pitch->frequency, options.concertA);
  return state;
}

TunerState getStableMonoTunerState(const float* buffer,
                                   int bufferSize,
                                   double sampleRate,
                                   const TunerOptions& monoOptions,
                                   const PolyTunerOptions& polyOptions) {
  const auto poly = getPolyTunerState(buffer, bufferSize, sampleRate, monoOptions, polyOptions);
  if (poly.fallbackMono && poly.mono.active && poly.mono.note) {
    return poly.mono;
  }

  return getTunerState(buffer, bufferSize, sampleRate, monoOptions);
}

PolyTunerState getPolyTunerState(const float* buffer,
                                 int bufferSize,
                                 double sampleRate,
                                 const TunerOptions& monoOptions,
                                 const PolyTunerOptions& polyOptions) {
  PolyTunerState state;
  if (buffer == nullptr || bufferSize <= 0 || !isFinitePositive(sampleRate)) {
    return state;
  }

  const double rms = calculateRms(buffer, bufferSize);
  if (rms < monoOptions.rmsThreshold) {
    state.profile = polyOptions.profile == TuningProfile::Auto ? TuningProfile::GuitarStandard : polyOptions.profile;
    for (const auto& string : stringsForProfile(state.profile, monoOptions.concertA)) {
      PolyStringState stringState;
      stringState.string = string;
      state.strings.push_back(stringState);
    }
    return state;
  }

  auto analysis = chooseProfile(buffer, bufferSize, sampleRate, monoOptions, polyOptions, rms);
  state.active = analysis.activeCount > 0;
  state.profile = analysis.profile;
  state.strings = std::move(analysis.strings);
  state.activeStringCount = analysis.activeCount;

  const double dominance = analysis.secondScore > 0.0
    ? analysis.strongestScore / analysis.secondScore
    : std::numeric_limits<double>::infinity();
  const bool singleDominant = analysis.activeCount <= 1
    || (analysis.activeCount <= 2 && dominance >= polyOptions.dominanceRatio);
  const auto mono = getTunerState(buffer, bufferSize, sampleRate, monoOptions);
  const bool monoMatchesActiveString = mono.active && mono.note && monoNoteMatchesProfileString(mono, state.strings);
  const bool harmonicSingle = analysis.activeCount <= 3
    && dominance >= polyOptions.dominanceRatio
    && mono.confidence >= 0.74
    && monoMatchesActiveString;
  const bool laneSingle = analysis.activeCount <= 3
    && dominance >= polyOptions.dominanceRatio;
  const bool trustworthyMono = mono.active
    && mono.note
    && (mono.confidence >= monoFallbackConfidenceThreshold || monoMatchesActiveString);
  if ((singleDominant || harmonicSingle || laneSingle) && trustworthyMono) {
    if (collapseToMonoString(state, mono)) {
      state.mono = mono;
      state.fallbackMono = true;
      state.active = true;
    }
  } else if (analysis.activeCount >= 2 && analysis.activeCount <= 3) {
    double secondConfidence = 0.0;
    const auto* strongestString = strongestActiveString(state.strings, secondConfidence);
    const bool monoMatchesStrongestString = strongestString != nullptr && monoNoteMatchesString(mono, *strongestString);
    const bool lowStringResonance = isLowStringHarmonicResonance(strongestString, state.strings, secondConfidence);
    const double maxSecondConfidence = monoMatchesStrongestString
      ? laneFallbackMaxMatchedSecondConfidence
      : lowStringResonance ? resonanceFallbackMaxSecondConfidence : laneFallbackMaxSecondConfidence;
    if (isMonoLowStringHarmonicResonance(mono, state.strings, secondConfidence)) {
      if (collapseToMonoString(state, mono)) {
        state.mono = mono;
        state.fallbackMono = true;
        state.active = true;
      }
    } else if (strongestString != nullptr
        && strongestString->confidence >= laneFallbackMinConfidence
        && secondConfidence <= maxSecondConfidence) {
      const auto fallback = stateFromPolyString(*strongestString, monoOptions.concertA, rms);
      if (collapseToMonoString(state, fallback)) {
        state.mono = fallback;
        state.fallbackMono = true;
        state.active = true;
      }
    }
  } else if (analysis.activeCount >= 4 && analysis.activeCount <= 6) {
    double secondConfidence = 0.0;
    const auto* strongestString = strongestActiveString(state.strings, secondConfidence);
    if (isMonoLowStringHarmonicResonance(mono, state.strings, secondConfidence)) {
      if (collapseToMonoString(state, mono)) {
        state.mono = mono;
        state.fallbackMono = true;
        state.active = true;
      }
    } else if (isLowStringHarmonicResonance(strongestString, state.strings, secondConfidence)) {
      const auto fallback = stateFromPolyString(*strongestString, monoOptions.concertA, rms);
      if (collapseToMonoString(state, fallback)) {
        state.mono = fallback;
        state.fallbackMono = true;
        state.active = true;
      }
    }
  }

  return state;
}

} // namespace stomper
