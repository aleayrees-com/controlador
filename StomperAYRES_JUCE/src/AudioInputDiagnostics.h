#pragma once

#include <array>
#include <string>

namespace stomper {

constexpr int audioDiagnosticMaxChannels = 8;

struct AudioChannelStats {
  float peak = 0.0f;
  float rms = 0.0f;
};

struct AudioInputDiagnosticLine {
  std::string timestampIso;
  std::string deviceName;
  std::string deviceType;
  double sampleRate = 0.0;
  double analysisSampleRate = 0.0;
  int bufferSize = 0;
  int callbackSamples = 0;
  int inputChannels = 0;
  int preferredChannel = -1;
  int selectedChannel = -1;
  float analysisGain = 1.0f;
  float displayPeak = 0.0f;
  std::string inputMode{"auto"};
  std::string routingReason;
  float selectedPeak = 0.0f;
  float selectedRms = 0.0f;
  std::string analysisStatus{"open-failed"};
  bool noteActive = false;
  double noteFrequency = 0.0;
  int noteCents = 0;
  double noteConfidence = 0.0;
  std::string activeSource{"interface"};
  double abletonPacketAgeMs = -1.0;
  bool abletonPitchValid = false;
  bool abletonOverrideActive = false;
  bool tunerEnabled = false;
  bool bufferFilled = false;
  int channelStatsCount = 0;
  std::array<AudioChannelStats, audioDiagnosticMaxChannels> channelStats{};
};

AudioChannelStats measureAudioChannel(const float* samples, int numSamples);
std::string formatAudioInputDiagnosticLine(const AudioInputDiagnosticLine& line);

} // namespace stomper
