#include "AppConfig.h"

#include "AbletonBridgePacket.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <string_view>

namespace stomper {
namespace {

FootAction action(std::string label, int cc, int channel = 1, bool visible = true) {
  return FootAction{std::move(label), MidiTarget{cc, channel}, visible};
}

const FootState emptyState;

std::string compactLower(std::string_view value) {
  std::string result;
  result.reserve(value.size());
  for (unsigned char character : value) {
    if (std::isalnum(character)) {
      result.push_back(static_cast<char>(std::tolower(character)));
    }
  }
  return result;
}

bool compactContains(std::string_view name, std::string_view token) {
  return compactLower(name).find(compactLower(token)) != std::string::npos;
}

bool targetMatchesCc(const MidiTarget& target, int cc, int channel) {
  return target.cc == cc && target.channel == channel;
}

int fastTrackAudioScore(std::string_view name) {
  const auto compact = compactLower(name);
  if (compact.find("midi") != std::string::npos || compact.find("fasttrackpro") == std::string::npos) {
    return -1;
  }

  int score = 10;
  if (compact.find("line") != std::string::npos) score += 50;
  if (compact.find("input") != std::string::npos || compact.find("in") != std::string::npos) score += 10;
  if (compact.find("spdif") != std::string::npos || compact.find("digital") != std::string::npos) score -= 30;
  return score;
}

std::optional<std::string> bestFastTrackAudioInputName(const std::vector<std::string>& deviceNames) {
  std::optional<std::string> bestName;
  int bestScore = -1;
  for (const auto& name : deviceNames) {
    const int score = fastTrackAudioScore(name);
    if (score > bestScore) {
      bestScore = score;
      bestName = name;
    }
  }
  return bestName;
}

bool isFastTrackLine12AudioInput(std::string_view name) {
  return fastTrackAudioScore(name) >= 60 && compactContains(name, "line 1/2");
}

} // namespace

int activeThreshold() {
  return 64;
}

int tunerInputChannelCount() {
  return 2;
}

int tunerPreferredInputChannelIndex() {
  return 1;
}

double tunerPreferredSampleRateHz() {
  return 48000.0;
}

double tunerAnalysisSampleRateHz(double reportedSampleRateHz) {
  if (std::isfinite(reportedSampleRateHz) && reportedSampleRateHz > 0.0) {
    return reportedSampleRateHz;
  }

  return tunerPreferredSampleRateHz();
}

const std::vector<int>& displayOrder() {
  static const std::vector<int> order{5, 6, 7, 8, 1, 2, 3, 4};
  return order;
}

const std::vector<FootConfig>& footConfigs() {
  static const std::vector<FootConfig> configs{
    {1, "OD1 / Amp 1", action("OD1", 56), action("Amp 1", 46), action("Amp Hold", 60, 1, false), false},
    {2, "Amp 2", action("Amp 2", 47), action("OD1 / Boost", 57), action("Solo Hold", 61, 1, false), false},
    {3, "Trem / Chorus", action("Tremolo", 48), action("Chorus / FX", 55), action("FX Hold", 62), false},
    {4, "Tap Tempo", action("Tap", 49, 2), std::nullopt, std::nullopt, true},
    {5, "Delay B", action("Delay B", 50), std::nullopt, action("Feedback Hold", 63), false},
    {6, "Reverb", action("Reverb", 51), action("Freeze / Shimmer", 54), action("Freeze Hold", 64), false},
    {7, "POG", action("Octave / POG", 52), action("POG Alt", 59), action("POG Hold", 65), false},
    {8, "Global", action("Tuner / Mute", 66), action("Preset Mode", 53), action("Panic / Clean", 0, 1, true), false},
  };
  return configs;
}

std::optional<MatchedAction> findAction(int cc, int channel, int value) {
  for (const auto& foot : footConfigs()) {
    if (foot.primary && targetMatchesCc(foot.primary->target, cc, channel) && value >= activeThreshold()) {
      return MatchedAction{foot.number, ActionSlot::primary, *foot.primary};
    }
    if (foot.secondary && targetMatchesCc(foot.secondary->target, cc, channel) && value >= activeThreshold()) {
      return MatchedAction{foot.number, ActionSlot::secondary, *foot.secondary};
    }
    if (foot.hold && targetMatchesCc(foot.hold->target, cc, channel) && value >= activeThreshold()) {
      return MatchedAction{foot.number, ActionSlot::hold, *foot.hold};
    }
  }
  return std::nullopt;
}

bool isStomperMidiDeviceName(std::string_view name) {
  const auto compact = compactLower(name);
  if (compact.find("fasttrack") != std::string::npos || compact.find("maudio") != std::string::npos) {
    return false;
  }
  return compact.find("stomperayres") != std::string::npos || compact.find("arduino") != std::string::npos || compact.find("usbmidi") != std::string::npos;
}

std::optional<std::string> chooseStomperMidiDeviceName(const std::vector<std::string>& deviceNames) {
  for (const auto& name : deviceNames) {
    if (isStomperMidiDeviceName(name)) {
      return name;
    }
  }
  return std::nullopt;
}

std::optional<TunerAudioInputRoute> resolveTunerAudioInputRoute(const std::vector<std::string>& availableDeviceNames,
                                                                 std::string_view requestedDeviceName) {
  if (!requestedDeviceName.empty()) {
    for (const auto& name : availableDeviceNames) {
      if (name == requestedDeviceName) {
        return TunerAudioInputRoute{name, tunerPreferredInputChannelIndexForDevice(name)};
      }
    }

    return std::nullopt;
  }

  const auto automaticDeviceName = bestFastTrackAudioInputName(availableDeviceNames);
  if (!automaticDeviceName) {
    return TunerAudioInputRoute{std::nullopt, -1};
  }

  return TunerAudioInputRoute{*automaticDeviceName, tunerPreferredInputChannelIndexForDevice(*automaticDeviceName)};
}

int tunerPreferredInputChannelIndexForDevice(std::string_view deviceName) {
  return isFastTrackLine12AudioInput(deviceName) ? 1 : -1;
}

std::optional<std::string> chooseTunerAudioInputName(const std::vector<std::string>& deviceNames) {
  const auto route = resolveTunerAudioInputRoute(deviceNames, "");
  return route ? route->deviceName : std::nullopt;
}

std::optional<std::string> chooseTunerAudioInputName(const std::vector<std::string>& deviceNames, std::string_view manualDeviceName) {
  const auto route = resolveTunerAudioInputRoute(deviceNames, manualDeviceName);
  return route ? route->deviceName : std::nullopt;
}

bool shouldFallbackToDefaultTunerAudioInput(std::string_view preferredInputName) {
  (void) preferredInputName;
  return false;
}

void PedalboardState::reset() {
  std::fill(states_.begin(), states_.end(), FootState{});
}

bool PedalboardState::applyControlChange(int cc, int channel, int value) {
  if (cc == 49 && channel == 2) {
    return false;
  }

  bool matched = false;

  for (const auto& foot : footConfigs()) {
    if (foot.number < 1 || foot.number >= static_cast<int>(states_.size())) {
      continue;
    }

    auto applyAction = [&](const std::optional<FootAction>& action, ActionSlot slot) {
      if (!action || !targetMatchesCc(action->target, cc, channel)) {
        return;
      }

      auto& state = states_[static_cast<std::size_t>(foot.number)];
      const bool active = value >= activeThreshold();
      state.lastValue = value;
      matched = true;

      switch (slot) {
        case ActionSlot::primary:
          state.primary = active;
          break;
        case ActionSlot::secondary:
          state.secondary = active;
          break;
        case ActionSlot::hold:
          state.hold = active;
          break;
      }
    };

    applyAction(foot.primary, ActionSlot::primary);
    applyAction(foot.secondary, ActionSlot::secondary);
    applyAction(foot.hold, ActionSlot::hold);
  }

  if (!matched) {
    return false;
  }

  auto& amp1 = states_[1];
  auto& amp2 = states_[2];

  if (cc == 46 && channel == 1 && value >= activeThreshold()) {
    amp1.primary = false;
    amp1.secondary = true;
    amp2.primary = false;
    amp2.secondary = false;
  } else if (cc == 47 && channel == 1 && value >= activeThreshold()) {
    amp1.primary = false;
    amp2.primary = true;
    amp1.secondary = false;
    amp2.secondary = false;
  } else if (cc == 56 && channel == 1 && value >= activeThreshold()) {
    amp1.primary = true;
    amp1.secondary = true;
    amp2.primary = false;
    amp2.secondary = false;
  } else if (cc == 57 && channel == 1 && value >= activeThreshold()) {
    amp1.primary = false;
    amp1.secondary = false;
    amp2.primary = true;
  }

  return true;
}

bool PedalboardState::applyAbletonDevicesState(const AbletonDevicesState& devices) {
  if (states_.size() < 9) {
    return false;
  }

  auto& foot1 = states_[1];
  auto& foot2 = states_[2];
  auto& foot3 = states_[3];
  auto& foot5 = states_[5];
  auto& foot6 = states_[6];

  foot1.secondary = devices.ampClean;
  if (!devices.ampClean) {
    foot1.primary = false;
  }

  foot2.primary = devices.ampLead;
  if (!devices.ampLead) {
    foot2.secondary = false;
  }

  foot3.secondary = devices.fx;
  foot5.primary = devices.delayB;
  foot6.primary = devices.reverb1;
  foot6.secondary = devices.reverb2;
  return true;
}

const FootState& PedalboardState::stateForFoot(int footNumber) const {
  if (footNumber < 1 || footNumber >= static_cast<int>(states_.size())) {
    return emptyState;
  }
  return states_[static_cast<std::size_t>(footNumber)];
}

std::string PedalboardState::toPersistedString() const {
  std::ostringstream output;
  for (std::size_t foot = 1; foot < states_.size(); ++foot) {
    const auto& state = states_[foot];
    output << foot << ':'
           << (state.primary ? '1' : '0')
           << (state.secondary ? '1' : '0')
           << (state.hold ? '1' : '0')
           << ';';
  }
  return output.str();
}

bool PedalboardState::restoreFromPersistedString(std::string_view data) {
  std::vector<FootState> restored(9);
  bool restoredAny = false;
  std::size_t start = 0;

  while (start < data.size()) {
    const auto end = data.find(';', start);
    const auto token = data.substr(start, end == std::string_view::npos ? data.size() - start : end - start);
    start = end == std::string_view::npos ? data.size() : end + 1;

    if (token.empty()) {
      continue;
    }

    const auto separator = token.find(':');
    if (separator == std::string_view::npos || separator == 0 || separator + 4 > token.size()) {
      return false;
    }

    int foot = 0;
    for (char character : token.substr(0, separator)) {
      if (character < '0' || character > '9') {
        return false;
      }
      foot = (foot * 10) + (character - '0');
    }

    if (foot < 1 || foot >= static_cast<int>(restored.size())) {
      return false;
    }

    const auto flags = token.substr(separator + 1);
    if (flags.size() < 3) {
      return false;
    }

    restored[static_cast<std::size_t>(foot)].primary = flags[0] == '1';
    restored[static_cast<std::size_t>(foot)].secondary = flags[1] == '1';
    restored[static_cast<std::size_t>(foot)].hold = flags[2] == '1';
    restoredAny = true;
  }

  if (!restoredAny) {
    return false;
  }

  states_ = std::move(restored);

  auto& amp1 = states_[1];
  auto& amp2 = states_[2];
  if (amp2.primary || amp2.secondary) {
    amp2.primary = true;
    amp1.primary = false;
    amp1.secondary = false;
  } else if (amp1.primary || amp1.secondary) {
    amp1.primary = true;
    amp2.primary = false;
    amp2.secondary = false;
  }

  return true;
}

} // namespace stomper
