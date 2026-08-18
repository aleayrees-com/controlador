#pragma once

#include <optional>
#include <string>

namespace stomper {

struct AbletonState {
  double tempo = 120.0;
  bool isPlaying = false;
  std::string selectedTrackName;
  std::string selectedSceneName;
};

struct AbletonTunerState {
  bool active = false;
  double frequency = 0.0;
  double level = 0.0;
  double confidence = 0.0;
  std::string sourceName;
};

struct AbletonTunerPriorityState {
  bool lastPacketHasUsablePitch = false;
  double lastValidPitchMs = -10000.0;
};

struct AbletonDevicesState {
  std::string selectedTrackName;
  bool fx = false;
  bool ampClean = false;
  bool ampLead = false;
  bool delayB = false;
  bool reverb1 = false;
  bool reverb2 = false;
};

std::optional<AbletonState> parseAbletonBridgePacket(std::string_view message);
std::optional<AbletonTunerState> parseAbletonTunerPacket(std::string_view message);
std::optional<AbletonDevicesState> parseAbletonDevicesPacket(std::string_view message);
bool isUsableAbletonTunerPacket(const AbletonTunerState& state);
void applyAbletonTunerPriority(AbletonTunerPriorityState& priority,
                               const AbletonTunerState& state,
                               double nowMs);
bool hasAbletonTunerPriority(const AbletonTunerPriorityState& priority,
                             double nowMs,
                             double holdMs);

} // namespace stomper
