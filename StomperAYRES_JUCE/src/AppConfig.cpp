#include "AppConfig.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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
    {1, "Drive / Amp", action("Overdrive 1", 46), action("Amp Channel", 56), action("Amp Hold", 60, 1, false), false},
    {2, "Amp Mode", action("Rhythm amp", 47), action("Lead amp", 57), action("Solo Hold", 61, 1, false), false},
    {3, "Trem / Chorus", action("Tremolo", 48), action("Chorus / FX", 55), action("FX Hold", 62), false},
    {4, "Tap Tempo", action("Tap", 49, 2), std::nullopt, std::nullopt, true},
    {5, "Delay", action("Delay", 50), action("Delay 2 / Throw", 58), action("Feedback Hold", 63), false},
    {6, "Reverb", action("Reverb", 51), action("Freeze / Shimmer", 54), action("Freeze Hold", 64), false},
    {7, "POG", action("Octave / POG", 52), action("POG Alt", 59), action("POG Hold", 65), false},
    {8, "Global", action("Tuner / Mute", 66), action("Preset Mode", 53), action("Panic / Clean", 0, 1, true), false},
  };
  return configs;
}

std::optional<MatchedAction> findAction(int cc, int channel) {
  for (const auto& foot : footConfigs()) {
    if (foot.primary && foot.primary->target.cc == cc && foot.primary->target.channel == channel) {
      return MatchedAction{foot.number, ActionSlot::primary, *foot.primary};
    }
    if (foot.secondary && foot.secondary->target.cc == cc && foot.secondary->target.channel == channel) {
      return MatchedAction{foot.number, ActionSlot::secondary, *foot.secondary};
    }
    if (foot.hold && foot.hold->target.cc == cc && foot.hold->target.channel == channel) {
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

std::optional<std::string> chooseTunerAudioInputName(const std::vector<std::string>& deviceNames) {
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

void PedalboardState::reset() {
  std::fill(states_.begin(), states_.end(), FootState{});
}

bool PedalboardState::applyControlChange(int cc, int channel, int value) {
  const auto match = findAction(cc, channel);
  if (!match || match->footNumber < 1 || match->footNumber >= static_cast<int>(states_.size())) {
    return false;
  }

  auto& state = states_[static_cast<std::size_t>(match->footNumber)];
  const bool active = value >= activeThreshold();
  state.lastValue = value;

  switch (match->slot) {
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

  return true;
}

const FootState& PedalboardState::stateForFoot(int footNumber) const {
  if (footNumber < 1 || footNumber >= static_cast<int>(states_.size())) {
    return emptyState;
  }
  return states_[static_cast<std::size_t>(footNumber)];
}

} // namespace stomper
