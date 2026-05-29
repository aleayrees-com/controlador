#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace stomper {

struct MidiTarget {
  int cc = 0;
  int channel = 1;
};

struct FootAction {
  std::string label;
  MidiTarget target;
  bool visible = true;
};

struct FootConfig {
  int number = 0;
  std::string name;
  std::optional<FootAction> primary;
  std::optional<FootAction> secondary;
  std::optional<FootAction> hold;
  bool isTap = false;
};

enum class ActionSlot {
  primary,
  secondary,
  hold,
};

struct MatchedAction {
  int footNumber = 0;
  ActionSlot slot = ActionSlot::primary;
  FootAction action;
};

struct FootState {
  bool primary = false;
  bool secondary = false;
  bool hold = false;
  int lastValue = 0;
};

class PedalboardState {
public:
  void reset();
  bool applyControlChange(int cc, int channel, int value);
  const FootState& stateForFoot(int footNumber) const;

private:
  std::vector<FootState> states_{9};
};

int activeThreshold();
int tunerInputChannelCount();
int tunerPreferredInputChannelIndex();
double tunerPreferredSampleRateHz();
double tunerAnalysisSampleRateHz(double reportedSampleRateHz);
const std::vector<int>& displayOrder();
const std::vector<FootConfig>& footConfigs();
std::optional<MatchedAction> findAction(int cc, int channel);
bool isStomperMidiDeviceName(std::string_view name);
std::optional<std::string> chooseStomperMidiDeviceName(const std::vector<std::string>& deviceNames);
std::optional<std::string> chooseTunerAudioInputName(const std::vector<std::string>& deviceNames);

} // namespace stomper
