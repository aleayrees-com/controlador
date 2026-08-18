#include "AbletonBridgePacket.h"
#include "AppConfig.h"
#include "AudioInputDiagnostics.h"
#include "TapTempo.h"
#include "TunerCore.h"
#include "UiConfig.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef STOMPER_TEST_FIXTURE_DIR
#define STOMPER_TEST_FIXTURE_DIR ""
#endif

namespace {

struct WavFixture {
  int sampleRate = 0;
  int channels = 0;
  int bitsPerSample = 0;
  std::vector<std::vector<float>> samplesByChannel;
};

void require(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

std::uint16_t readLe16(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
}

std::uint32_t readLe32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return static_cast<std::uint32_t>(bytes[offset])
    | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8)
    | (static_cast<std::uint32_t>(bytes[offset + 2]) << 16)
    | (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

std::string chunkId(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return std::string(reinterpret_cast<const char*>(bytes.data() + offset), 4);
}

std::int32_t readSigned24(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  std::int32_t value = static_cast<std::int32_t>(bytes[offset])
    | (static_cast<std::int32_t>(bytes[offset + 1]) << 8)
    | (static_cast<std::int32_t>(bytes[offset + 2]) << 16);
  if ((value & 0x00800000) != 0) {
    value |= static_cast<std::int32_t>(0xff000000);
  }
  return value;
}

float decodePcmSample(const std::vector<std::uint8_t>& bytes, std::size_t offset, int bitsPerSample) {
  if (bitsPerSample == 16) {
    const auto value = static_cast<std::int16_t>(readLe16(bytes, offset));
    return static_cast<float>(value) / 32768.0f;
  }
  if (bitsPerSample == 24) {
    return static_cast<float>(readSigned24(bytes, offset)) / 8388608.0f;
  }
  if (bitsPerSample == 32) {
    const auto value = static_cast<std::int32_t>(readLe32(bytes, offset));
    return static_cast<float>(value) / 2147483648.0f;
  }
  return 0.0f;
}

WavFixture readWavFixture(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  require(input.good(), "real tuner capture fixture should be available at " + path.string());

  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
  require(bytes.size() > 44, "real tuner capture fixture should contain a complete WAV header");
  require(chunkId(bytes, 0) == "RIFF" && chunkId(bytes, 8) == "WAVE", "real tuner capture fixture should be a RIFF/WAVE file");

  std::size_t fmtOffset = 0;
  std::size_t fmtSize = 0;
  std::size_t dataOffset = 0;
  std::size_t dataSize = 0;
  for (std::size_t offset = 12; offset + 8 <= bytes.size();) {
    const auto id = chunkId(bytes, offset);
    const auto size = static_cast<std::size_t>(readLe32(bytes, offset + 4));
    const auto payloadOffset = offset + 8;
    if (payloadOffset + size > bytes.size()) {
      break;
    }
    if (id == "fmt ") {
      fmtOffset = payloadOffset;
      fmtSize = size;
    } else if (id == "data") {
      dataOffset = payloadOffset;
      dataSize = size;
      break;
    }
    offset = payloadOffset + size + (size % 2);
  }

  require(fmtOffset > 0 && fmtSize >= 16, "real tuner capture fixture should contain a PCM fmt chunk");
  require(dataOffset > 0 && dataSize > 0, "real tuner capture fixture should contain audio data");

  const int audioFormat = static_cast<int>(readLe16(bytes, fmtOffset));
  WavFixture fixture;
  fixture.channels = static_cast<int>(readLe16(bytes, fmtOffset + 2));
  fixture.sampleRate = static_cast<int>(readLe32(bytes, fmtOffset + 4));
  const int blockAlign = static_cast<int>(readLe16(bytes, fmtOffset + 12));
  fixture.bitsPerSample = static_cast<int>(readLe16(bytes, fmtOffset + 14));
  require(audioFormat == 1, "real tuner capture fixture should use PCM integer samples");
  require(fixture.channels > 0 && fixture.channels <= 8, "real tuner capture fixture should have a sane channel count");
  require(fixture.bitsPerSample == 16 || fixture.bitsPerSample == 24 || fixture.bitsPerSample == 32, "real tuner capture fixture should use 16/24/32-bit PCM");
  require(blockAlign == fixture.channels * (fixture.bitsPerSample / 8), "real tuner capture fixture should have the expected block alignment");

  const int frameCount = static_cast<int>(dataSize / static_cast<std::size_t>(blockAlign));
  fixture.samplesByChannel.assign(static_cast<std::size_t>(fixture.channels), std::vector<float>(static_cast<std::size_t>(frameCount)));
  const int bytesPerSample = fixture.bitsPerSample / 8;
  for (int frame = 0; frame < frameCount; ++frame) {
    const std::size_t frameOffset = dataOffset + static_cast<std::size_t>(frame * blockAlign);
    for (int channel = 0; channel < fixture.channels; ++channel) {
      const std::size_t sampleOffset = frameOffset + static_cast<std::size_t>(channel * bytesPerSample);
      fixture.samplesByChannel[static_cast<std::size_t>(channel)][static_cast<std::size_t>(frame)] = decodePcmSample(bytes, sampleOffset, fixture.bitsPerSample);
    }
  }
  return fixture;
}

std::optional<std::filesystem::path> findReferenceTunerMp3Fixture() {
  if (const char* envPath = std::getenv("STOMPER_REFERENCE_TUNER_MP3")) {
    std::filesystem::path path(envPath);
    if (std::filesystem::exists(path)) {
      return path;
    }
  }

  const char* userProfile = std::getenv("USERPROFILE");
  if (userProfile == nullptr) {
    return std::nullopt;
  }

  const std::filesystem::path downloads = std::filesystem::path(userProfile) / "Downloads";
  if (!std::filesystem::exists(downloads)) {
    return std::nullopt;
  }

  for (const auto& entry : std::filesystem::directory_iterator(downloads)) {
    if (!entry.is_regular_file()) {
      continue;
    }

    const auto filename = entry.path().filename().wstring();
    if (entry.path().extension().wstring() == L".mp3"
        && filename.starts_with(L"Afinador de GUITARRA perfeito")
        && filename.find(L"Rapha Ramos") != std::wstring::npos) {
      return entry.path();
    }
  }

  return std::nullopt;
}

std::optional<std::filesystem::path> findLiveLowGainWavFixture() {
  if (const char* envPath = std::getenv("STOMPER_LIVE_LOW_GAIN_WAV")) {
    std::filesystem::path path(envPath);
    if (std::filesystem::exists(path)) {
      return path;
    }
  }

  const char* userProfile = std::getenv("USERPROFILE");
  if (userProfile == nullptr) {
    return std::nullopt;
  }

  std::filesystem::path path = std::filesystem::path(userProfile) / "Music" / "MINHA GUITARRA.wav";
  if (std::filesystem::exists(path)) {
    return path;
  }

  return std::nullopt;
}

WavFixture readJuceAudioFixture(const std::filesystem::path& path) {
  juce::AudioFormatManager manager;
  manager.registerBasicFormats();

  std::unique_ptr<juce::AudioFormatReader> reader(manager.createReaderFor(juce::File(path.wstring().c_str())));
  require(reader != nullptr, "reference tuner MP3 should be readable by JUCE: " + path.string());
  require(reader->numChannels > 0 && reader->numChannels <= 8, "reference tuner MP3 should have a sane channel count");
  require(reader->lengthInSamples > 0, "reference tuner MP3 should contain audio samples");

  WavFixture fixture;
  fixture.sampleRate = static_cast<int>(std::round(reader->sampleRate));
  fixture.channels = static_cast<int>(reader->numChannels);
  fixture.bitsPerSample = reader->bitsPerSample;
  fixture.samplesByChannel.assign(static_cast<std::size_t>(fixture.channels),
                                  std::vector<float>(static_cast<std::size_t>(reader->lengthInSamples)));

  juce::AudioBuffer<float> buffer(fixture.channels, static_cast<int>(reader->lengthInSamples));
  int decodedSamples = 0;
  constexpr int chunkSamples = 32768;
  while (decodedSamples < static_cast<int>(reader->lengthInSamples)) {
    const int count = std::min(chunkSamples, static_cast<int>(reader->lengthInSamples) - decodedSamples);
    if (!reader->read(&buffer, decodedSamples, count, decodedSamples, true, true)) {
      break;
    }
    decodedSamples += count;
  }
  require(decodedSamples >= fixture.sampleRate, "reference tuner MP3 samples should decode at least one second of audio");

  for (int channel = 0; channel < fixture.channels; ++channel) {
    const auto* source = buffer.getReadPointer(channel);
    auto& target = fixture.samplesByChannel[static_cast<std::size_t>(channel)];
    target.resize(static_cast<std::size_t>(decodedSamples));
    std::copy(source, source + decodedSamples, target.begin());
  }

  return fixture;
}

std::vector<float> mixToMono(const WavFixture& fixture) {
  require(!fixture.samplesByChannel.empty(), "decoded fixture should contain at least one channel");
  std::vector<float> mono(fixture.samplesByChannel.front().size(), 0.0f);
  const float scale = 1.0f / static_cast<float>(fixture.samplesByChannel.size());
  for (const auto& channel : fixture.samplesByChannel) {
    require(channel.size() == mono.size(), "decoded fixture channels should have matching lengths");
    for (std::size_t i = 0; i < mono.size(); ++i) {
      mono[i] += channel[i] * scale;
    }
  }
  return mono;
}

float peakInWindow(const std::vector<float>& samples, int start, int windowSize) {
  float peak = 0.0f;
  for (int i = 0; i < windowSize; ++i) {
    peak = std::max(peak, std::abs(samples[static_cast<std::size_t>(start + i)]));
  }
  return peak;
}

std::string noteSetSummary(const std::set<std::string>& labels) {
  std::ostringstream summary;
  bool first = true;
  for (const auto& label : labels) {
    if (!first) {
      summary << ',';
    }
    summary << label;
    first = false;
  }
  return summary.str();
}

std::vector<float> applyTunerAppGain(const std::vector<float>& samples, int blockSize) {
  std::vector<float> processed(samples.size());
  for (int start = 0; start < static_cast<int>(samples.size()); start += blockSize) {
    const int count = std::min(blockSize, static_cast<int>(samples.size()) - start);
    float peak = 0.0f;
    for (int i = 0; i < count; ++i) {
      peak = std::max(peak, std::abs(samples[static_cast<std::size_t>(start + i)]));
    }

    const float gain = stomper::tunerAnalysisGainForPeak(peak);
    for (int i = 0; i < count; ++i) {
      const float sample = samples[static_cast<std::size_t>(start + i)] * gain;
      processed[static_cast<std::size_t>(start + i)] = std::clamp(sample, -1.0f, 1.0f);
    }
  }
  return processed;
}

std::string polyLaneSummary(const stomper::PolyTunerState& poly) {
  std::ostringstream summary;
  bool first = true;
  for (const auto& stringState : poly.strings) {
    if (!stringState.active) {
      continue;
    }
    if (!first) {
      summary << ' ';
    }
    summary << stringState.string.label << ':' << stringState.cents << "c/" << static_cast<int>(stringState.confidence * 100.0);
    first = false;
  }
  return first ? "-" : summary.str();
}

std::string midiLabel(int midi) {
  const auto note = stomper::frequencyToNote(440.0 * std::pow(2.0, static_cast<double>(midi - 69) / 12.0));
  return note ? note->label : std::to_string(midi);
}

void printRealTunerDiagnostics(const WavFixture& fixture,
                               const std::vector<float>& rawSamples,
                               const std::vector<float>& analysisSamples,
                               const std::string& label) {
  constexpr int windowSize = 8192;
  constexpr int hopSize = 4096;
  std::cout << "[tuner-diag] " << label << '\n';
  std::string lastMonoLabel;
  std::string lastPolyLanes;
  for (int start = 0; start + windowSize <= static_cast<int>(analysisSamples.size()); start += hopSize) {
    const float rawPeak = peakInWindow(rawSamples, start, windowSize);
    if (rawPeak < 0.008f) {
      continue;
    }

    const auto* frame = analysisSamples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    const std::string monoLabel = mono.active && mono.note ? mono.note->label : "-";
    const std::string polyLanes = polyLaneSummary(poly);
    if (monoLabel != lastMonoLabel || polyLanes != lastPolyLanes || poly.fallbackMono) {
      const double seconds = static_cast<double>(start) / static_cast<double>(fixture.sampleRate);
      std::cout << "[tuner-diag] t=" << seconds
                << " peak=" << rawPeak
                << " mono=" << monoLabel;
      if (mono.active && mono.note) {
        std::cout << ' ' << mono.note->cents << "c conf=" << mono.confidence;
      }
      std::cout << " poly=" << poly.activeStringCount
                << (poly.fallbackMono ? " focus " : " matrix ")
                << polyLanes << '\n';
      lastMonoLabel = monoLabel;
      lastPolyLanes = polyLanes;
    }
  }
}

void printReferenceTunerDiagnostics(const WavFixture& fixture,
                                    const std::vector<float>& rawSamples,
                                    const std::vector<float>& analysisSamples) {
  constexpr int windowSize = 8192;
  constexpr int hopSize = 4096;
  std::cout << "[reference-tuner-diag] sampleRate=" << fixture.sampleRate
            << " channels=" << fixture.channels
            << " seconds=" << static_cast<double>(analysisSamples.size()) / static_cast<double>(fixture.sampleRate)
            << '\n';

  std::string lastLine;
  for (int start = 0; start + windowSize <= static_cast<int>(analysisSamples.size()); start += hopSize) {
    const float rawPeak = peakInWindow(rawSamples, start, windowSize);
    if (rawPeak < 0.02f) {
      continue;
    }

    const auto* frame = analysisSamples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    std::ostringstream line;
    line << "[reference-tuner-diag] t=" << (static_cast<double>(start) / static_cast<double>(fixture.sampleRate))
         << " peak=" << rawPeak
         << " mono=" << (mono.active && mono.note ? mono.note->label : "-");
    if (mono.active && mono.note) {
      line << ' ' << mono.note->cents << "c conf=" << mono.confidence;
    }
    line << " poly=" << poly.activeStringCount
         << (poly.fallbackMono ? " focus " : " matrix ")
         << polyLaneSummary(poly);
    const auto text = line.str();
    if (text != lastLine) {
      std::cout << text << '\n';
      lastLine = text;
    }
  }
}

std::vector<float> sine(double frequency, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  for (int i = 0; i < samples; ++i) {
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(0.55 * std::sin((2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i)) / sampleRate));
  }
  return buffer;
}

std::vector<float> scaled(std::vector<float> buffer, float gain) {
  for (float& sample : buffer) {
    sample *= gain;
  }
  return buffer;
}

std::vector<float> chord(const std::vector<double>& frequencies, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  const double gain = 0.42 / static_cast<double>(std::max<std::size_t>(1, frequencies.size()));
  for (int i = 0; i < samples; ++i) {
    double sample = 0.0;
    for (double frequency : frequencies) {
      const double phase = (2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i)) / sampleRate;
      sample += gain * std::sin(phase);
      sample += gain * 0.24 * std::sin(phase * 2.0);
      sample += gain * 0.12 * std::sin(phase * 3.0);
    }
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> weightedChord(const std::vector<std::pair<double, double>>& frequencies, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  double totalWeight = 0.0;
  for (const auto& [_, weight] : frequencies) {
    totalWeight += weight;
  }
  const double gain = 0.42 / std::max(1.0, totalWeight);
  for (int i = 0; i < samples; ++i) {
    double sample = 0.0;
    for (const auto& [frequency, weight] : frequencies) {
      const double phase = (2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i)) / sampleRate;
      sample += gain * weight * std::sin(phase);
      sample += gain * weight * 0.24 * std::sin(phase * 2.0);
      sample += gain * weight * 0.12 * std::sin(phase * 3.0);
    }
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> harmonicString(double frequency, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  constexpr double weights[] = {1.0, 0.58, 0.42, 0.36, 0.22, 0.16};
  for (int i = 0; i < samples; ++i) {
    double sample = 0.0;
    for (std::size_t harmonic = 0; harmonic < std::size(weights); ++harmonic) {
      const double multiplier = static_cast<double>(harmonic + 1);
      const double phase = (2.0 * 3.14159265358979323846 * frequency * multiplier * static_cast<double>(i)) / sampleRate;
      sample += weights[harmonic] * std::sin(phase);
    }
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(0.42 * sample / 2.74);
  }
  return buffer;
}

std::vector<float> deterministicNoise(int samples, float amplitude) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  std::uint32_t seed = 0x12345678;
  for (int i = 0; i < samples; ++i) {
    seed = (1664525u * seed) + 1013904223u;
    const float unit = static_cast<float>((seed >> 8) & 0x00ffffffu) / static_cast<float>(0x00ffffffu);
    buffer[static_cast<std::size_t>(i)] = (unit * 2.0f - 1.0f) * amplitude;
  }
  return buffer;
}

std::vector<float> lowStringWithOvertoneBleed(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.02f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.12 * (std::sin(ePhase) + 0.45 * std::sin(ePhase * 2.0) + 0.25 * std::sin(ePhase * 3.0))
      + 0.04 * (std::sin(aPhase) + std::sin(dPhase))
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> stageLowStringWithStrongBleed(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.018f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.19 * std::sin(ePhase)
      + 0.11 * std::sin(ePhase * 2.0)
      + 0.09 * std::sin(ePhase * 3.0)
      + 0.045 * std::sin(aPhase)
      + 0.035 * std::sin(dPhase)
      + 0.04 * std::sin(bPhase)
      + 0.05 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> stageAStringWithStrongBleed(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.018f);
  for (int i = 0; i < samples; ++i) {
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.19 * std::sin(aPhase)
      + 0.12 * std::sin(aPhase * 2.0)
      + 0.08 * std::sin(aPhase * 3.0)
      + 0.035 * std::sin(ePhase)
      + 0.045 * std::sin(dPhase)
      + 0.035 * std::sin(gPhase)
      + 0.045 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> resonantLowEString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(ePhase)
      + 0.11 * std::sin(ePhase * 2.0)
      + 0.08 * std::sin(ePhase * 3.0)
      + 0.070 * std::sin(aPhase)
      + 0.055 * std::sin(dPhase)
      + 0.042 * std::sin(gPhase)
      + 0.065 * std::sin(bPhase)
      + 0.080 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> resonantAString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(aPhase)
      + 0.12 * std::sin(aPhase * 2.0)
      + 0.08 * std::sin(aPhase * 3.0)
      + 0.055 * std::sin(ePhase)
      + 0.070 * std::sin(dPhase)
      + 0.050 * std::sin(gPhase)
      + 0.040 * std::sin(bPhase)
      + 0.075 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> wideResonantLowEString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(ePhase)
      + 0.12 * std::sin(ePhase * 2.0)
      + 0.09 * std::sin(ePhase * 3.0)
      + 0.095 * std::sin(aPhase)
      + 0.080 * std::sin(dPhase)
      + 0.060 * std::sin(gPhase)
      + 0.090 * std::sin(bPhase)
      + 0.105 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> wideResonantAString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(aPhase)
      + 0.13 * std::sin(aPhase * 2.0)
      + 0.09 * std::sin(aPhase * 3.0)
      + 0.080 * std::sin(ePhase)
      + 0.095 * std::sin(dPhase)
      + 0.070 * std::sin(gPhase)
      + 0.055 * std::sin(bPhase)
      + 0.105 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

double shifted(double frequency, double cents) {
  return frequency * std::pow(2.0, cents / 1200.0);
}

void testFootMap() {
  const auto& order = stomper::displayOrder();
  require(order.size() == 8, "display order should contain eight foots");
  require(order[0] == 5 && order[3] == 8 && order[4] == 1 && order[7] == 4, "display order should be 5 6 7 8 / 1 2 3 4");

  const auto od1 = stomper::findAction(56, 1, 127);
  require(od1 && od1->footNumber == 1 && od1->slot == stomper::ActionSlot::primary && od1->action.label == "OD1",
          "CC56 CH1 should be OD1 in the first visible Foot 1 row");

  const auto amp1 = stomper::findAction(46, 1);
  require(amp1 && amp1->footNumber == 1 && amp1->slot == stomper::ActionSlot::secondary && amp1->action.label == "Amp 1",
          "CC46 CH1 should select Amp 1 in the second visible Foot 1 row");

  const auto amp2 = stomper::findAction(47, 1);
  require(amp2 && amp2->footNumber == 2 && amp2->action.label == "Amp 2", "CC47 CH1 should select Amp 2 on foot 2");

  const auto amp2Boost = stomper::findAction(57, 1, 127);
  require(amp2Boost && amp2Boost->footNumber == 2 && amp2Boost->action.label == "OD1 / Boost", "CC57 CH1 should be Amp 2 OD1/Boost on foot 2 double press");

  const auto tap = stomper::findAction(49, 2);
  require(tap && tap->footNumber == 4 && tap->action.label == "Tap", "CC49 CH2 should be Tap on foot 4");

  const auto hiddenHold = stomper::findAction(60, 1);
  require(hiddenHold && hiddenHold->footNumber == 1 && !hiddenHold->action.visible, "Foot 1 hold should exist internally but stay hidden");

  const auto visibleHold = stomper::findAction(63, 1);
  require(visibleHold && visibleHold->footNumber == 5 && visibleHold->action.visible, "Other hold actions should remain visible");

  const auto delayB = stomper::findAction(50, 1);
  require(delayB && delayB->footNumber == 5 && delayB->slot == stomper::ActionSlot::primary && delayB->action.label == "Delay B",
          "Foot 5 primary CC50 should represent only the active Delay B slot");
  require(!stomper::findAction(58, 1), "Delay A / alternate delay CC58 should be ignored while only Delay B is active");
}

void testDeviceSelectionRules() {
  require(stomper::tunerInputChannelCount() == 2, "tuner should open stereo inputs for Line 1/2 interfaces");
  require(stomper::tunerPreferredInputChannelIndex() == 1, "tuner should ignore noisy physical input 1 and analyze physical input 2");
  require(stomper::isStomperMidiDeviceName("StomperAYRES"), "exact StomperAYRES MIDI name should be accepted");
  require(stomper::isStomperMidiDeviceName("Stomper AYRES MIDI In"), "spaced Stomper AYRES MIDI name should be accepted");
  require(stomper::isStomperMidiDeviceName("Arduino Micro"), "Arduino MIDI aliases should be accepted for the controller");
  require(stomper::isStomperMidiDeviceName("USB MIDI"), "generic USB MIDI aliases should be accepted for the controller");
  require(!stomper::isStomperMidiDeviceName("Fast Track Pro MIDI In"), "Fast Track MIDI must not be accepted as the controller");
  require(!stomper::isStomperMidiDeviceName("M-Audio Fast Track Pro"), "M-Audio device names must not pass the Stomper filter");

  const auto noController = stomper::chooseStomperMidiDeviceName({"Fast Track Pro MIDI In", "M-Audio Fast Track Pro"});
  require(!noController, "MIDI selection should not fall back to the first non-Stomper device");

  const auto controller = stomper::chooseStomperMidiDeviceName({"Fast Track Pro MIDI In", "Stomper AYRES"});
  require(controller && *controller == "Stomper AYRES", "MIDI selection should pick only the Stomper controller");

  const auto controllerAlias = stomper::chooseStomperMidiDeviceName({"Fast Track Pro MIDI In", "Arduino Micro"});
  require(controllerAlias && *controllerAlias == "Arduino Micro", "MIDI selection should accept Arduino aliases after vetoing Fast Track");

  const std::vector<std::string> fastTrackInputs{
      "Microphone Array (Realtek(R) Audio)",
      "S/PDIF (2- M-Audio Fast Track Pro)",
      "Line 1/2 (2- M-Audio Fast Track Pro)",
  };
  const auto automaticFastTrackRoute = stomper::resolveTunerAudioInputRoute(fastTrackInputs, "");
  require(automaticFastTrackRoute && automaticFastTrackRoute->deviceName
              && *automaticFastTrackRoute->deviceName == "Line 1/2 (2- M-Audio Fast Track Pro)",
          "automatic tuner audio should choose the discovered Fast Track Line 1/2 input");
  require(automaticFastTrackRoute && automaticFastTrackRoute->preferredChannelIndex == 1,
          "Fast Track Line 1/2 should preserve physical input channel 2");
  require(stomper::tunerPreferredInputChannelIndexForDevice("Line 1/2 (2- M-Audio Fast Track Pro)") == 1,
          "Fast Track Line 1/2 should request physical input channel 2");

  const auto automaticDefaultRoute = stomper::resolveTunerAudioInputRoute({"Microphone Array (Realtek(R) Audio)"}, "");
  require(automaticDefaultRoute && !automaticDefaultRoute->deviceName && automaticDefaultRoute->preferredChannelIndex == -1,
          "automatic tuner audio without Fast Track should deliberately open the JUCE system default");

  const std::vector<std::string> genericInputs{"Logitech G435 Gaming Headset"};
  const auto manualGenericRoute = stomper::resolveTunerAudioInputRoute(genericInputs, "Logitech G435 Gaming Headset");
  require(manualGenericRoute && manualGenericRoute->deviceName && *manualGenericRoute->deviceName == "Logitech G435 Gaming Headset",
          "manual generic tuner audio should retain the exact listed device name");
  require(manualGenericRoute && manualGenericRoute->preferredChannelIndex == -1,
          "manual generic tuner audio should not force the Fast Track channel");
  require(stomper::tunerPreferredInputChannelIndexForDevice("Logitech G435 Gaming Headset") == -1,
          "generic tuner audio should select its strongest valid channel");

  const auto manualFastTrackRoute = stomper::resolveTunerAudioInputRoute(fastTrackInputs, "Line 1/2 (2- M-Audio Fast Track Pro)");
  require(manualFastTrackRoute && manualFastTrackRoute->preferredChannelIndex == 1,
          "manual Fast Track Line 1/2 should preserve physical input channel 2");

  const auto staleManualRoute = stomper::resolveTunerAudioInputRoute(fastTrackInputs, "Entrada que nao existe mais");
  require(!staleManualRoute, "a manually selected tuner input that disappeared should fail instead of falling back");

  const auto audioInput = stomper::chooseTunerAudioInputName(fastTrackInputs);
  require(audioInput && *audioInput == "Line 1/2 (2- M-Audio Fast Track Pro)", "legacy tuner audio selection should delegate to the route policy");
  const auto manualAudioInput = stomper::chooseTunerAudioInputName(genericInputs, "Logitech G435 Gaming Headset");
  require(manualAudioInput && *manualAudioInput == "Logitech G435 Gaming Headset", "manual tuner audio selection should retain a listed generic device");
  const auto staleManualAudioInput = stomper::chooseTunerAudioInputName(fastTrackInputs, "Entrada que nao existe mais");
  require(!staleManualAudioInput, "legacy manual tuner audio selection should not silently fall back");
  const auto noFastTrackAudioInput = stomper::chooseTunerAudioInputName({"Microphone Array (Realtek(R) Audio)"});
  require(!noFastTrackAudioInput, "legacy automatic tuner audio selection should expose no explicit device for the system default route");
  require(!stomper::shouldFallbackToDefaultTunerAudioInput("Line 1/2 (2- M-Audio Fast Track Pro)"),
          "manual tuner audio should not fall back to the system default when the selected input fails to open");
  require(!stomper::shouldFallbackToDefaultTunerAudioInput(""),
          "ambiguous legacy tuner audio selection should not silently open the system default");
  require(stomper::tunerPreferredSampleRateHz() == 48000.0, "tuner should prefer Ableton-compatible 48kHz capture");
  require(stomper::tunerAnalysisSampleRateHz(48000.0) == 48000.0, "tuner analysis should trust the actual device rate when it runs at 48kHz");
  require(stomper::tunerAnalysisSampleRateHz(44100.0) == 44100.0, "tuner analysis should keep native 44.1kHz unchanged");
  const auto capturedE2At48k = sine(82.4069, 48000.0, 8192);
  const auto e2AtReportedRate = stomper::getTunerState(capturedE2At48k.data(), static_cast<int>(capturedE2At48k.size()), stomper::tunerAnalysisSampleRateHz(48000.0));
  require(e2AtReportedRate.active && e2AtReportedRate.note && e2AtReportedRate.note->label == "E2", "48k capture should not be analysed as 44.1k and shifted down toward D");
}

void testAudioInputSelection() {
  const float silent[] = {0.0f, 0.0f, 0.0f};
  const float active[] = {0.40f, -0.20f, 0.60f};
  const float* stereo[] = {silent, active};
  require(stomper::dominantInputChannelIndex(stereo, 2, 3) == 1, "tuner should analyze the loudest input channel instead of averaging Line 1/2");
  require(stomper::selectTunerInputChannelIndex(stereo, 2, 3, 1) == 1, "fixed Fast Track input selection should use physical input 2");

  const float* mono[] = {active};
  require(stomper::selectTunerInputChannelIndex(mono, 1, 3, -1) == 0,
          "generic mono input should select channel 0 when no physical channel is forced");

  const float noisyInput1[] = {0.40f, -0.20f, 0.60f};
  const float quietInput2[] = {0.0f, 0.0f, 0.0f};
  const float* noisyStereo[] = {noisyInput1, quietInput2};
  require(stomper::selectTunerInputChannelIndex(noisyStereo, 2, 3, 1) == 1, "fixed Fast Track input selection should mute noisy physical input 1");

  const float* secondOnly[] = {nullptr, active};
  require(stomper::dominantInputChannelIndex(secondOnly, 2, 3) == 1, "null input channels should be skipped without muting the remaining signal");
  require(stomper::selectTunerInputChannelIndex(secondOnly, 2, 3, 1) == 1, "fixed Fast Track input selection should still accept input 2 when input 1 is unavailable");
  require(stomper::selectTunerInputChannelIndex(stereo, 1, 3, 1) == -1, "fixed Fast Track input selection should not fall back to noisy input 1");
  require(stomper::dominantInputChannelIndex(nullptr, 0, 3) == -1, "empty input should not select a channel");
  require(stomper::selectTunerInputChannelIndex(nullptr, 0, 3, -1) == -1,
          "null tuner input with no channels should remain unselected");
  require(stomper::tunerAnalysisGainForPeak(0.01f) > 10.0f, "quiet tuner input should receive automatic analysis gain");
  require(stomper::tunerAnalysisGainForPeak(0.30f) == 1.0f, "healthy tuner input should not be boosted");
  require(stomper::tunerAnalysisGainForPeak(0.0f) == 1.0f, "silence should not produce runaway gain");
}

void testPedalState() {
  stomper::PedalboardState state;
  require(state.applyControlChange(46, 1, 127), "CC46 should select Amp 1 visually");
  require(!state.stateForFoot(1).primary, "OD1 should be off after selecting clean Amp 1");
  require(state.stateForFoot(1).secondary, "Amp 1 should be active after CC46");
  require(!state.stateForFoot(2).primary, "Amp 2 should be inactive when Amp 1 is selected");

  state.applyControlChange(56, 1, 127);
  require(state.stateForFoot(1).primary, "CC56 should turn OD1 on");
  require(state.stateForFoot(1).secondary, "OD1 should keep Amp 1 selected visually");

  state.applyControlChange(47, 1, 127);
  require(!state.stateForFoot(1).primary, "Amp 1 OD1 should be cleared when Amp 2 is selected");
  require(!state.stateForFoot(1).secondary, "Amp 1 should turn off when Amp 2 is selected");
  require(state.stateForFoot(2).primary, "Amp 2 should be active after CC47");

  state.applyControlChange(57, 1, 127);
  require(state.stateForFoot(2).primary, "Amp 2 boost should keep Amp 2 selected");
  require(state.stateForFoot(2).secondary, "Foot 2 double press should turn OD1/Boost on");

  state.applyControlChange(46, 1, 127);
  require(!state.stateForFoot(1).primary, "OD1 should stay off after switching back to clean Amp 1");
  require(state.stateForFoot(1).secondary, "Amp 1 should be active after switching back");
  require(!state.stateForFoot(2).primary, "Amp 2 should turn off when Amp 1 is selected");
  require(!state.stateForFoot(2).secondary, "Amp 2 boost should be cleared when Amp 1 is selected");

  require(state.applyControlChange(52, 1, 127), "known CC should apply");
  require(state.stateForFoot(7).primary, "CC52 should turn POG primary on");
  state.applyControlChange(52, 1, 0);
  require(!state.stateForFoot(7).primary, "CC52 zero should turn POG primary off");
  require(!state.applyControlChange(49, 2, 127), "CC49 should not activate the Tap visual state because Tap is Ableton-only");
  require(!state.stateForFoot(4).primary, "Foot 4 should stay visually inactive after controller Tap without Ableton");
  require(!state.applyControlChange(12, 1, 127), "unknown CC should be ignored");

  state.applyControlChange(50, 1, 127);
  const auto persisted = state.toPersistedString();
  stomper::PedalboardState restored;
  require(restored.restoreFromPersistedString(persisted), "serialized pedalboard state should restore");
  require(restored.stateForFoot(5).primary, "restored state should keep Delay active after reopening the display");

  stomper::AbletonDevicesState devices;
  devices.fx = true;
  devices.ampClean = true;
  devices.ampLead = false;
  devices.delayB = true;
  devices.reverb1 = true;
  devices.reverb2 = false;
  require(state.applyAbletonDevicesState(devices), "Ableton device state should update pedalboard state");
  require(state.stateForFoot(1).secondary, "Ableton Amp Clean rack should light Amp 1");
  require(!state.stateForFoot(2).primary, "Ableton Amp Lead off should leave Amp 2 off");
  require(state.stateForFoot(3).secondary, "Ableton FX rack should light Foot 3 FX");
  require(state.stateForFoot(5).primary, "Ableton Delay B rack should light Foot 5");
  require(state.stateForFoot(6).primary, "Ableton Reverb 1 rack should light Reverb primary");
  require(!state.stateForFoot(6).secondary, "Ableton Reverb 2 off should leave Reverb secondary off");

  devices.ampClean = false;
  devices.ampLead = true;
  devices.delayB = false;
  devices.reverb2 = true;
  require(state.applyAbletonDevicesState(devices), "Ableton device state should update changed pedalboard state");
  require(!state.stateForFoot(1).primary && !state.stateForFoot(1).secondary, "Ableton Amp Clean off should clear Foot 1");
  require(state.stateForFoot(2).primary, "Ableton Amp Lead rack should light Amp 2");
  require(!state.stateForFoot(5).primary, "Ableton Delay B off should clear Foot 5");
  require(state.stateForFoot(6).secondary, "Ableton Reverb 2 rack should light Reverb secondary");
}

void testTapTempo() {
  stomper::TapTempo tap;
  require(tap.handleControlValue(127, 1000), "tap press should be accepted");
  require(tap.isRunning(), "tap should keep tempo pulse running after first press");
  require(!tap.handleControlValue(0, 1050), "tap release should be ignored");
  tap.handleControlValue(127, 1500);
  require(std::abs(tap.bpm() - 120.0) < 0.01, "500ms interval should become 120 BPM");
  tap.handleControlValue(127, 2000);
  tap.handleControlValue(127, 2500);
  require(std::abs(tap.bpm() - 120.0) < 0.01, "consistent taps should remain at 120 BPM");
}

void testAbletonParser() {
  const auto kv = stomper::parseAbletonBridgePacket("ableton_state tempo=124 isPlaying=1 track=Teste%20Bridge scene=Cena%201");
  require(kv.has_value(), "key-value Ableton packet should parse");
  require(std::abs(kv->tempo - 124.0) < 0.01, "Ableton tempo should parse");
  require(kv->isPlaying, "Ableton isPlaying should parse");
  require(kv->selectedTrackName == "Teste Bridge", "Ableton track should decode percent encoding");
  require(kv->selectedSceneName == "Cena 1", "Ableton scene should decode percent encoding");

  const auto json = stomper::parseAbletonBridgePacket(R"({"type":"ableton_state","tempo":98.5,"isPlaying":false,"selectedTrackName":"2-Audio","selectedSceneName":"Main"})");
  require(json.has_value(), "JSON Ableton packet should parse");
  require(std::abs(json->tempo - 98.5) < 0.01, "JSON tempo should parse");
  require(!json->isPlaying, "JSON isPlaying false should parse");

  const auto tuner = stomper::parseAbletonTunerPacket("ableton_tuner frequency=82.4069 level=0.012 confidence=0.91 active=1 source=Guitar%20Track");
  require(tuner.has_value(), "Ableton tuner packet should parse");
  require(tuner->active, "Ableton tuner active flag should parse");
  require(std::abs(tuner->frequency - 82.4069) < 0.001, "Ableton tuner frequency should parse");
  require(std::abs(tuner->level - 0.012) < 0.0001, "Ableton tuner level should parse");
  require(std::abs(tuner->confidence - 0.91) < 0.0001, "Ableton tuner confidence should parse");
  require(tuner->sourceName == "Guitar Track", "Ableton tuner source should decode percent encoding");

  const auto tunerJson = stomper::parseAbletonTunerPacket(R"({"type":"ableton_tuner","frequency":110.0,"level":0.02,"confidence":0.8,"active":true,"sourceName":"Ableton Audio"})");
  require(tunerJson.has_value(), "JSON Ableton tuner packet should parse");
  require(tunerJson->active, "JSON Ableton tuner active flag should parse");
  require(std::abs(tunerJson->frequency - 110.0) < 0.001, "JSON Ableton tuner frequency should parse");
  require(tunerJson->sourceName == "Ableton Audio", "JSON Ableton tuner source should parse");

  const auto devices = stomper::parseAbletonDevicesPacket("ableton_devices track=6-Audio fx=1 ampClean=1 ampLead=0 delayB=1 reverb1=1 reverb2=0");
  require(devices.has_value(), "Ableton device activity packet should parse");
  require(devices->selectedTrackName == "6-Audio", "Ableton device packet should parse track");
  require(devices->fx, "Ableton device packet should parse FX rack state");
  require(devices->ampClean, "Ableton device packet should parse Amp Clean rack state");
  require(!devices->ampLead, "Ableton device packet should parse Amp Lead off state");
  require(devices->delayB, "Ableton device packet should parse Delay B rack state");
  require(devices->reverb1, "Ableton device packet should parse Reverb 1 rack state");
  require(!devices->reverb2, "Ableton device packet should parse Reverb 2 off state");

  const auto devicesJson = stomper::parseAbletonDevicesPacket(R"({"type":"ableton_devices","selectedTrackName":"6-Audio","fx":false,"ampClean":false,"ampLead":true,"delayB":false,"reverb1":true,"reverb2":true})");
  require(devicesJson.has_value(), "JSON Ableton device activity packet should parse");
  require(devicesJson->ampLead && devicesJson->reverb1 && devicesJson->reverb2, "JSON Ableton device booleans should parse");
}

void testAbletonTunerArbitrationRules() {
  stomper::AbletonTunerState validPitch;
  validPitch.active = true;
  validPitch.frequency = 82.4069;
  require(stomper::isUsableAbletonTunerPacket(validPitch),
          "active Ableton tuner pitch in the guitar range should be usable");

  const auto inactiveHeartbeat = stomper::parseAbletonTunerPacket("ableton_tuner active=0 frequency=0");
  require(inactiveHeartbeat.has_value(), "inactive Ableton heartbeat should remain parseable");
  require(!stomper::isUsableAbletonTunerPacket(*inactiveHeartbeat),
          "inactive Ableton heartbeat should not be a usable pitch");

  auto activeWithoutPitch = validPitch;
  activeWithoutPitch.frequency = 0.0;
  require(!stomper::isUsableAbletonTunerPacket(activeWithoutPitch),
          "active Ableton packet without a frequency should not be usable");

  auto nanPitch = validPitch;
  nanPitch.frequency = std::numeric_limits<double>::quiet_NaN();
  require(!stomper::isUsableAbletonTunerPacket(nanPitch),
          "NaN Ableton tuner frequency should not be usable");

  require(stomper::ui::abletonTunerHoldMs() == 650.0,
          "Ableton tuner hold should keep its existing 650ms duration");

  stomper::AbletonTunerPriorityState priority;
  stomper::applyAbletonTunerPriority(priority, validPitch, 1000.0);
  require(priority.lastPacketHasUsablePitch,
          "a valid Ableton pitch should become the most recent usable packet");
  require(priority.lastValidPitchMs == 1000.0,
          "a valid Ableton pitch should record its timestamp");
  require(stomper::hasAbletonTunerPriority(priority, 1200.0, stomper::ui::abletonTunerHoldMs()),
          "a recent valid Ableton pitch should be authoritative");

  stomper::applyAbletonTunerPriority(priority, *inactiveHeartbeat, 1100.0);
  require(!priority.lastPacketHasUsablePitch,
          "an invalid Ableton heartbeat should immediately clear tuner priority");
  require(priority.lastValidPitchMs == 1000.0,
          "an invalid Ableton heartbeat should not refresh the last valid timestamp");
  require(!stomper::hasAbletonTunerPriority(priority, 1100.0, stomper::ui::abletonTunerHoldMs()),
          "an invalid Ableton heartbeat should immediately return authority to local audio");

  stomper::AbletonTunerPriorityState stalePriority;
  stomper::applyAbletonTunerPriority(stalePriority, validPitch, 2000.0);
  require(stomper::hasAbletonTunerPriority(stalePriority, 2000.0 + stomper::ui::abletonTunerHoldMs(), stomper::ui::abletonTunerHoldMs()),
          "a valid pitch should remain authoritative through the hold boundary");
  require(!stomper::hasAbletonTunerPriority(stalePriority, 2000.0 + stomper::ui::abletonTunerHoldMs() + 1.0, stomper::ui::abletonTunerHoldMs()),
          "a valid Ableton pitch should expire when no newer packet arrives");
}

void testTunerCore() {
  const auto e2 = stomper::frequencyToNote(82.4069);
  require(e2 && e2->label == "E2" && e2->inTune, "E2 bass note should map accurately");

  const auto a4 = sine(440.0, 48000.0, 8192);
  const auto a4State = stomper::getTunerState(a4.data(), static_cast<int>(a4.size()), 48000.0);
  require(a4State.active && a4State.note && a4State.note->label == "A4", "sine A4 should be detected as A4");
  require(std::abs(a4State.frequency - 440.0) < 1.0, "A4 frequency should be close to 440Hz");

  const auto lowB = sine(30.8677, 48000.0, 8192);
  const auto lowBState = stomper::getTunerState(lowB.data(), static_cast<int>(lowB.size()), 48000.0);
  require(lowBState.active && lowBState.note && lowBState.note->label == "B0", "five-string bass low B should be detected");

  const auto quietE2Raw = scaled(sine(82.4069, 48000.0, 8192), 0.018f);
  const float quietE2Peak = peakInWindow(quietE2Raw, 0, static_cast<int>(quietE2Raw.size()));
  require(quietE2Peak < 0.02f, "quiet live input fixture should sit below the visual audio floor");
  require(stomper::ui::shouldAnalyzeTunerInput(quietE2Peak), "quiet live input should still open tuner analysis");
  const auto quietE2Analysed = scaled(quietE2Raw, stomper::tunerAnalysisGainForPeak(quietE2Peak));
  const auto quietE2State = stomper::getTunerState(quietE2Analysed.data(), static_cast<int>(quietE2Analysed.size()), 48000.0);
  require(quietE2State.active && quietE2State.note && quietE2State.note->label == "E2", "quiet live E2 should tune after automatic analysis gain");
}

void testPolyTunerCore() {
  const auto guitar = chord({82.4069, 110.0, 146.832, 195.998, 246.942, 329.628}, 48000.0, 8192);
  const auto guitarState = stomper::getPolyTunerState(guitar.data(), static_cast<int>(guitar.size()), 48000.0);
  require(guitarState.active, "poly guitar strum should be active");
  require(!guitarState.fallbackMono, "poly guitar strum should not use mono fallback");
  require(guitarState.profile == stomper::TuningProfile::GuitarStandard, "standard guitar strum should choose guitar profile");
  require(guitarState.strings.size() == 6, "standard guitar profile should expose six strings");
  for (const auto& stringState : guitarState.strings) {
    require(stringState.active, "every standard guitar string should be active in an EADGBE strum");
    require(stringState.inTune, "standard guitar strum should be in tune");
  }

  const auto unevenGuitar = weightedChord({{82.4069, 0.35}, {110.0, 0.25}, {146.832, 0.28}, {195.998, 1.0}, {246.942, 0.32}, {329.628, 0.30}}, 48000.0, 8192);
  const auto unevenGuitarState = stomper::getPolyTunerState(unevenGuitar.data(), static_cast<int>(unevenGuitar.size()), 48000.0);
  require(unevenGuitarState.active, "uneven real-world guitar strum should be active");
  require(!unevenGuitarState.fallbackMono, "uneven real-world guitar strum should stay in poly mode instead of returning to fine");
  require(unevenGuitarState.activeStringCount >= 4, "uneven real-world guitar strum should keep multiple string lanes active");

  const auto frontLoadedGuitar = weightedChord({{82.4069, 1.0}, {110.0, 0.18}, {146.832, 0.20}, {195.998, 0.22}, {246.942, 0.18}, {329.628, 0.80}}, 48000.0, 8192);
  const auto frontLoadedGuitarState = stomper::getPolyTunerState(frontLoadedGuitar.data(), static_cast<int>(frontLoadedGuitar.size()), 48000.0);
  require(frontLoadedGuitarState.active, "front-loaded full guitar strum should be active");
  require(!frontLoadedGuitarState.fallbackMono, "front-loaded full guitar strum should stay in poly matrix mode");
  require(frontLoadedGuitarState.activeStringCount >= 3, "front-loaded full guitar strum should keep more than one string lane active");

  const auto weakGStageStrum = weightedChord({{82.4069, 1.0}, {110.0, 0.60}, {146.832, 0.50}, {195.998, 0.45}, {246.942, 0.85}, {329.628, 0.68}}, 48000.0, 8192);
  const auto weakGStageStrumState = stomper::getPolyTunerState(weakGStageStrum.data(), static_cast<int>(weakGStageStrum.size()), 48000.0);
  require(weakGStageStrumState.active, "stage full guitar strum with weak G should be active");
  require(!weakGStageStrumState.fallbackMono, "stage full guitar strum with weak G should stay in poly matrix mode");
  require(weakGStageStrumState.strings.size() == 6 && weakGStageStrumState.strings[3].active, "stage full guitar strum should keep the G string visible even when it is weaker");

  const auto single = sine(82.4069, 48000.0, 8192);
  const auto singleState = stomper::getPolyTunerState(single.data(), static_cast<int>(single.size()), 48000.0);
  require(singleState.active, "single string in poly mode should remain active");
  require(singleState.fallbackMono, "single string in poly mode should use mono fallback");
  require(singleState.activeStringCount == 1, "single string in poly mode should light only one string lane");
  require(singleState.mono.note && singleState.mono.note->label == "E2", "single string fallback should retain mono note label");

  const auto harmonicSingle = harmonicString(82.4069, 48000.0, 8192);
  const auto harmonicSingleState = stomper::getPolyTunerState(harmonicSingle.data(), static_cast<int>(harmonicSingle.size()), 48000.0);
  require(harmonicSingleState.active, "harmonic-rich single string should remain active");
  require(harmonicSingleState.fallbackMono, "harmonic-rich single string should open the poly focus tuner");
  require(harmonicSingleState.activeStringCount == 1, "harmonic-rich single string should not light extra string lanes from overtones");
  require(harmonicSingleState.mono.note && harmonicSingleState.mono.note->label == "E2", "harmonic-rich single string should keep the fundamental note in focus");

  const auto lowStringWithBleed = weightedChord({{82.4069, 1.0}, {110.0, 0.16}, {146.832, 0.12}}, 48000.0, 8192);
  const auto lowStringWithBleedState = stomper::getPolyTunerState(lowStringWithBleed.data(), static_cast<int>(lowStringWithBleed.size()), 48000.0);
  require(lowStringWithBleedState.fallbackMono, "dominant low E with weak adjacent lane bleed should open the poly focus tuner");
  require(lowStringWithBleedState.activeStringCount == 1, "dominant low E with weak adjacent lane bleed should not stay displayed as multiple strings");
  require(lowStringWithBleedState.mono.note && lowStringWithBleedState.mono.note->label == "E2", "dominant low E bleed fallback should keep the E2 note");

  const auto noisyLowStringWithBleed = lowStringWithOvertoneBleed(48000.0, 8192);
  const auto noisyLowStringWithBleedState = stomper::getPolyTunerState(noisyLowStringWithBleed.data(), static_cast<int>(noisyLowStringWithBleed.size()), 48000.0);
  require(noisyLowStringWithBleedState.fallbackMono, "noisy dominant low E with overtone bleed should open the poly focus tuner");
  require(noisyLowStringWithBleedState.activeStringCount == 1, "noisy dominant low E with overtone bleed should not stay displayed as multiple strings");
  require(noisyLowStringWithBleedState.mono.note && noisyLowStringWithBleedState.mono.note->label == "E2", "noisy dominant low E bleed fallback should keep the E2 note");
  const auto stableNoisyLowString = stomper::getStableMonoTunerState(noisyLowStringWithBleed.data(), static_cast<int>(noisyLowStringWithBleed.size()), 48000.0);
  require(stableNoisyLowString.active && stableNoisyLowString.note && stableNoisyLowString.note->label == "E2",
          "mono display modes should reuse the poly focus note instead of showing a low sub-harmonic");

  const auto stageLowString = stageLowStringWithStrongBleed(48000.0, 8192);
  const auto stageLowStringState = stomper::getPolyTunerState(stageLowString.data(), static_cast<int>(stageLowString.size()), 48000.0);
  require(stageLowStringState.fallbackMono, "stage low E with strong harmonic bleed should open unitary poly focus");
  require(stageLowStringState.activeStringCount == 1, "stage low E with strong harmonic bleed should collapse to one string");
  require(stageLowStringState.mono.note && stageLowStringState.mono.note->label == "E2", "stage low E focus should keep the E2 note");

  const auto stageAString = stageAStringWithStrongBleed(48000.0, 8192);
  const auto stageAStringState = stomper::getPolyTunerState(stageAString.data(), static_cast<int>(stageAString.size()), 48000.0);
  require(stageAStringState.fallbackMono, "stage A string with strong harmonic bleed should open unitary poly focus");
  require(stageAStringState.activeStringCount == 1, "stage A string with strong harmonic bleed should collapse to one string");
  require(stageAStringState.mono.note && stageAStringState.mono.note->label == "A2", "stage A focus should keep the A2 note");

  const auto resonantLowE = resonantLowEString(48000.0, 8192);
  const auto resonantLowEState = stomper::getPolyTunerState(resonantLowE.data(), static_cast<int>(resonantLowE.size()), 48000.0);
  require(resonantLowEState.fallbackMono, "low E with sympathetic resonance should still open unitary poly focus");
  require(resonantLowEState.activeStringCount == 1, "low E sympathetic resonance should collapse to one string instead of a fake strum");
  require(resonantLowEState.mono.note && resonantLowEState.mono.note->label == "E2", "low E sympathetic resonance focus should keep E2");

  const auto resonantA = resonantAString(48000.0, 8192);
  const auto resonantAState = stomper::getPolyTunerState(resonantA.data(), static_cast<int>(resonantA.size()), 48000.0);
  require(resonantAState.fallbackMono, "A string with sympathetic resonance should still open unitary poly focus");
  require(resonantAState.activeStringCount == 1, "A sympathetic resonance should collapse to one string instead of a fake strum");
  require(resonantAState.mono.note && resonantAState.mono.note->label == "A2", "A sympathetic resonance focus should keep A2");
  const auto stableResonantA = stomper::getStableMonoTunerState(resonantA.data(), static_cast<int>(resonantA.size()), 48000.0);
  require(stableResonantA.active && stableResonantA.note && stableResonantA.note->label == "A2",
          "mono display modes should stay on A2 when the poly focus has identified the A string");

  const auto wideResonantLowE = wideResonantLowEString(48000.0, 8192);
  const auto wideResonantLowEState = stomper::getPolyTunerState(wideResonantLowE.data(), static_cast<int>(wideResonantLowE.size()), 48000.0);
  require(wideResonantLowEState.fallbackMono, "low E with wide sympathetic resonance should still open unitary poly focus");
  require(wideResonantLowEState.activeStringCount == 1, "wide low E resonance should collapse to one string instead of a fake full strum");
  require(wideResonantLowEState.mono.note && wideResonantLowEState.mono.note->label == "E2", "wide low E resonance focus should keep E2");

  const auto wideResonantA = wideResonantAString(48000.0, 8192);
  const auto wideResonantAState = stomper::getPolyTunerState(wideResonantA.data(), static_cast<int>(wideResonantA.size()), 48000.0);
  require(wideResonantAState.fallbackMono, "A string with wide sympathetic resonance should still open unitary poly focus");
  require(wideResonantAState.activeStringCount == 1, "wide A resonance should collapse to one string instead of a fake full strum");
  require(wideResonantAState.mono.note && wideResonantAState.mono.note->label == "A2", "wide A resonance focus should keep A2");

  const auto sharpG = chord({82.4069, 110.0, 146.832, shifted(195.998, 15.0), 246.942, 329.628}, 48000.0, 8192);
  const auto sharpGState = stomper::getPolyTunerState(sharpG.data(), static_cast<int>(sharpG.size()), 48000.0);
  require(sharpGState.active && sharpGState.strings.size() == 6, "sharp G guitar strum should produce six lane states");
  require(sharpGState.strings[3].active, "G string lane should be active");
  require(sharpGState.strings[3].cents > 8, "sharp G string should report positive cents");
  require(!sharpGState.strings[3].inTune, "sharp G string should not be marked in tune");

  const auto bass4 = chord({41.2034, 55.0, 73.4162, 97.9989}, 48000.0, 8192);
  const auto bass4State = stomper::getPolyTunerState(bass4.data(), static_cast<int>(bass4.size()), 48000.0);
  require(bass4State.active, "standard four-string bass strum should be active");
  require(bass4State.profile == stomper::TuningProfile::Bass4Standard, "standard four-string bass should choose bass 4 profile");
  require(bass4State.strings.size() == 4, "bass 4 profile should expose four strings");

  stomper::PolyTunerOptions bass5Options;
  bass5Options.profile = stomper::TuningProfile::Bass5Standard;
  const auto bass5 = chord({30.8677, 41.2034, 55.0, 73.4162, 97.9989}, 48000.0, 8192);
  const auto bass5State = stomper::getPolyTunerState(bass5.data(), static_cast<int>(bass5.size()), 48000.0, {}, bass5Options);
  require(bass5State.active, "standard five-string bass strum should be active");
  require(bass5State.strings.size() == 5, "bass 5 profile should expose five strings");
  require(bass5State.strings.front().active, "low B lane should be active in bass 5 profile");

  std::vector<float> silence(8192);
  const auto silentState = stomper::getPolyTunerState(silence.data(), static_cast<int>(silence.size()), 48000.0);
  require(!silentState.active, "poly tuner should be inactive on silence");
  require(!silentState.fallbackMono, "poly tuner should not fallback on silence");

  const auto noise = deterministicNoise(8192, 0.04f);
  const auto noiseState = stomper::getPolyTunerState(noise.data(), static_cast<int>(noise.size()), 48000.0);
  require(!noiseState.active, "poly tuner should reject unpitched noise above the RMS threshold");

  auto weakNoisyString = deterministicNoise(8192, 0.03f);
  const auto weakE2 = sine(82.4069, 48000.0, 8192);
  for (std::size_t i = 0; i < weakNoisyString.size(); ++i) {
    weakNoisyString[i] += weakE2[i] * 0.09f;
  }
  const auto weakNoisyState = stomper::getPolyTunerState(weakNoisyString.data(), static_cast<int>(weakNoisyString.size()), 48000.0);
  require(!weakNoisyState.fallbackMono, "poly tuner should not open mono focus for weak string buried in input noise");

  const auto longGuitar = chord({82.4069, 110.0, 146.832, 195.998, 246.942, 329.628}, 48000.0, 50000);
  const auto longGuitarState = stomper::getPolyTunerState(longGuitar.data(), static_cast<int>(longGuitar.size()), 48000.0);
  require(longGuitarState.active && longGuitarState.activeStringCount >= 5, "poly tuner should support public buffer sizes above 46340 samples");
}

void testRealTunerCaptureFixture() {
  const auto fixture = readWavFixture(std::filesystem::path(STOMPER_TEST_FIXTURE_DIR) / "teste.wav");
  require(fixture.sampleRate == 44100, "real tuner capture should preserve the recorded 44.1kHz sample rate");
  require(fixture.channels == 2, "real tuner capture should preserve the recorded stereo Line 1/2 shape");
  require(fixture.bitsPerSample == 24, "real tuner capture should preserve the recorded 24-bit PCM depth");

  const int analysisChannel = std::min(1, fixture.channels - 1);
  const auto& samples = fixture.samplesByChannel[static_cast<std::size_t>(analysisChannel)];
  const auto analysisSamples = applyTunerAppGain(samples, 512);
  if (std::getenv("STOMPER_TUNER_DIAGNOSTICS") != nullptr) {
    printRealTunerDiagnostics(fixture, samples, analysisSamples, "teste.wav app-gain path");
  }
  constexpr int windowSize = 8192;
  constexpr int hopSize = 4096;
  int intentionalFrames = 0;
  int monoActiveFrames = 0;
  int polyActiveFrames = 0;
  int polyFocusFrames = 0;
  int polyMatrixFrames = 0;
  int continuityIntentionalFrames = 0;
  int continuityPolyActiveFrames = 0;
  int longestPolyDropoutRun = 0;
  int currentPolyDropoutRun = 0;
  int invalidPolyFallbackFrames = 0;
  std::set<std::string> monoLabels;

  for (int start = 0; start + windowSize <= static_cast<int>(samples.size()); start += hopSize) {
    const float peak = peakInWindow(samples, start, windowSize);
    const auto* frame = analysisSamples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));

    if (peak >= 0.008f) {
      ++continuityIntentionalFrames;
      if (poly.active) {
        ++continuityPolyActiveFrames;
        currentPolyDropoutRun = 0;
      } else {
        ++currentPolyDropoutRun;
        longestPolyDropoutRun = std::max(longestPolyDropoutRun, currentPolyDropoutRun);
      }
    }

    if (!stomper::ui::shouldAnalyzeTunerInput(peak)) {
      continue;
    }

    ++intentionalFrames;
    if (mono.active && mono.note) {
      ++monoActiveFrames;
      monoLabels.insert(mono.note->label);
    }

    if (poly.active) {
      ++polyActiveFrames;
      if (poly.fallbackMono) {
        const int monoMidi = poly.mono.note ? poly.mono.note->midi : -1;
        const int matchingActiveStrings = static_cast<int>(std::count_if(poly.strings.begin(), poly.strings.end(), [monoMidi](const stomper::PolyStringState& stringState) {
          return stringState.active && stringState.string.midi == monoMidi;
        }));
        if (monoMidi < 0 || poly.activeStringCount != 1 || matchingActiveStrings != 1) {
          ++invalidPolyFallbackFrames;
        }
      }
      if (poly.fallbackMono) {
        ++polyFocusFrames;
      } else if (poly.activeStringCount >= 2) {
        ++polyMatrixFrames;
      }
    }

  }

  const auto summary = "frames=" + std::to_string(intentionalFrames)
    + " mono=" + std::to_string(monoActiveFrames)
    + " poly=" + std::to_string(polyActiveFrames)
    + " focus=" + std::to_string(polyFocusFrames)
    + " matrix=" + std::to_string(polyMatrixFrames)
    + " continuityFrames=" + std::to_string(continuityIntentionalFrames)
    + " continuityPoly=" + std::to_string(continuityPolyActiveFrames)
    + " longestDropout=" + std::to_string(longestPolyDropoutRun)
    + " invalidFallback=" + std::to_string(invalidPolyFallbackFrames)
    + " notes=" + noteSetSummary(monoLabels);
  require(intentionalFrames >= 12, "real tuner capture should contain enough intentional signal frames: " + summary);
  require(monoActiveFrames >= 8, "real tuner capture should produce stable mono tuner detections: " + summary);
  require(polyActiveFrames >= 8, "real tuner capture should produce active poly tuner detections: " + summary);
  require(polyFocusFrames >= 2, "real tuner capture should include unitary focus moments: " + summary);
  require(polyMatrixFrames >= 2, "real tuner capture should include poly matrix moments: " + summary);
  require(monoLabels.size() >= 2, "real tuner capture should exercise more than one played note: " + summary);
  require(continuityIntentionalFrames >= 24, "real tuner capture should include enough note tail frames: " + summary);
  require(continuityPolyActiveFrames * 100 >= continuityIntentionalFrames * 82, "poly tuner should keep strings alive through note tails: " + summary);
  require(longestPolyDropoutRun <= 2, "poly tuner should not switch off for long runs while note tails are present: " + summary);
  require(invalidPolyFallbackFrames == 0, "poly fallback focus should never erase every matching string lane: " + summary);
}

void testLiveLowGainGuitarFixture() {
  const auto fixturePath = findLiveLowGainWavFixture();
  if (!fixturePath) {
    std::cout << "SKIP: live low-gain guitar WAV fixture was not found in Music\n";
    return;
  }

  const auto fixture = readWavFixture(*fixturePath);
  require(fixture.sampleRate == 44100, "live low-gain fixture should preserve the recorded 44.1kHz sample rate");
  require(fixture.channels >= 2, "live low-gain fixture should preserve the stereo input shape");

  std::vector<const float*> channelData;
  for (const auto& channel : fixture.samplesByChannel) {
    channelData.push_back(channel.data());
  }

  const int probeSamples = std::min(8192, static_cast<int>(fixture.samplesByChannel[0].size()));
  const int selectedChannel = stomper::selectTunerInputChannelIndex(channelData.data(),
                                                                   static_cast<int>(channelData.size()),
                                                                   probeSamples,
                                                                   stomper::tunerPreferredInputChannelIndex());
  require(selectedChannel == 1, "live low-gain fixture should analyse physical input channel 2");

  const auto& ignoredChannel = fixture.samplesByChannel[0];
  const auto& samples = fixture.samplesByChannel[static_cast<std::size_t>(selectedChannel)];
  require(peakInWindow(ignoredChannel, 0, static_cast<int>(ignoredChannel.size())) < 0.006f,
          "live low-gain fixture channel 1 should stay below the tuner start gate");
  require(peakInWindow(samples, 0, static_cast<int>(samples.size())) > 0.02f,
          "live low-gain fixture channel 2 should contain the guitar signal");

  const auto analysisSamples = applyTunerAppGain(samples, 512);
  constexpr int windowSize = 8192;
  constexpr int hopSize = 4096;
  int intentionalFrames = 0;
  int quietIntentionalFrames = 0;
  int monoActiveFrames = 0;
  int polyActiveFrames = 0;
  float maxFramePeak = 0.0f;
  std::map<std::string, int> monoLabelCounts;
  std::map<std::string, int> polyLaneCounts;

  for (int start = 0; start + windowSize <= static_cast<int>(samples.size()); start += hopSize) {
    const float peak = peakInWindow(samples, start, windowSize);
    maxFramePeak = std::max(maxFramePeak, peak);
    if (!stomper::ui::shouldAnalyzeTunerInput(peak)) {
      continue;
    }

    ++intentionalFrames;
    if (!stomper::ui::shouldShowAudioLevel(peak)) {
      ++quietIntentionalFrames;
    }

    const auto* frame = analysisSamples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    if (mono.active && mono.note) {
      ++monoActiveFrames;
      ++monoLabelCounts[mono.note->label];
    }
    if (poly.active) {
      ++polyActiveFrames;
      for (const auto& stringState : poly.strings) {
        if (stringState.active) {
          ++polyLaneCounts[stringState.string.label];
        }
      }
    }
  }

  const auto summary = "frames=" + std::to_string(intentionalFrames)
    + " quiet=" + std::to_string(quietIntentionalFrames)
    + " mono=" + std::to_string(monoActiveFrames)
    + " poly=" + std::to_string(polyActiveFrames);
  if (std::getenv("STOMPER_LIVE_TUNER_DIAGNOSTICS") != nullptr) {
    auto mapSummary = [](const std::map<std::string, int>& counts) {
      std::ostringstream output;
      bool first = true;
      for (const auto& [label, count] : counts) {
        if (!first) {
          output << ' ';
        }
        output << label << '=' << count;
        first = false;
      }
      return output.str();
    };
    auto channelQaSummary = [&](int channelIndex) {
      const auto& channelSamples = fixture.samplesByChannel[static_cast<std::size_t>(channelIndex)];
      const auto channelAnalysisSamples = applyTunerAppGain(channelSamples, 512);
      int strictGateFrames = 0;
      int ultraLowGateFrames = 0;
      int monoFrames = 0;
      int polyFrames = 0;
      float channelMaxPeak = 0.0f;
      std::map<std::string, int> channelMonoLabels;
      for (int start = 0; start + windowSize <= static_cast<int>(channelSamples.size()); start += hopSize) {
        const float peak = peakInWindow(channelSamples, start, windowSize);
        channelMaxPeak = std::max(channelMaxPeak, peak);
        if (peak >= 0.006f) {
          ++strictGateFrames;
        }
        if (peak >= 0.0015f) {
          ++ultraLowGateFrames;
        }
        const auto* frame = channelAnalysisSamples.data() + start;
        const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
        const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
        if (mono.active && mono.note) {
          ++monoFrames;
          ++channelMonoLabels[mono.note->label];
        }
        if (poly.active) {
          ++polyFrames;
        }
      }
      std::cout << "[live-low-gain-qa] channel=" << (channelIndex + 1)
                << " maxPeak=" << channelMaxPeak
                << " gate0.006=" << strictGateFrames
                << " gate0.0015=" << ultraLowGateFrames
                << " mono=" << monoFrames
                << " poly=" << polyFrames
                << " monoNotes={" << mapSummary(channelMonoLabels) << "}"
                << '\n';
    };

    std::cout << "[live-low-gain-qa] file=" << fixturePath->string()
              << " sampleRate=" << fixture.sampleRate
              << " channels=" << fixture.channels
              << " selectedChannel=" << (selectedChannel + 1)
              << " maxPeak=" << maxFramePeak
              << " " << summary
              << " monoNotes={" << mapSummary(monoLabelCounts) << "}"
              << " polyLanes={" << mapSummary(polyLaneCounts) << "}"
              << '\n';
    for (int channelIndex = 0; channelIndex < fixture.channels; ++channelIndex) {
      channelQaSummary(channelIndex);
    }
  }
  require(intentionalFrames >= 250, "live low-gain fixture should open tuner analysis for most played frames: " + summary);
  require(quietIntentionalFrames >= 25, "live low-gain fixture should include analysed frames below the visual audio meter floor: " + summary);
  require(monoActiveFrames >= 80, "live low-gain fixture should produce stable mono note detections: " + summary);
  require(polyActiveFrames >= 120, "live low-gain fixture should keep poly tuner active through the low-gain input: " + summary);

  const auto stageMinimumSamples = scaled(samples, 0.01f);
  const auto stageMinimumAnalysisSamples = applyTunerAppGain(stageMinimumSamples, 512);
  int stageMinimumIntentionalFrames = 0;
  int stageMinimumMonoActiveFrames = 0;
  int stageMinimumPolyActiveFrames = 0;
  float stageMinimumMaxPeak = 0.0f;
  for (int start = 0; start + windowSize <= static_cast<int>(stageMinimumSamples.size()); start += hopSize) {
    const float peak = peakInWindow(stageMinimumSamples, start, windowSize);
    stageMinimumMaxPeak = std::max(stageMinimumMaxPeak, peak);
    if (!stomper::ui::shouldAnalyzeTunerInput(peak)) {
      continue;
    }

    ++stageMinimumIntentionalFrames;
    const auto* frame = stageMinimumAnalysisSamples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    if (mono.active && mono.note) {
      ++stageMinimumMonoActiveFrames;
    }
    if (poly.active) {
      ++stageMinimumPolyActiveFrames;
    }
  }

  const auto stageMinimumSummary = "maxPeak=" + std::to_string(stageMinimumMaxPeak)
    + " frames=" + std::to_string(stageMinimumIntentionalFrames)
    + " mono=" + std::to_string(stageMinimumMonoActiveFrames)
    + " poly=" + std::to_string(stageMinimumPolyActiveFrames);
  require(stageMinimumMaxPeak < 0.003f, "stage-minimum fixture should reproduce the very low live input level: " + stageMinimumSummary);
  require(stageMinimumIntentionalFrames >= 120, "stage-minimum fixture should still open tuner analysis: " + stageMinimumSummary);
  require(stageMinimumMonoActiveFrames >= 40, "stage-minimum fixture should still detect mono notes after automatic gain: " + stageMinimumSummary);
  require(stageMinimumPolyActiveFrames >= 60, "stage-minimum fixture should still keep poly active after automatic gain: " + stageMinimumSummary);
}

void testReferenceGuitarTunerMp3Fixture() {
  const auto fixturePath = findReferenceTunerMp3Fixture();
  if (!fixturePath) {
    std::cout << "SKIP: reference guitar tuner MP3 fixture was not found in Downloads\n";
    return;
  }

  const auto fixture = readJuceAudioFixture(*fixturePath);
  require(fixture.sampleRate > 0, "reference guitar tuner MP3 should report a valid sample rate");
  require(fixture.channels > 0, "reference guitar tuner MP3 should report at least one channel");

  const auto samples = mixToMono(fixture);
  const auto analysisSamples = applyTunerAppGain(samples, 512);
  if (std::getenv("STOMPER_REFERENCE_TUNER_DIAGNOSTICS") != nullptr) {
    printReferenceTunerDiagnostics(fixture, samples, analysisSamples);
  }

  constexpr int windowSize = 8192;
  constexpr int hopSize = 4096;
  constexpr int maxReferenceCents = stomper::inTuneCents;
  const std::array<int, 6> expectedMidis{40, 45, 50, 55, 59, 64};
  std::map<int, int> monoFrames;
  std::map<int, int> polyFrames;
  int intentionalFrames = 0;
  int monoActiveFrames = 0;
  int monoExpectedFrames = 0;
  int polyActiveFrames = 0;
  int polyExpectedFrames = 0;

  const auto isExpected = [&](int midi) {
    return std::find(expectedMidis.begin(), expectedMidis.end(), midi) != expectedMidis.end();
  };

  for (int start = 0; start + windowSize <= static_cast<int>(analysisSamples.size()); start += hopSize) {
    const float peak = peakInWindow(samples, start, windowSize);
    if (!stomper::ui::shouldAnalyzeTunerInput(peak)) {
      continue;
    }

    ++intentionalFrames;
    const auto* frame = analysisSamples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    if (mono.active && mono.note) {
      ++monoActiveFrames;
    }
    if (mono.active && mono.note && isExpected(mono.note->midi) && mono.note->absCents <= maxReferenceCents) {
      ++monoFrames[mono.note->midi];
      ++monoExpectedFrames;
    }

    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    if (poly.active) {
      ++polyActiveFrames;
    }
    bool countedPolyFrame = false;
    for (const auto& stringState : poly.strings) {
      if (stringState.active && isExpected(stringState.string.midi) && stringState.absCents <= maxReferenceCents) {
        ++polyFrames[stringState.string.midi];
        countedPolyFrame = true;
      }
    }
    if (countedPolyFrame) {
      ++polyExpectedFrames;
    }
  }

  std::ostringstream summary;
  summary << "intentional=" << intentionalFrames
          << " monoActive=" << monoActiveFrames
          << " monoExpected=" << monoExpectedFrames
          << " polyActive=" << polyActiveFrames
          << " polyExpected=" << polyExpectedFrames;
  for (const int midi : expectedMidis) {
    summary << ' ' << midiLabel(midi)
            << "(mono=" << monoFrames[midi]
            << ",poly=" << polyFrames[midi] << ')';
  }

  require(intentionalFrames >= 60, "reference guitar tuner MP3 should contain enough intentional tuner frames: " + summary.str());
  require(monoExpectedFrames * 100 >= monoActiveFrames * 86, "mono tuner should keep most active reference frames on tuned EADGBE notes: " + summary.str());
  require(polyExpectedFrames * 100 >= polyActiveFrames * 86, "poly tuner should keep most active reference frames on tuned EADGBE lanes: " + summary.str());
  for (const int midi : expectedMidis) {
    require(monoFrames[midi] >= 6, "mono tuner should accurately detect tuned reference string " + midiLabel(midi) + ": " + summary.str());
    require(polyFrames[midi] >= 6, "poly tuner should accurately detect tuned reference string " + midiLabel(midi) + ": " + summary.str());
  }
}

void testUiRules() {
  require(stomper::ui::targetFrameRateHz() == 144, "UI animation target should match 144Hz displays");
  require(stomper::ui::tapPulseDurationMs() >= 500.0, "tap pulse should last long enough to keep breathing after the hit");
  require(stomper::ui::tapPulseLevel(-1.0) == 0.0, "negative tap pulse age should be invisible");
  require(stomper::ui::tapPulseLevel(60.0) > 0.0, "tap pulse should be visible shortly after a tap");
  require(stomper::ui::tapPulseLevel(260.0) > stomper::ui::tapPulseLevel(60.0), "tap pulse should ease into a visible peak");
  require(stomper::ui::tapPulseLevel(stomper::ui::tapPulseDurationMs() + 1.0) == 0.0, "tap pulse should stop after its duration");
  require(!stomper::ui::shouldRunTapPulseClock(true, -10000.0, 1000.0), "manual tap should not keep the visual tap pulse clock running without Ableton");
  require(stomper::ui::shouldRunTapPulseClock(false, 1000.0, 3000.0), "recent Ableton tempo should keep Tap blinking even when transport is stopped");
  require(!stomper::ui::shouldRunTapPulseClock(false, 1000.0, 1000.0 + stomper::ui::abletonTempoClockHoldMs() + 1.0),
          "stale Ableton tempo should not keep Tap blinking forever");
  require(!stomper::ui::shouldPulseTapActionRow(1000.0, 1060.0), "CC49 should not highlight the tap action row because display tempo is Ableton-only");
  require(stomper::ui::actionCcColumnWidth() >= 116.0f, "action rows need a protected CC column");
  require(stomper::ui::actionColourForCc(50) != stomper::ui::actionColourForCc(51), "Delay and Reverb should have distinct active colours");
  require(stomper::ui::actionColourForCc(49) != stomper::ui::actionColourForCc(66), "Tap and Tuner should not share active colours");
  require(stomper::ui::actionColourForCc(0) == 0xfffacc15, "internal action should use amber");
  require(stomper::ui::topBarSubtitleText("Ultimo MIDI: CC46 CH1 127", "Ableton: Guitar / Chorus") == "Ableton: Guitar / Chorus",
          "Ableton track/scene context should not be overwritten by transient MIDI messages");
  require(stomper::ui::topBarSubtitleText("Conectado: StomperAYRES", "") == "Conectado: StomperAYRES",
          "top bar should fall back to the normal subtitle when Ableton has not reported context");
  require(!stomper::ui::shouldShowTunerTypeSelector(false), "tuner mode selector should be hidden outside tuner mode");
  require(stomper::ui::shouldShowTunerTypeSelector(true), "tuner mode selector should appear inside tuner mode");
  require(stomper::ui::polyMatrixRows() == 7, "poly matrix should use seven LED rows");
  require(stomper::ui::polyMatrixCenterRow() == 3, "poly matrix center row should be row 3");
  require(stomper::ui::polyMatrixRowForCents(0) == stomper::ui::polyMatrixCenterRow(), "in-tune strings should light the center row");
  require(stomper::ui::polyMatrixRowForCents(5) == stomper::ui::polyMatrixCenterRow(), "small sharp drift should stay centered");
  require(stomper::ui::polyMatrixRowForCents(12) < stomper::ui::polyMatrixCenterRow(), "sharp strings should light above center");
  require(stomper::ui::polyMatrixRowForCents(36) == 0, "very sharp strings should clamp to top row");
  require(stomper::ui::polyMatrixRowForCents(-12) > stomper::ui::polyMatrixCenterRow(), "flat strings should light below center");
  require(stomper::ui::polyMatrixRowForCents(-36) == stomper::ui::polyMatrixRows() - 1, "very flat strings should clamp to bottom row");
  require(stomper::ui::polyMatrixRowPositionForCents(0.0f) == static_cast<float>(stomper::ui::polyMatrixCenterRow()), "visual poly row should rest at center when in tune");
  require(stomper::ui::polyMatrixRowPositionForCents(14.0f) < static_cast<float>(stomper::ui::polyMatrixCenterRow()), "visual sharp strings should move upward continuously");
  require(stomper::ui::polyMatrixRowPositionForCents(-14.0f) > static_cast<float>(stomper::ui::polyMatrixCenterRow()), "visual flat strings should move downward continuously");
  require(stomper::ui::polyMatrixRowPositionForCents(80.0f) == 0.0f, "visual poly row should clamp very sharp values");
  require(stomper::ui::smoothTunerVisualCents(0.0f, 40.0f, 16.0) > 0.0f, "visual cents should move toward new readings");
  require(stomper::ui::smoothTunerVisualCents(0.0f, 40.0f, 16.0) < 40.0f, "visual cents should not jump to new readings in one frame");
  require(stomper::ui::smoothPolyVisualActivity(0.0f, true, 16.0) > 0.0f, "poly LEDs should fade in instead of snapping on");
  require(stomper::ui::smoothPolyVisualActivity(1.0f, false, 16.0) < 1.0f, "poly LEDs should fade out instead of snapping off");
  require(!stomper::ui::shouldShowPolyFocus(true, 1, 120.0), "poly mode should not jump to fine before focus stabilizes");
  require(stomper::ui::shouldShowPolyFocus(true, 1, 360.0), "poly mode should open fine after a stable single string");
  require(stomper::ui::shouldShowPolyFocus(true, 3, 360.0), "poly mode should trust single-string fallback even when harmonics light extra lanes");
  require(!stomper::ui::shouldShowPolyFocus(true, 0, 360.0), "poly focus should not open without an active string lane");
  require(!stomper::ui::shouldShowPolyFocus(false, 4, 500.0), "poly mode should stay in matrix view when the core does not request focus");
  require(!stomper::ui::shouldShowPolyFocus(false, 1, 500.0), "poly focus should require a mono fallback candidate");
  require(stomper::ui::shouldKeepPolyFallbackCandidate(true, 240.0), "poly focus candidate should survive a short matrix frame between detections");
  require(stomper::ui::shouldKeepPolyFallbackCandidate(true, 700.0), "poly focus candidate should survive sympathetic resonance flicker");
  require(!stomper::ui::shouldKeepPolyFallbackCandidate(true, 900.0), "poly focus candidate should reset after a real gap");
  require(stomper::ui::shouldHoldPolyFocus(true, 1900.0), "poly focus should stay open for two seconds after the detector finds one string");
  require(!stomper::ui::shouldHoldPolyFocus(true, 2600.0), "poly focus should release instead of leaving a ghost note forever");
  require(!stomper::ui::shouldShowAudioLevel(0.01f), "tuner footer should hide 1 percent idle noise");
  require(stomper::ui::shouldShowAudioLevel(0.03f), "tuner footer should show intentional input above the idle noise floor");
  const float boostedIdlePeak = 0.01f * stomper::tunerAnalysisGainForPeak(0.01f);
  require(boostedIdlePeak > 0.02f, "test fixture should represent idle noise after automatic analysis gain");
  require(stomper::ui::shouldAnalyzeTunerInput(0.01f), "tuner analysis gate should accept 1 percent low-gain stage input");
  require(stomper::ui::shouldAnalyzeTunerInput(0.006f), "tuner analysis gate should accept quiet intentional input below the visual meter floor");
  require(stomper::ui::shouldAnalyzeTunerInput(0.0006f), "tuner analysis gate should accept stage-minimum input around 0.06 percent");
  require(!stomper::ui::shouldAnalyzeTunerInput(0.0004f), "tuner analysis gate should still reject near-silence before a note is found");
  require(stomper::ui::shouldAnalyzeTunerInput(0.004f, true), "tuner analysis should keep following a detected string tail below the start threshold");
  require(stomper::ui::shouldAnalyzeTunerInput(0.00035f, true), "tuner analysis should keep following an extremely quiet detected string tail");
  require(!stomper::ui::shouldAnalyzeTunerInput(0.0002f, true), "tuner analysis should still drop real silence after the detected string tail fades");
  require(stomper::ui::shouldAnalyzeTunerInput(0.03f), "tuner analysis gate should accept raw input above the idle noise floor");
  require(stomper::ui::polyMatrixHoldMs() >= 650.0, "poly matrix lanes should hold long enough to avoid fast shutoff between analysis frames");
  require(stomper::ui::polyMatrixHoldMs() <= 1000.0, "poly matrix hold should not leave old strings visible for too long");
}

void testTunerInputStatus() {
  using stomper::ui::TunerInputStatus;

  require(stomper::ui::tunerInputStatus(false, 0, true, 0.02f, true) == TunerInputStatus::OpenFailed,
          "a stopped input device should report an open failure even when a stale note exists");
  require(stomper::ui::tunerInputStatus(true, -1, true, 0.02f, false) == TunerInputStatus::OpenQuiet,
          "an opened input without a selected channel should report quiet");
  require(stomper::ui::tunerInputStatus(true, 0, false, 0.02f, false) == TunerInputStatus::OpenQuiet,
          "an opened input without a filled analysis buffer should report quiet");
  require(stomper::ui::tunerInputStatus(true, 0, true, 0.0005f, false) == TunerInputStatus::OpenQuiet,
          "an opened input below the raw signal gate should report quiet");
  require(stomper::ui::tunerInputStatus(true, -1, true, 0.02f, true) == TunerInputStatus::OpenQuiet,
          "a stale pitch must not hide a missing selected input channel");
  require(stomper::ui::tunerInputStatus(true, 0, false, 0.02f, true) == TunerInputStatus::OpenQuiet,
          "a stale pitch must not hide an unfilled local analysis buffer");
  require(stomper::ui::tunerInputStatus(true, 0, true, 0.0005f, true) == TunerInputStatus::OpenQuiet,
          "a held pitch must not hide a local raw signal below the gate");
  require(stomper::ui::tunerInputStatus(true, 0, true, 0.02f, false) == TunerInputStatus::AudioNoStablePitch,
          "raw audio with no current stable pitch should request a played string");
  require(stomper::ui::tunerInputStatus(true, 0, true, 0.02f, true) == TunerInputStatus::NoteDetected,
          "a current stable pitch should report a detected note");
  require(stomper::ui::tunerInputStatusCode(TunerInputStatus::OpenFailed) == "open-failed",
          "open failures should use the diagnostic status code");
  require(stomper::ui::tunerInputStatusCode(TunerInputStatus::OpenQuiet) == "open-quiet",
          "quiet inputs should use the diagnostic status code");
  require(stomper::ui::tunerInputStatusCode(TunerInputStatus::AudioNoStablePitch) == "audio-no-pitch",
          "audio without pitch should use the diagnostic status code");
  require(stomper::ui::tunerInputStatusCode(TunerInputStatus::NoteDetected) == "note-detected",
          "detected notes should use the diagnostic status code");
}

void testAudioInputDiagnostics() {
  const float channel[] = {0.0f, -0.5f, 0.25f, 0.5f};
  const auto stats = stomper::measureAudioChannel(channel, 4);
  require(std::abs(stats.peak - 0.5f) < 0.0001f, "audio diagnostics should measure channel peak");
  require(std::abs(stats.rms - 0.375f) < 0.0001f, "audio diagnostics should measure channel RMS");

  stomper::AudioInputDiagnosticLine line;
  line.timestampIso = "2026-06-14T10:00:00-03:00";
  line.deviceName = "Logitech G435 Gaming Headset";
  line.deviceType = "Windows Audio";
  line.sampleRate = 48000.0;
  line.analysisSampleRate = 48000.0;
  line.bufferSize = 512;
  line.callbackSamples = 128;
  line.inputChannels = 1;
  line.preferredChannel = -1;
  line.selectedChannel = 0;
  line.analysisGain = 64.0f;
  line.displayPeak = 0.0006f;
  line.bufferFilled = true;
  line.channelStatsCount = 1;
  line.channelStats[0] = stomper::AudioChannelStats{0.020f, 0.010f};
  line.inputMode = "auto";
  line.routingReason = "auto-system-default";
  line.selectedPeak = 0.020f;
  line.selectedRms = 0.010f;
  line.analysisStatus = "audio-no-pitch";
  line.noteActive = false;
  line.activeSource = "interface";
  line.abletonPacketAgeMs = -1.0;
  line.abletonPitchValid = false;
  line.abletonOverrideActive = false;

  const auto json = stomper::formatAudioInputDiagnosticLine(line);
  require(json.find("\"event\":\"audio_probe\"") != std::string::npos, "audio diagnostics JSON should identify probe events");
  require(json.find("\"deviceName\":\"Logitech G435 Gaming Headset\"") != std::string::npos, "audio diagnostics JSON should include the actual mono input device");
  require(json.find("\"sampleRate\":48000") != std::string::npos, "audio diagnostics JSON should include sample rate");
  require(json.find("\"inputMode\":\"auto\"") != std::string::npos, "audio diagnostics JSON should include automatic routing mode");
  require(json.find("\"routingReason\":\"auto-system-default\"") != std::string::npos, "audio diagnostics JSON should include routing context");
  require(json.find("\"inputChannels\":1") != std::string::npos, "audio diagnostics JSON should include mono channel count");
  require(json.find("\"selectedChannel\":0") != std::string::npos, "audio diagnostics JSON should retain zero-based selected channel evidence");
  require(json.find("\"bufferFilled\":true") != std::string::npos, "audio diagnostics JSON should show when analysis has buffered audio");
  require(json.find("\"selectedPeak\":0.020000") != std::string::npos, "audio diagnostics JSON should include selected channel peak");
  require(json.find("\"selectedRms\":0.010000") != std::string::npos, "audio diagnostics JSON should include selected channel RMS");
  require(json.find("\"analysisStatus\":\"audio-no-pitch\"") != std::string::npos, "audio diagnostics JSON should distinguish audio without a stable pitch");
  require(json.find("\"activeSource\":\"interface\"") != std::string::npos, "audio diagnostics JSON should identify interface analysis");
  require(json.find("\"peak\":0.020000") != std::string::npos, "audio diagnostics JSON should include channel peak values");

  line.analysisStatus = "note-detected";
  line.noteActive = true;
  line.noteFrequency = 82.4069;
  line.noteCents = -3;
  line.noteConfidence = 0.96;
  line.activeSource = "ableton";
  line.abletonPacketAgeMs = 40.0;
  line.abletonPitchValid = true;
  line.abletonOverrideActive = true;
  const auto noteJson = stomper::formatAudioInputDiagnosticLine(line);
  require(noteJson.find("\"analysisStatus\":\"note-detected\"") != std::string::npos, "audio diagnostics JSON should record a detected note");
  require(noteJson.find("\"noteActive\":true") != std::string::npos, "audio diagnostics JSON should record an active note");
  require(noteJson.find("\"noteFrequency\":82.406900") != std::string::npos, "audio diagnostics JSON should include detected note frequency");
  require(noteJson.find("\"noteCents\":-3") != std::string::npos, "audio diagnostics JSON should include detected note cents");
  require(noteJson.find("\"noteConfidence\":0.960000") != std::string::npos, "audio diagnostics JSON should include note confidence");
  require(noteJson.find("\"activeSource\":\"ableton\"") != std::string::npos, "audio diagnostics JSON should identify Ableton override");
  require(noteJson.find("\"abletonPacketAgeMs\":40.000000") != std::string::npos, "audio diagnostics JSON should include Ableton packet age");
  require(noteJson.find("\"abletonPitchValid\":true") != std::string::npos, "audio diagnostics JSON should include Ableton pitch validity");
  require(noteJson.find("\"abletonOverrideActive\":true") != std::string::npos, "audio diagnostics JSON should record Ableton priority");

  line.activeSource = "interface";
  line.noteFrequency = 110.0;
  line.noteCents = 7;
  line.noteConfidence = 0.71;
  line.abletonPacketAgeMs = -1.0;
  line.abletonPitchValid = false;
  line.abletonOverrideActive = false;
  const auto polyLaneJson = stomper::formatAudioInputDiagnosticLine(line);
  require(polyLaneJson.find("\"noteActive\":true") != std::string::npos, "a selected active poly lane should remain an active diagnostic note");
  require(polyLaneJson.find("\"noteFrequency\":110.000000") != std::string::npos, "a selected active poly lane should preserve its string frequency");
  require(polyLaneJson.find("\"noteCents\":7") != std::string::npos, "a selected active poly lane should preserve its cents");
  require(polyLaneJson.find("\"noteConfidence\":0.710000") != std::string::npos, "a selected active poly lane should preserve its confidence");
  require(polyLaneJson.find("\"activeSource\":\"interface\"") != std::string::npos, "a selected active poly lane should remain attributed to the interface");
  require(polyLaneJson.find("\"abletonOverrideActive\":false") != std::string::npos, "a selected active interface lane should not claim an Ableton override");

  line.sampleRate = std::numeric_limits<double>::infinity();
  line.analysisSampleRate = std::numeric_limits<double>::quiet_NaN();
  line.analysisGain = std::numeric_limits<float>::infinity();
  line.displayPeak = std::numeric_limits<float>::quiet_NaN();
  line.selectedPeak = std::numeric_limits<float>::infinity();
  line.selectedRms = std::numeric_limits<float>::quiet_NaN();
  line.noteFrequency = std::numeric_limits<double>::infinity();
  line.noteConfidence = std::numeric_limits<double>::quiet_NaN();
  line.abletonPacketAgeMs = std::numeric_limits<double>::infinity();
  line.channelStats[0] = stomper::AudioChannelStats{
    std::numeric_limits<float>::infinity(),
    std::numeric_limits<float>::quiet_NaN(),
  };
  auto nonFiniteJson = stomper::formatAudioInputDiagnosticLine(line);
  std::transform(nonFiniteJson.begin(), nonFiniteJson.end(), nonFiniteJson.begin(), [](unsigned char character) {
    return static_cast<char>(std::tolower(character));
  });
  require(nonFiniteJson.find("nan") == std::string::npos && nonFiniteJson.find("inf") == std::string::npos,
          "audio diagnostics JSON must replace every non-finite number with a JSON-safe value");
}

} // namespace

int main() {
  testFootMap();
  testDeviceSelectionRules();
  testAudioInputSelection();
  testPedalState();
  testTapTempo();
  testAbletonParser();
  testAbletonTunerArbitrationRules();
  testTunerCore();
  testPolyTunerCore();
  testRealTunerCaptureFixture();
  testLiveLowGainGuitarFixture();
  testReferenceGuitarTunerMp3Fixture();
  testUiRules();
  testTunerInputStatus();
  testAudioInputDiagnostics();
  std::cout << "All StomperAYRES core tests passed.\n";
  return 0;
}
