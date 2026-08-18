#include "AudioInputDiagnostics.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace stomper {
namespace {

std::string escapeJson(std::string value) {
  std::string escaped;
  escaped.reserve(value.size());
  for (const char character : value) {
    switch (character) {
      case '\\': escaped += "\\\\"; break;
      case '"': escaped += "\\\""; break;
      case '\n': escaped += "\\n"; break;
      case '\r': escaped += "\\r"; break;
      case '\t': escaped += "\\t"; break;
      default: escaped.push_back(character); break;
    }
  }
  return escaped;
}

double jsonSafeNumber(double value) {
  return std::isfinite(value) ? value : 0.0;
}

} // namespace

AudioChannelStats measureAudioChannel(const float* samples, int numSamples) {
  AudioChannelStats stats;
  if (samples == nullptr || numSamples <= 0) {
    return stats;
  }

  double sumSquares = 0.0;
  for (int i = 0; i < numSamples; ++i) {
    const float sample = samples[i];
    const float absolute = std::abs(sample);
    stats.peak = std::max(stats.peak, absolute);
    sumSquares += static_cast<double>(sample) * static_cast<double>(sample);
  }

  stats.rms = static_cast<float>(std::sqrt(sumSquares / static_cast<double>(numSamples)));
  return stats;
}

std::string formatAudioInputDiagnosticLine(const AudioInputDiagnosticLine& line) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(6);
  out << "{\"event\":\"audio_probe\""
      << ",\"timestamp\":\"" << escapeJson(line.timestampIso) << "\""
      << ",\"deviceName\":\"" << escapeJson(line.deviceName) << "\""
      << ",\"deviceType\":\"" << escapeJson(line.deviceType) << "\""
      << ",\"sampleRate\":" << jsonSafeNumber(line.sampleRate)
      << ",\"analysisSampleRate\":" << jsonSafeNumber(line.analysisSampleRate)
      << ",\"bufferSize\":" << line.bufferSize
      << ",\"callbackSamples\":" << line.callbackSamples
      << ",\"inputChannels\":" << line.inputChannels
      << ",\"preferredChannel\":" << line.preferredChannel
      << ",\"selectedChannel\":" << line.selectedChannel
      << ",\"analysisGain\":" << jsonSafeNumber(line.analysisGain)
      << ",\"displayPeak\":" << jsonSafeNumber(line.displayPeak)
      << ",\"inputMode\":\"" << escapeJson(line.inputMode) << "\""
      << ",\"routingReason\":\"" << escapeJson(line.routingReason) << "\""
      << ",\"selectedPeak\":" << jsonSafeNumber(line.selectedPeak)
      << ",\"selectedRms\":" << jsonSafeNumber(line.selectedRms)
      << ",\"analysisStatus\":\"" << escapeJson(line.analysisStatus) << "\""
      << ",\"noteActive\":" << (line.noteActive ? "true" : "false")
      << ",\"noteFrequency\":" << jsonSafeNumber(line.noteFrequency)
      << ",\"noteCents\":" << line.noteCents
      << ",\"noteConfidence\":" << jsonSafeNumber(line.noteConfidence)
      << ",\"activeSource\":\"" << escapeJson(line.activeSource) << "\""
      << ",\"abletonPacketAgeMs\":" << jsonSafeNumber(line.abletonPacketAgeMs)
      << ",\"abletonPitchValid\":" << (line.abletonPitchValid ? "true" : "false")
      << ",\"abletonOverrideActive\":" << (line.abletonOverrideActive ? "true" : "false")
      << ",\"tunerEnabled\":" << (line.tunerEnabled ? "true" : "false")
      << ",\"bufferFilled\":" << (line.bufferFilled ? "true" : "false")
      << ",\"channels\":[";

  const int channelCount = std::clamp(line.channelStatsCount, 0, audioDiagnosticMaxChannels);
  for (int channel = 0; channel < channelCount; ++channel) {
    if (channel > 0) {
      out << ',';
    }
    out << "{\"index\":" << channel
        << ",\"peak\":" << jsonSafeNumber(line.channelStats[static_cast<std::size_t>(channel)].peak)
        << ",\"rms\":" << jsonSafeNumber(line.channelStats[static_cast<std::size_t>(channel)].rms)
        << '}';
  }

  out << "]}";
  return out.str();
}

} // namespace stomper
