#pragma once

#include <optional>
#include <string>
#include <vector>

namespace stomper {

struct NoteInfo {
  std::string name;
  int octave = 0;
  std::string label;
  int midi = 0;
  double frequency = 0.0;
  double targetFrequency = 0.0;
  int cents = 0;
  int absCents = 0;
  std::string direction;
  bool inTune = false;
};

struct PitchInfo {
  double frequency = 0.0;
  double clarity = 0.0;
  double confidence = 0.0;
  double rms = 0.0;
};

struct TunerState {
  bool active = false;
  double frequency = 0.0;
  double clarity = 0.0;
  double confidence = 0.0;
  double rms = 0.0;
  std::optional<NoteInfo> note;
};

enum class TuningProfile {
  Auto,
  GuitarStandard,
  Bass4Standard,
  Bass5Standard,
};

struct TuningString {
  std::string name;
  std::string label;
  int midi = 0;
  double frequency = 0.0;
};

struct PolyStringState {
  TuningString string;
  bool active = false;
  double energy = 0.0;
  double confidence = 0.0;
  int cents = 0;
  int absCents = 0;
  std::string direction;
  bool inTune = false;
};

struct PolyTunerState {
  bool active = false;
  TuningProfile profile = TuningProfile::GuitarStandard;
  std::vector<PolyStringState> strings;
  bool fallbackMono = false;
  int activeStringCount = 0;
  TunerState mono;
};

struct TunerOptions {
  double concertA = 440.0;
  double minFrequency = 25.0;
  double maxFrequency = 1400.0;
  double rmsThreshold = 0.006;
  double clarityThreshold = 0.42;
  double yinThreshold = 0.12;
  int analysisSize = 8192;
};

struct PolyTunerOptions {
  TuningProfile profile = TuningProfile::Auto;
  double minStringConfidence = 0.08;
  double minSignalRatio = 0.018;
  double dominanceRatio = 3.2;
  int centsRange = 36;
  int centsStep = 1;
};

constexpr int inTuneCents = 5;

std::optional<NoteInfo> frequencyToNote(double frequency, double concertA = 440.0);
std::vector<TuningString> stringsForProfile(TuningProfile profile, double concertA = 440.0);
int dominantInputChannelIndex(const float* const* inputChannelData, int numInputChannels, int numSamples);
int selectTunerInputChannelIndex(const float* const* inputChannelData, int numInputChannels, int numSamples, int preferredInputChannel);
float tunerAnalysisGainForPeak(float peak);
std::optional<PitchInfo> detectPitch(const float* buffer, int bufferSize, double sampleRate, const TunerOptions& options = {});
TunerState getTunerState(const float* buffer, int bufferSize, double sampleRate, const TunerOptions& options = {});
TunerState getStableMonoTunerState(const float* buffer,
                                   int bufferSize,
                                   double sampleRate,
                                   const TunerOptions& monoOptions = {},
                                   const PolyTunerOptions& polyOptions = {});
PolyTunerState getPolyTunerState(const float* buffer,
                                 int bufferSize,
                                 double sampleRate,
                                 const TunerOptions& monoOptions = {},
                                 const PolyTunerOptions& polyOptions = {});

} // namespace stomper
