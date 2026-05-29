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

std::optional<AbletonState> parseAbletonBridgePacket(std::string_view message);

} // namespace stomper
