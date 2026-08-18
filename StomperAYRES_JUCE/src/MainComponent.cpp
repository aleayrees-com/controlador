#include "MainComponent.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace stomper {
namespace {

constexpr int topbarHeight = 84;
constexpr int bridgePort = 49152;
constexpr double tunerHoldMs = 1200.0;
constexpr double tunerFrameMs = 50.0;
constexpr double polyTunerFrameMs = 90.0;
constexpr double staticTunerRepaintMs = 16.0;
constexpr float tunerVisualSnapCents = 42.0f;
constexpr float polyVisualActiveFloor = 0.035f;
constexpr int topbarBaseControlsWidth = 612;
constexpr int topbarTunerControlsWidth = 1040;
constexpr int tunerInputAutoId = 1;

juce::Colour bgColour() { return juce::Colour(0xff050505); }
juce::Colour panelColour() { return juce::Colour(0xf0111114); }
juce::Colour panelStrongColour() { return juce::Colour(0xff08080a); }
juce::Colour borderColour() { return juce::Colour(0x5a3f3f46); }
juce::Colour textColour() { return juce::Colour(0xfff5f5f5); }
juce::Colour mutedColour() { return juce::Colour(0xffa3a3a3); }
juce::Colour greenColour() { return juce::Colour(0xff22c55e); }
juce::Colour amberColour() { return juce::Colour(0xfff59e0b); }
juce::Colour redColour() { return juce::Colour(0xffe11d2e); }
juce::Colour redGlowColour() { return juce::Colour(0xffff2e3a); }
juce::Colour redDeepColour() { return juce::Colour(0xff3a0a10); }

juce::FontOptions displayFont(float size, int style = juce::Font::plain) {
  return juce::FontOptions("Segoe UI Variable Display", size, style);
}

juce::FontOptions bodyFont(float size, int style = juce::Font::plain) {
  return juce::FontOptions("Segoe UI Variable Text", size, style);
}

juce::String toJuce(const std::string& value) {
  return juce::String::fromUTF8(value.c_str());
}

juce::String tunerInputName(const juce::String& actualInputName, const juce::String& selectedInputName) {
  if (actualInputName.isNotEmpty()) {
    return actualInputName;
  }
  if (selectedInputName.isNotEmpty()) {
    return selectedInputName;
  }
  return juce::String::fromUTF8("entrada de \xC3\xA1udio");
}

juce::String tunerStatusMessage(ui::TunerInputStatus status, const juce::String& inputName) {
  switch (status) {
    case ui::TunerInputStatus::OpenFailed:
      return juce::String::fromUTF8("N\xC3\xA3o foi poss\xC3\xADvel abrir ")
        + inputName
        + juce::String::fromUTF8(". Troque a entrada.");
    case ui::TunerInputStatus::OpenQuiet:
      return juce::String::fromUTF8("Entrada aberta \xE2\x80\x94 sem \xC3\xA1udio.");
    case ui::TunerInputStatus::AudioNoStablePitch:
      return juce::String::fromUTF8("\xC3\x81udio detectado \xE2\x80\x94 toque uma corda.");
    case ui::TunerInputStatus::NoteDetected:
      return {};
  }
  return {};
}

const PolyStringState* selectedActivePolyTunerLane(const PolyTunerState& polyState) {
  const PolyStringState* selectedLane = nullptr;
  for (const auto& lane : polyState.strings) {
    if (!lane.active || (selectedLane != nullptr && lane.confidence <= selectedLane->confidence)) {
      continue;
    }
    selectedLane = &lane;
  }
  return selectedLane;
}

bool hasPitchInSelectedSnapshot(const TunerState& state, const PolyTunerState& polyState) {
  const bool currentMonoPitch = state.active
    && state.note.has_value()
    && std::isfinite(state.frequency)
    && state.frequency > 0.0;
  return currentMonoPitch || selectedActivePolyTunerLane(polyState) != nullptr;
}

bool hasCurrentSelectedPitch(const TunerState& state,
                             const PolyTunerState& polyState,
                             bool snapshotIsCurrent) {
  return snapshotIsCurrent && hasPitchInSelectedSnapshot(state, polyState);
}

ui::TunerInputStatus displayedTunerInputStatus(bool displayUsesAbletonTuner,
                                                bool deviceRunning,
                                                int selectedChannel,
                                                bool bufferFilled,
                                                float rawPeak,
                                                bool localTunerHasCurrentPitch,
                                                const TunerState& state,
                                                const PolyTunerState& polyState) {
  const bool selectedFrameHasPitch = hasCurrentSelectedPitch(state,
                                                              polyState,
                                                              displayUsesAbletonTuner || localTunerHasCurrentPitch);
  const auto localStatus = ui::tunerInputStatus(deviceRunning,
                                                 selectedChannel,
                                                 bufferFilled,
                                                 rawPeak,
                                                 !displayUsesAbletonTuner && selectedFrameHasPitch);
  if (displayUsesAbletonTuner && deviceRunning && selectedFrameHasPitch) {
    return ui::TunerInputStatus::NoteDetected;
  }
  return localStatus;
}

float selectedAudioProbeValue(const std::array<std::atomic<float>, audioDiagnosticMaxChannels>& values,
                              int selectedChannel) {
  if (selectedChannel < 0 || selectedChannel >= audioDiagnosticMaxChannels) {
    return 0.0f;
  }
  return values[static_cast<std::size_t>(selectedChannel)].load();
}

juce::File pedalboardStateFile() {
  return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
    .getChildFile("StomperAYRES")
    .getChildFile("foot-display-state.txt");
}

juce::File tunerAudioInputPreferenceFile() {
  return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
    .getChildFile("StomperAYRES")
    .getChildFile("tuner-audio-input.txt");
}

juce::File audioDiagnosticFile() {
  return juce::File::getSpecialLocation(juce::File::currentExecutableFile)
    .getParentDirectory()
    .getChildFile("tuner-live-audio-diagnostic.jsonl");
}

int topbarControlsWidth(bool tunerControlsVisible) {
  return tunerControlsVisible ? topbarTunerControlsWidth : topbarBaseControlsWidth;
}

double nowMs() {
  return juce::Time::getMillisecondCounterHiRes();
}

juce::Colour actionColour(const FootAction& action) {
  return juce::Colour(ui::actionColourForCc(action.target.cc));
}

juce::String tunerNeighborName(const juce::String& noteName, int offset) {
  static const juce::StringArray names{"C", "C#/Db", "D", "D#/Eb", "E", "F", "F#/Gb", "G", "G#/Ab", "A", "A#/Bb", "B"};
  auto root = noteName;
  while (root.isNotEmpty() && root.getLastCharacter() >= '0' && root.getLastCharacter() <= '9') {
    root = root.dropLastCharacters(1);
  }

  int index = -1;
  for (int i = 0; i < names.size(); ++i) {
    if (names[i] == root || names[i].contains(root)) {
      index = i;
      break;
    }
  }
  if (index < 0) return "--";
  return names[(index + offset + names.size()) % names.size()];
}

juce::String tunerModeTitle(const juce::String& tunerType) {
  if (tunerType == "strobe") return "STROBE";
  if (tunerType == "coarse") return "COARSE";
  return "POLY";
}

juce::String profileLabel(TuningProfile profile) {
  switch (profile) {
    case TuningProfile::Bass4Standard: return "BASS 4";
    case TuningProfile::Bass5Standard: return "BASS 5";
    case TuningProfile::Auto: return "AUTO";
    case TuningProfile::GuitarStandard:
    default: return "GUITAR";
  }
}

} // namespace

juce::Font StomperLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight) {
  return juce::Font(bodyFont(static_cast<float>(juce::jlimit(14, 18, buttonHeight / 3)), juce::Font::bold));
}

void StomperLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                              juce::Button& button,
                                              const juce::Colour& backgroundColour,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown) {
  auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
  auto fill = backgroundColour;
  auto outline = borderColour().withAlpha(0.85f);

  if (button.getButtonText().containsIgnoreCase("Tuner ON")) {
    fill = redDeepColour();
    outline = redGlowColour().withAlpha(0.86f);
  }
  if (shouldDrawButtonAsDown) {
    fill = redColour().withAlpha(0.90f);
    outline = redGlowColour();
  } else if (shouldDrawButtonAsHighlighted) {
    fill = fill.brighter(0.08f);
    outline = redGlowColour().withAlpha(0.74f);
  }

  g.setColour(fill);
  g.fillRoundedRectangle(bounds, 10.0f);
  g.setColour(outline);
  g.drawRoundedRectangle(bounds, 10.0f, shouldDrawButtonAsHighlighted ? 1.4f : 1.0f);
}

void StomperLookAndFeel::drawButtonText(juce::Graphics& g,
                                        juce::TextButton& button,
                                        bool,
                                        bool) {
  g.setColour(textColour());
  g.setFont(getTextButtonFont(button, button.getHeight()));
  g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(14, 0), juce::Justification::centred, 1, 0.72f);
}

juce::Font StomperLookAndFeel::getComboBoxFont(juce::ComboBox& box) {
  return juce::Font(bodyFont(static_cast<float>(juce::jlimit(14, 18, box.getHeight() / 3)), juce::Font::bold));
}

void StomperLookAndFeel::drawComboBox(juce::Graphics& g,
                                      int width,
                                      int height,
                                      bool isButtonDown,
                                      int,
                                      int,
                                      int,
                                      int,
                                      juce::ComboBox&) {
  auto bounds = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
  g.setColour(isButtonDown ? redDeepColour() : juce::Colour(0xff202225));
  g.fillRoundedRectangle(bounds, 10.0f);
  g.setColour((isButtonDown ? redGlowColour() : borderColour()).withAlpha(0.86f));
  g.drawRoundedRectangle(bounds, 10.0f, 1.0f);

  const float cx = static_cast<float>(width) - 24.0f;
  const float cy = static_cast<float>(height) * 0.5f;
  juce::Path arrow;
  arrow.startNewSubPath(cx - 7.0f, cy - 3.0f);
  arrow.lineTo(cx, cy + 4.0f);
  arrow.lineTo(cx + 7.0f, cy - 3.0f);
  g.setColour(textColour());
  g.strokePath(arrow, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void StomperLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label) {
  label.setBounds(14, 0, box.getWidth() - 42, box.getHeight());
  label.setFont(getComboBoxFont(box));
  label.setJustificationType(juce::Justification::centredLeft);
}

MainComponent::MainComponent() {
  setOpaque(true);
  setSize(1536, 864);
  setLookAndFeel(&lookAndFeel_);
  resetAudioInputProbe();

  addAndMakeVisible(connectMidiButton_);
  addAndMakeVisible(tunerButton_);
  addAndMakeVisible(fullscreenButton_);
  addAndMakeVisible(resetButton_);
  addAndMakeVisible(tunerTypeBox_);
  addAndMakeVisible(tunerInputBox_);

  tunerTypeBox_.addItem("Poly", 1);
  tunerTypeBox_.addItem("Coarse", 2);
  tunerTypeBox_.addItem("Strobe", 3);
  tunerTypeBox_.setSelectedId(1, juce::dontSendNotification);
  tunerTypeBox_.setVisible(false);
  tunerTypeBox_.onChange = [this] {
    switch (tunerTypeBox_.getSelectedId()) {
      case 2: tunerType_ = "coarse"; break;
      case 3: tunerType_ = "strobe"; break;
      default: tunerType_ = "poly"; break;
    }
    tunerState_ = {};
    heldTunerState_ = {};
    polyTunerState_ = {};
    heldPolyTunerState_ = {};
    heldPolyFocusState_ = {};
    heldPolyFocusStateAtMs_ = -1000.0;
    polyFallbackCandidateSinceMs_ = -1000.0;
    polyFallbackCandidateLastSeenMs_ = -1000.0;
    polyFallbackCandidateMidi_ = -1;
    polyFallbackCandidateProfile_ = TuningProfile::Auto;
    resetTunerVisualSmoothing();
    repaint();
  };

  tunerInputBox_.setVisible(false);
  tunerInputBox_.setTextWhenNoChoicesAvailable("Sem entradas");
  tunerInputBox_.onChange = [this] {
    const auto previousInput = selectedTunerInputName_;
    const int selectedId = tunerInputBox_.getSelectedId();
    juce::String selectedInput;
    if (selectedId <= tunerInputAutoId) {
      selectedInput = {};
    } else {
      const auto index = selectedId - tunerInputAutoId - 1;
      if (juce::isPositiveAndBelow(index, static_cast<int>(tunerInputDeviceNames_.size()))) {
        selectedInput = tunerInputDeviceNames_[static_cast<std::size_t>(index)];
      }
    }

    selectedTunerInputName_ = selectedInput;
    if (tunerEnabled_.load()) {
      const bool hadRunningDevice = audioDeviceRunning_;
      if (startTunerAudio()) {
        saveTunerAudioInputPreference();
      } else {
        const auto openError = subtitle_;
        selectedTunerInputName_ = previousInput;

        int previousId = tunerInputAutoId;
        if (previousInput.isNotEmpty()) {
          const auto previous = std::find(tunerInputDeviceNames_.begin(), tunerInputDeviceNames_.end(), previousInput);
          if (previous != tunerInputDeviceNames_.end()) {
            previousId = tunerInputAutoId + 1 + static_cast<int>(std::distance(tunerInputDeviceNames_.begin(), previous));
          }
        }
        tunerInputBox_.setSelectedId(previousId, juce::dontSendNotification);

        bool restored = audioDeviceRunning_;
        if (!restored && hadRunningDevice) {
          restored = startTunerAudio();
        }
        subtitle_ = restored ? openError + " Entrada anterior restaurada."
                             : openError + " Nenhuma entrada de audio ficou aberta.";
      }
    }
    repaint();
  };

  connectMidiButton_.onClick = [this] { connectMidi(false); };
  tunerButton_.onClick = [this] { setTunerEnabled(!tunerEnabled_.load()); };
  resetButton_.onClick = [this] {
    pedalboard_.reset();
    savePedalboardState();
    subtitle_ = "Visual resetado";
    repaint();
  };
  fullscreenButton_.onClick = [this] {
    if (auto* peer = getPeer()) {
      peer->setFullScreen(!peer->isFullScreen());
    }
  };

  abletonSocket_.setEnablePortReuse(true);
  abletonSocketReady_ = abletonSocket_.bindToPort(bridgePort, "127.0.0.1");
  abletonStatus_ = abletonSocketReady_ ? "sem entrada" : "porta ocupada";

  styleControls();
  loadTunerAudioInputPreference();
  refreshTunerInputDevices();
  loadPedalboardState();
  connectMidi(true);
  startTimerHz(ui::targetFrameRateHz());
}

MainComponent::~MainComponent() {
  stopTimer();
  savePedalboardState();
  connectMidiButton_.setLookAndFeel(nullptr);
  tunerButton_.setLookAndFeel(nullptr);
  fullscreenButton_.setLookAndFeel(nullptr);
  resetButton_.setLookAndFeel(nullptr);
  tunerTypeBox_.setLookAndFeel(nullptr);
  tunerInputBox_.setLookAndFeel(nullptr);
  setLookAndFeel(nullptr);
  if (midiInput_) {
    midiInput_->stop();
    midiInput_.reset();
  }
  stopTunerAudio();
  abletonSocket_.shutdown();
}

void MainComponent::styleControls() {
  auto styleButton = [](juce::TextButton& button, juce::Colour fill, juce::Colour outline, juce::Colour text) {
    button.setColour(juce::TextButton::buttonColourId, fill);
    button.setColour(juce::TextButton::buttonOnColourId, fill.brighter(0.08f));
    button.setColour(juce::TextButton::textColourOffId, text);
    button.setColour(juce::TextButton::textColourOnId, text);
    button.setColour(juce::ComboBox::outlineColourId, outline);
  };

  styleButton(connectMidiButton_, juce::Colour(0xff202225), borderColour(), textColour());
  styleButton(tunerButton_, juce::Colour(0xff202225), borderColour(), textColour());
  styleButton(fullscreenButton_, juce::Colour(0xff202225), borderColour(), textColour());
  styleButton(resetButton_, juce::Colour(0xff202225), borderColour(), textColour());

  auto styleCombo = [](juce::ComboBox& box) {
    box.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff202225));
    box.setColour(juce::ComboBox::textColourId, textColour());
    box.setColour(juce::ComboBox::outlineColourId, borderColour());
    box.setColour(juce::ComboBox::arrowColourId, textColour());
  };
  styleCombo(tunerTypeBox_);
  styleCombo(tunerInputBox_);
}

void MainComponent::paint(juce::Graphics& g) {
  const auto bounds = getLocalBounds();
  g.fillAll(bgColour());

  drawTopBar(g, getLocalBounds().removeFromTop(topbarHeight));

  auto stage = getLocalBounds().withTrimmedTop(topbarHeight).reduced(22, 18);
  const int gap = 20;
  const float cellW = static_cast<float>(stage.getWidth() - (3 * gap)) / 4.0f;
  const float cellH = static_cast<float>(stage.getHeight() - gap) / 2.0f;

  const auto& order = displayOrder();
  for (std::size_t index = 0; index < order.size(); ++index) {
    const int col = static_cast<int>(index % 4);
    const int row = static_cast<int>(index / 4);
    const auto footNumber = order[index];
    const auto configIt = std::find_if(footConfigs().begin(), footConfigs().end(), [footNumber](const FootConfig& foot) {
      return foot.number == footNumber;
    });
    if (configIt == footConfigs().end()) continue;

    juce::Rectangle<float> card(stage.getX() + col * (cellW + gap),
                                stage.getY() + row * (cellH + gap),
                                cellW,
                                cellH);
    if (footNumber == 4) {
      tapCardBounds_ = card;
    }
    drawFoot(g, *configIt, card);
  }

  if (tunerEnabled_.load()) {
    drawTunerOverlay(g);
  }
}

void MainComponent::resized() {
  auto topbar = getLocalBounds().removeFromTop(topbarHeight).reduced(24, 16);
  const bool showTunerControls = ui::shouldShowTunerTypeSelector(tunerEnabled_.load());
  auto controls = topbar.removeFromRight(topbarControlsWidth(showTunerControls));
  resetButton_.setBounds(controls.removeFromRight(88));
  controls.removeFromRight(10);
  fullscreenButton_.setBounds(controls.removeFromRight(132));
  controls.removeFromRight(10);
  tunerButton_.setBounds(controls.removeFromRight(104));
  controls.removeFromRight(10);
  if (showTunerControls) {
    tunerTypeBox_.setBounds(controls.removeFromRight(132));
    controls.removeFromRight(10);
    tunerInputBox_.setBounds(controls.removeFromRight(270));
    controls.removeFromRight(10);
  } else {
    tunerTypeBox_.setBounds({});
    tunerInputBox_.setBounds({});
  }
  connectMidiButton_.setBounds(controls.removeFromRight(166));
}

void MainComponent::connectMidi(bool quiet) {
  const auto devices = juce::MidiInput::getAvailableDevices();
  std::vector<std::string> deviceNames;
  deviceNames.reserve(static_cast<std::size_t>(devices.size()));
  for (const auto& device : devices) {
    deviceNames.push_back(device.name.toStdString());
  }

  if (midiInput_) {
    midiInput_->stop();
    midiInput_.reset();
  }

  if (devices.isEmpty()) {
    midiStatus_ = "sem entrada";
    if (!quiet) subtitle_ = "Nenhuma entrada MIDI encontrada";
    repaint();
    return;
  }

  const auto selectedName = chooseStomperMidiDeviceName(deviceNames);
  if (!selectedName) {
    midiStatus_ = "sem StomperAYRES";
    if (!quiet) subtitle_ = "Entrada StomperAYRES nao encontrada";
    repaint();
    return;
  }

  auto selected = devices[0];
  for (const auto& device : devices) {
    if (device.name == toJuce(*selectedName)) {
      selected = device;
      break;
    }
  }

  midiInput_ = juce::MidiInput::openDevice(selected.identifier, this);
  if (midiInput_) {
    midiInput_->start();
    midiStatus_ = selected.name;
    subtitle_ = juce::String(quiet ? "Auto conectado: " : "Conectado: ") + selected.name;
  } else {
    midiStatus_ = "erro MIDI";
    subtitle_ = "Nao consegui abrir a entrada MIDI";
  }
  repaint();
}

void MainComponent::processControlChange(int cc, int channel, int value) {
  lastMidiMessage_ = "CC" + juce::String(cc) + " CH" + juce::String(channel) + " " + juce::String(value);
  midiStatus_ = lastMidiMessage_;

  if (cc == 66 && channel == 1) {
    setTunerEnabled(value >= activeThreshold());
  }

  if (pedalboard_.applyControlChange(cc, channel, value)) {
    savePedalboardState();
  }
  repaint();
}

void MainComponent::loadPedalboardState() {
  const auto file = pedalboardStateFile();
  if (!file.existsAsFile()) {
    return;
  }

  if (pedalboard_.restoreFromPersistedString(file.loadFileAsString().toStdString())) {
    subtitle_ = "Estado visual restaurado";
  }
}

void MainComponent::savePedalboardState() const {
  const auto file = pedalboardStateFile();
  auto parent = file.getParentDirectory();
  if (!parent.exists() && !parent.createDirectory()) {
    return;
  }

  file.replaceWithText(toJuce(pedalboard_.toPersistedString()));
}

void MainComponent::refreshTunerInputDevices() {
  const juce::String previousSelection = selectedTunerInputName_;
  tunerInputDeviceNames_.clear();
  tunerInputBox_.clear(juce::dontSendNotification);
  tunerInputBox_.addItem("Audio: Auto", tunerInputAutoId);

  for (auto* type : audioDeviceManager_.getAvailableDeviceTypes()) {
    type->scanForDevices();
    const auto names = type->getDeviceNames(true);
    for (const auto& name : names) {
      if (name.isEmpty() || std::find(tunerInputDeviceNames_.begin(), tunerInputDeviceNames_.end(), name) != tunerInputDeviceNames_.end()) {
        continue;
      }
      tunerInputDeviceNames_.push_back(name);
      tunerInputBox_.addItem(name, tunerInputAutoId + static_cast<int>(tunerInputDeviceNames_.size()));
    }
  }

  int selectedId = tunerInputAutoId;
  if (previousSelection.isNotEmpty()) {
    const auto selected = std::find(tunerInputDeviceNames_.begin(), tunerInputDeviceNames_.end(), previousSelection);
    if (selected != tunerInputDeviceNames_.end()) {
      selectedId = tunerInputAutoId + 1 + static_cast<int>(std::distance(tunerInputDeviceNames_.begin(), selected));
    }
  }

  tunerInputBox_.setSelectedId(selectedId, juce::dontSendNotification);
}

void MainComponent::loadTunerAudioInputPreference() {
  const auto file = tunerAudioInputPreferenceFile();
  if (!file.existsAsFile()) {
    return;
  }

  selectedTunerInputName_ = file.loadFileAsString().trim();
}

void MainComponent::saveTunerAudioInputPreference() const {
  const auto file = tunerAudioInputPreferenceFile();
  auto parent = file.getParentDirectory();
  if (!parent.exists() && !parent.createDirectory()) {
    return;
  }

  file.replaceWithText(selectedTunerInputName_);
}

void MainComponent::setTunerEnabled(bool enabled) {
  if (tunerEnabled_.load() == enabled) {
    return;
  }

  tunerEnabled_.store(enabled);
  tunerButton_.setButtonText(enabled ? "Tuner ON" : "Tuner");
  tunerTypeBox_.setVisible(ui::shouldShowTunerTypeSelector(enabled));
  tunerInputBox_.setVisible(ui::shouldShowTunerTypeSelector(enabled));

  resetTunerVisualSmoothing();
  if (enabled) {
    refreshTunerInputDevices();
    if (startTunerAudio()) {
      saveTunerAudioInputPreference();
    }
  } else {
    localTunerHasCurrentPitch_ = false;
    stopTunerAudio();
    tunerState_ = {};
    heldTunerState_ = {};
    polyTunerState_ = {};
    heldPolyTunerState_ = {};
    heldPolyFocusState_ = {};
    heldTunerStateAtMs_ = -1000.0;
    heldPolyTunerStateAtMs_ = -1000.0;
    heldPolyFocusStateAtMs_ = -1000.0;
    polyFallbackCandidateSinceMs_ = -1000.0;
    polyFallbackCandidateLastSeenMs_ = -1000.0;
    polyFallbackCandidateMidi_ = -1;
    polyFallbackCandidateProfile_ = TuningProfile::Auto;
  }
  resized();
  repaint();
}

bool MainComponent::startTunerAudio() {
  refreshTunerInputDevices();
  std::vector<std::string> inputNames;
  inputNames.reserve(tunerInputDeviceNames_.size());
  for (const auto& name : tunerInputDeviceNames_) {
    inputNames.push_back(name.toStdString());
  }

  const auto route = resolveTunerAudioInputRoute(inputNames, selectedTunerInputName_.toStdString());
  if (!route) {
    subtitle_ = "Entrada selecionada nao encontrada: " + selectedTunerInputName_;
    return false;
  }

  juce::String preferredTypeName;
  const auto preferredInputName = route->deviceName ? toJuce(*route->deviceName) : juce::String{};
  if (preferredInputName.isNotEmpty()) {
    for (auto* type : audioDeviceManager_.getAvailableDeviceTypes()) {
      if (type->getDeviceNames(true).contains(preferredInputName)) {
        preferredTypeName = type->getTypeName();
        break;
      }
    }
  }

  stopTunerAudio();
  audioInputPeak_.store(0.0f);
  resetAudioInputProbe();
  juce::String audioError;
  if (preferredInputName.isNotEmpty()) {
    if (preferredTypeName.isNotEmpty()) {
      audioDeviceManager_.setCurrentAudioDeviceType(preferredTypeName, false);
    }

    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.inputDeviceName = preferredInputName;
    setup.outputDeviceName = {};
    setup.sampleRate = tunerPreferredSampleRateHz();
    setup.useDefaultInputChannels = true;
    setup.useDefaultOutputChannels = true;
    audioError = audioDeviceManager_.initialise(tunerInputChannelCount(), 0, nullptr, false, {}, &setup);
  } else {
    audioError = audioDeviceManager_.initialise(tunerInputChannelCount(), 0, nullptr, true, {});
  }

  if (audioError.isEmpty() && audioDeviceManager_.getCurrentAudioDevice() == nullptr) {
    audioError = "JUCE nao retornou uma entrada de audio";
  }

  if (audioError.isNotEmpty()) {
    stopTunerAudio();
    audioDiagnosticDeviceName_ = preferredInputName.isNotEmpty()
      ? preferredInputName
      : (selectedTunerInputName_.isNotEmpty()
          ? selectedTunerInputName_
          : juce::String::fromUTF8("entrada de \xC3\xA1udio padr\xC3\xA3o"));
    subtitle_ = tunerStatusMessage(ui::TunerInputStatus::OpenFailed, audioDiagnosticDeviceName_);
    return false;
  }

  audioDeviceManager_.addAudioCallback(this);
  audioDeviceRunning_ = true;
  if (const auto* device = audioDeviceManager_.getCurrentAudioDevice()) {
    audioDiagnosticDeviceName_ = device->getName();
    audioDiagnosticDeviceType_ = device->getTypeName();
    subtitle_ = "Tuner audio: " + device->getName();
  }
  return true;
}

void MainComponent::stopTunerAudio() {
  audioDeviceManager_.removeAudioCallback(this);
  audioDeviceManager_.closeAudioDevice();
  audioDeviceRunning_ = false;
  localTunerHasCurrentPitch_ = false;
  audioBufferFilled_ = false;
  audioInputPeak_.store(0.0f);
  audioInputChannelPreference_.store(-1);
  audioWritePosition_ = 0;
  resetAudioInputProbe();
}

void MainComponent::resetAudioInputProbe() {
  audioProbeInputChannels_.store(0);
  audioProbeCallbackSamples_.store(0);
  audioProbeSelectedChannel_.store(-1);
  audioProbeAnalysisGain_.store(1.0f);
  audioProbeBufferFilled_.store(false);
  for (auto& value : audioProbeChannelPeaks_) {
    value.store(0.0f);
  }
  for (auto& value : audioProbeChannelRms_) {
    value.store(0.0f);
  }
}

void MainComponent::writeAudioInputDiagnosticTick(double now) {
  if (!tunerEnabled_.load() || now - lastAudioDiagnosticLogMs_ < 1000.0) {
    return;
  }
  lastAudioDiagnosticLogMs_ = now;

  const auto& state = displayUsesAbletonTuner_ ? abletonTunerState_ : tunerState_;
  const auto& polyState = displayUsesAbletonTuner_ ? abletonPolyTunerState_ : polyTunerState_;
  const int selectedChannel = audioProbeSelectedChannel_.load();
  const float selectedPeak = selectedAudioProbeValue(audioProbeChannelPeaks_, selectedChannel);
  const float selectedRms = selectedAudioProbeValue(audioProbeChannelRms_, selectedChannel);
  const auto analysisStatus = displayedTunerInputStatus(displayUsesAbletonTuner_,
                                                         audioDeviceRunning_,
                                                         selectedChannel,
                                                         audioProbeBufferFilled_.load(),
                                                         selectedPeak,
                                                         localTunerHasCurrentPitch_,
                                                         state,
                                                         polyState);
  const auto* activePolyLane = selectedActivePolyTunerLane(polyState);
  const bool monoNoteActive = state.active && state.note.has_value();
  const bool selectedNoteActive = monoNoteActive || activePolyLane != nullptr;
  const bool noteActive = analysisStatus == ui::TunerInputStatus::NoteDetected && selectedNoteActive;
  const double lastValidAbletonPitchMs = abletonTunerPriority_.lastValidPitchMs;

  AudioInputDiagnosticLine line;
  line.timestampIso = juce::Time::getCurrentTime().toISO8601(true).toStdString();
  line.deviceName = audioDiagnosticDeviceName_.toStdString();
  line.deviceType = audioDiagnosticDeviceType_.toStdString();
  line.sampleRate = audioSampleRate_;
  line.analysisSampleRate = tunerAnalysisSampleRateHz(audioSampleRate_);
  line.bufferSize = audioDiagnosticBufferSize_;
  line.callbackSamples = audioProbeCallbackSamples_.load();
  line.inputChannels = audioProbeInputChannels_.load();
  line.preferredChannel = audioInputChannelPreference_.load();
  line.selectedChannel = selectedChannel;
  line.analysisGain = audioProbeAnalysisGain_.load();
  line.displayPeak = audioInputPeak_.load();
  line.inputMode = selectedTunerInputName_.isEmpty() ? "auto" : "manual";
  if (!audioDeviceRunning_) {
    line.routingReason = "open-failed";
  } else if (!selectedTunerInputName_.isEmpty()) {
    line.routingReason = "manual-selected-device";
  } else if (tunerPreferredInputChannelIndexForDevice(line.deviceName) >= 0) {
    line.routingReason = "auto-fast-track-line12";
  } else {
    line.routingReason = "auto-system-default";
  }
  line.selectedPeak = selectedPeak;
  line.selectedRms = selectedRms;
  line.analysisStatus = std::string(ui::tunerInputStatusCode(analysisStatus));
  line.noteActive = noteActive;
  line.noteFrequency = noteActive && monoNoteActive ? state.frequency : noteActive && activePolyLane != nullptr ? activePolyLane->string.frequency : 0.0;
  line.noteCents = noteActive && monoNoteActive ? state.note->cents : noteActive && activePolyLane != nullptr ? activePolyLane->cents : 0;
  line.noteConfidence = noteActive && monoNoteActive ? state.confidence : noteActive && activePolyLane != nullptr ? activePolyLane->confidence : 0.0;
  line.activeSource = displayUsesAbletonTuner_ ? "ableton" : "interface";
  line.abletonPacketAgeMs = std::isfinite(lastValidAbletonPitchMs)
      && lastValidAbletonPitchMs >= 0.0
      && now >= lastValidAbletonPitchMs
    ? now - lastValidAbletonPitchMs
    : -1.0;
  line.abletonPitchValid = abletonTunerPriority_.lastPacketHasUsablePitch;
  line.abletonOverrideActive = displayUsesAbletonTuner_;
  line.tunerEnabled = tunerEnabled_.load();
  line.bufferFilled = audioProbeBufferFilled_.load();
  line.channelStatsCount = std::clamp(line.inputChannels, 0, audioDiagnosticMaxChannels);
  for (int channel = 0; channel < line.channelStatsCount; ++channel) {
    line.channelStats[static_cast<std::size_t>(channel)].peak = audioProbeChannelPeaks_[static_cast<std::size_t>(channel)].load();
    line.channelStats[static_cast<std::size_t>(channel)].rms = audioProbeChannelRms_[static_cast<std::size_t>(channel)].load();
  }

  audioDiagnosticFile().appendText(toJuce(formatAudioInputDiagnosticLine(line)) + "\n", false, false, "\n");
}

void MainComponent::pollAbletonBridge() {
  if (!abletonSocketReady_) return;

  char buffer[2048]{};
  while (abletonSocket_.waitUntilReady(true, 0) == 1) {
    const int bytes = abletonSocket_.read(buffer, static_cast<int>(sizeof(buffer) - 1), false);
    if (bytes <= 0) break;
    buffer[bytes] = '\0';
    if (const auto state = parseAbletonBridgePacket(std::string_view(buffer, static_cast<std::size_t>(bytes)))) {
      applyAbletonState(*state);
    } else if (const auto tuner = parseAbletonTunerPacket(std::string_view(buffer, static_cast<std::size_t>(bytes)))) {
      applyAbletonTunerState(*tuner);
    } else if (const auto devices = parseAbletonDevicesPacket(std::string_view(buffer, static_cast<std::size_t>(bytes)))) {
      applyAbletonDevicesState(*devices);
    }
  }
}

void MainComponent::applyAbletonState(const AbletonState& state) {
  const bool wasPlaying = abletonPlaying_;
  currentBpm_ = clampBpm(state.tempo);
  lastAbletonTempoMs_ = nowMs();
  abletonPlaying_ = state.isPlaying;
  abletonStatus_ = juce::String(state.isPlaying ? "PLAY " : "STOP ") + juce::String(static_cast<int>(std::round(currentBpm_))) + " BPM";
  abletonContext_ = "Ableton: " + toJuce(state.selectedTrackName.empty() ? std::string("sem track") : state.selectedTrackName);
  if (!state.selectedSceneName.empty()) {
    abletonContext_ += " / " + toJuce(state.selectedSceneName);
  }
  if (abletonPlaying_ && !wasPlaying) {
    triggerTempoPulse();
  }
}

void MainComponent::applyAbletonDevicesState(const AbletonDevicesState& state) {
  if (pedalboard_.applyAbletonDevicesState(state)) {
    savePedalboardState();
    repaint();
  }
}

bool MainComponent::usingAbletonTuner(double now) const {
  return hasAbletonTunerPriority(abletonTunerPriority_, now, ui::abletonTunerHoldMs());
}

void MainComponent::applyAbletonTunerState(const AbletonTunerState& state) {
  const double now = nowMs();
  applyAbletonTunerPriority(abletonTunerPriority_, state, now);
  if (!usingAbletonTuner(now)) {
    return;
  }

  const float level = static_cast<float>(juce::jlimit(0.0, 1.0, std::isfinite(state.level) ? state.level : 0.0));
  TunerState mono;
  mono.active = true;
  mono.frequency = state.frequency;
  mono.clarity = juce::jlimit(0.0, 1.0, state.confidence);
  mono.confidence = mono.clarity;
  mono.rms = level;
  mono.note = frequencyToNote(state.frequency);

  PolyTunerState poly;
  poly.active = true;
  poly.profile = TuningProfile::GuitarStandard;
  poly.strings.reserve(6);
  for (const auto& string : stringsForProfile(TuningProfile::GuitarStandard)) {
    PolyStringState lane;
    lane.string = string;
    lane.active = mono.note && string.midi == mono.note->midi;
    lane.energy = lane.active ? level : 0.0;
    lane.confidence = lane.active ? mono.confidence : 0.0;
    lane.cents = lane.active ? mono.note->cents : 0;
    lane.absCents = std::abs(lane.cents);
    lane.direction = lane.cents < -inTuneCents ? "flat" : lane.cents > inTuneCents ? "sharp" : "in";
    lane.inTune = lane.absCents <= inTuneCents;
    if (lane.active) {
      poly.activeStringCount = 1;
    }
    poly.strings.push_back(lane);
  }
  poly.fallbackMono = true;
  poly.mono = mono;
  abletonTunerState_ = mono;
  abletonPolyTunerState_ = poly;
  abletonTunerLevel_ = level;
  abletonTunerSourceName_ = toJuce(state.sourceName.empty() ? std::string("Ableton audio") : state.sourceName);
}

void MainComponent::triggerTempoPulse() {
  lastPulseMs_ = nowMs();
  pulseStartMs_ = lastPulseMs_;
  repaint();
}

void MainComponent::updateTunerFromAudio() {
  if (!tunerEnabled_.load()) {
    localTunerHasCurrentPitch_ = false;
    return;
  }

  const double now = nowMs();
  const double frameMs = tunerType_ == "poly" ? polyTunerFrameMs : tunerFrameMs;
  if (now - lastTunerAnalysisMs_ < frameMs) {
    return;
  }
  lastTunerAnalysisMs_ = now;

  if (audioProbeSelectedChannel_.load() < 0 || !audioProbeBufferFilled_.load()) {
    localTunerHasCurrentPitch_ = false;
    return;
  }

  std::array<float, 8192> snapshot{};
  {
    std::lock_guard lock(audioMutex_);
    if (!audioBufferFilled_) {
      localTunerHasCurrentPitch_ = false;
      return;
    }

    int dest = 0;
    for (int i = audioWritePosition_; i < static_cast<int>(audioAnalysisBuffer_.size()); ++i) {
      snapshot[static_cast<std::size_t>(dest++)] = audioAnalysisBuffer_[static_cast<std::size_t>(i)];
    }
    for (int i = 0; i < audioWritePosition_; ++i) {
      snapshot[static_cast<std::size_t>(dest++)] = audioAnalysisBuffer_[static_cast<std::size_t>(i)];
    }
  }

  const float rawPeak = audioInputPeak_.load();
  const bool hasHeldPolyFocus = tunerType_ == "poly"
    && ui::shouldHoldPolyFocus(heldPolyFocusState_.fallbackMono && heldPolyFocusState_.mono.active,
                               now - heldPolyFocusStateAtMs_);
  const bool hasHeldPolyMatrix = tunerType_ == "poly"
    && heldPolyTunerState_.active
    && now - heldPolyTunerStateAtMs_ <= ui::polyMatrixHoldMs();
  const bool hasHeldMono = tunerType_ != "poly"
    && heldTunerState_.active
    && now - heldTunerStateAtMs_ <= tunerHoldMs;

  if (!ui::shouldAnalyzeTunerInput(rawPeak, hasHeldPolyFocus || hasHeldPolyMatrix || hasHeldMono)) {
    localTunerHasCurrentPitch_ = false;
    tunerState_ = {};
    heldTunerState_ = {};
    polyTunerState_ = {};
    heldPolyTunerState_ = {};
    heldPolyFocusState_ = {};
    heldPolyFocusStateAtMs_ = -1000.0;
    polyFallbackCandidateSinceMs_ = -1000.0;
    polyFallbackCandidateLastSeenMs_ = -1000.0;
    polyFallbackCandidateMidi_ = -1;
    polyFallbackCandidateProfile_ = TuningProfile::Auto;
    return;
  }

  if (tunerType_ == "poly") {
    auto rawPolyState = getPolyTunerState(snapshot.data(), static_cast<int>(snapshot.size()), tunerAnalysisSampleRateHz(audioSampleRate_));
    const bool rawPolyHasActiveLane = selectedActivePolyTunerLane(rawPolyState) != nullptr;
    const bool rawPolyHasFallbackMono = rawPolyState.fallbackMono
      && rawPolyState.mono.active
      && rawPolyState.mono.note.has_value();
    localTunerHasCurrentPitch_ = rawPolyHasActiveLane || rawPolyHasFallbackMono;
    if (rawPolyState.fallbackMono) {
      const int candidateMidi = rawPolyState.mono.note ? rawPolyState.mono.note->midi : -1;
      const bool candidateChanged = candidateMidi != polyFallbackCandidateMidi_
        || rawPolyState.profile != polyFallbackCandidateProfile_;
      if (polyFallbackCandidateSinceMs_ < 0.0 || candidateChanged) {
        polyFallbackCandidateSinceMs_ = now;
        polyFallbackCandidateMidi_ = candidateMidi;
        polyFallbackCandidateProfile_ = rawPolyState.profile;
        heldPolyFocusState_ = {};
        heldPolyFocusStateAtMs_ = -1000.0;
      }
      polyFallbackCandidateLastSeenMs_ = now;
      if (!ui::shouldShowPolyFocus(true, rawPolyState.activeStringCount, now - polyFallbackCandidateSinceMs_)) {
        rawPolyState.fallbackMono = false;
        rawPolyState.mono = {};
      } else {
        heldPolyFocusState_ = rawPolyState;
        heldPolyFocusStateAtMs_ = now;
      }
    } else if (!ui::shouldKeepPolyFallbackCandidate(polyFallbackCandidateSinceMs_ >= 0.0,
                                                    now - polyFallbackCandidateLastSeenMs_)) {
      polyFallbackCandidateSinceMs_ = -1000.0;
      polyFallbackCandidateLastSeenMs_ = -1000.0;
      polyFallbackCandidateMidi_ = -1;
      polyFallbackCandidateProfile_ = TuningProfile::Auto;
    }

    if (!rawPolyState.fallbackMono
        && rawPolyState.activeStringCount < 4
        && ui::shouldHoldPolyFocus(heldPolyFocusState_.fallbackMono && heldPolyFocusState_.mono.active,
                                   now - heldPolyFocusStateAtMs_)) {
      rawPolyState = heldPolyFocusState_;
    } else if (rawPolyState.activeStringCount >= 4) {
      heldPolyFocusState_ = {};
      heldPolyFocusStateAtMs_ = -1000.0;
    }

    if (rawPolyState.active) {
      polyTunerState_ = rawPolyState;
      heldPolyTunerState_ = rawPolyState;
      heldPolyTunerStateAtMs_ = now;
    } else if (heldPolyTunerState_.active && now - heldPolyTunerStateAtMs_ <= ui::polyMatrixHoldMs()) {
      polyTunerState_ = heldPolyTunerState_;
    } else {
      polyTunerState_ = {};
    }

    if (polyTunerState_.fallbackMono && polyTunerState_.mono.active) {
      tunerState_ = polyTunerState_.mono;
      heldTunerState_ = polyTunerState_.mono;
      heldTunerStateAtMs_ = now;
    } else {
      tunerState_ = {};
    }
    return;
  }

  auto rawState = getStableMonoTunerState(snapshot.data(), static_cast<int>(snapshot.size()), tunerAnalysisSampleRateHz(audioSampleRate_));
  localTunerHasCurrentPitch_ = rawState.active && rawState.note.has_value();
  if (rawState.active && rawState.note) {
    tunerState_ = rawState;
    heldTunerState_ = rawState;
    heldTunerStateAtMs_ = now;
  } else if (heldTunerState_.active && now - heldTunerStateAtMs_ <= tunerHoldMs) {
    tunerState_ = heldTunerState_;
  } else {
    tunerState_ = {};
  }
}

void MainComponent::resetTunerVisualSmoothing() {
  lastTunerVisualMs_ = 0.0;
  visualTunerCents_ = 0.0f;
  visualTunerMidi_ = -1;
  visualPolyCents_.fill(0.0f);
  visualPolyActivity_.fill(0.0f);
  visualPolyMidi_.fill(-1);
}

void MainComponent::updateTunerVisualSmoothing(double now) {
  if (!tunerEnabled_.load()) {
    return;
  }

  const double elapsedMs = lastTunerVisualMs_ > 0.0 ? now - lastTunerVisualMs_ : staticTunerRepaintMs;
  lastTunerVisualMs_ = now;

  const auto& state = displayUsesAbletonTuner_ ? abletonTunerState_ : tunerState_;
  const auto& polyState = displayUsesAbletonTuner_ ? abletonPolyTunerState_ : polyTunerState_;
  const int targetMidi = state.note ? state.note->midi : -1;
  const float targetCents = state.note ? static_cast<float>(state.note->cents) : 0.0f;
  if (targetMidi >= 0) {
    const bool shouldSnap = targetMidi != visualTunerMidi_
      || std::abs(targetCents - visualTunerCents_) > tunerVisualSnapCents;
    visualTunerCents_ = shouldSnap ? targetCents : ui::smoothTunerVisualCents(visualTunerCents_, targetCents, elapsedMs);
  } else {
    visualTunerCents_ = ui::smoothTunerVisualCents(visualTunerCents_, 0.0f, elapsedMs);
  }
  visualTunerMidi_ = targetMidi;

  const auto& lanes = polyState.strings;
  for (std::size_t index = 0; index < visualPolyCents_.size(); ++index) {
    const bool hasLane = index < lanes.size();
    const bool active = hasLane && lanes[index].active;
    const int laneMidi = hasLane ? lanes[index].string.midi : -1;
    const float laneCents = hasLane ? static_cast<float>(lanes[index].cents) : 0.0f;

    if (laneMidi != visualPolyMidi_[index]) {
      visualPolyCents_[index] = laneCents;
      visualPolyActivity_[index] = active ? 1.0f : 0.0f;
      visualPolyMidi_[index] = laneMidi;
      continue;
    }

    if (active) {
      visualPolyCents_[index] = ui::smoothPolyVisualCents(visualPolyCents_[index], laneCents, elapsedMs);
    }
    visualPolyActivity_[index] = ui::smoothPolyVisualActivity(visualPolyActivity_[index], active, elapsedMs);
    if (!active && visualPolyActivity_[index] < polyVisualActiveFloor) {
      visualPolyActivity_[index] = 0.0f;
    }
  }
}

void MainComponent::drawTopBar(juce::Graphics& g, juce::Rectangle<int> bounds) {
  g.setColour(juce::Colour(0xf409090a));
  g.fillRect(bounds);
  g.setColour(borderColour());
  g.drawHorizontalLine(bounds.getBottom() - 1, 0.0f, static_cast<float>(getWidth()));

  auto left = bounds.reduced(26, 10);
  left.removeFromRight(topbarControlsWidth(ui::shouldShowTunerTypeSelector(tunerEnabled_.load())) + 12);
  auto bpm = left.removeFromLeft(156).toFloat();
  g.setColour(panelStrongColour());
  g.fillRoundedRectangle(bpm, 26.0f);
  g.setColour(amberColour().withAlpha(0.48f));
  g.drawRoundedRectangle(bpm, 26.0f, 1.3f);
  g.setColour(juce::Colour(0xfffde68a));
  g.setFont(bodyFont(15.0f, juce::Font::bold));
  g.drawText("BPM", bpm.removeFromLeft(54), juce::Justification::centred);
  g.setColour(textColour());
  g.setFont(displayFont(40.0f, juce::Font::bold));
  g.drawText(juce::String(static_cast<int>(std::round(currentBpm_))), bpm, juce::Justification::centredLeft);

  left.removeFromLeft(16);
  juce::Rectangle<float> ableton;
  juce::Rectangle<float> status;
  if (!tunerEnabled_.load() && left.getWidth() >= 560) {
    ableton = left.removeFromRight(176).toFloat();
    left.removeFromRight(10);
    status = left.removeFromRight(176).toFloat();
    left.removeFromRight(14);
  }
  auto brand = left;
  g.setColour(textColour());
  g.setFont(displayFont(32.0f, juce::Font::bold));
  g.drawFittedText("StomperAYRES Foot Display", brand.removeFromTop(38), juce::Justification::centredLeft, 1, 0.72f);
  g.setColour(mutedColour());
  g.setFont(bodyFont(13.5f, juce::Font::bold));
  const auto displaySubtitle = toJuce(ui::topBarSubtitleText(subtitle_.toStdString(), abletonContext_.toStdString()));
  g.drawFittedText(displaySubtitle, brand.toNearestInt(), juce::Justification::centredLeft, 1, 0.72f);

  if (!status.isEmpty()) {
    g.setColour(panelColour());
    g.fillRoundedRectangle(status, 22.0f);
    g.setColour(borderColour());
    g.drawRoundedRectangle(status, 22.0f, 1.0f);
    g.setColour(midiInput_ ? greenColour() : amberColour());
    g.fillEllipse(status.getX() + 16.0f, status.getCentreY() - 6.0f, 12.0f, 12.0f);
    g.setColour(mutedColour());
    g.setFont(bodyFont(13.5f, juce::Font::bold));
    g.drawFittedText(midiStatus_, status.reduced(36.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
  }

  if (!ableton.isEmpty()) {
    g.setColour(panelColour());
    g.fillRoundedRectangle(ableton, 22.0f);
    g.setColour(borderColour());
    g.drawRoundedRectangle(ableton, 22.0f, 1.0f);
    g.setColour(abletonPlaying_ ? greenColour() : amberColour());
    g.fillEllipse(ableton.getX() + 16.0f, ableton.getCentreY() - 6.0f, 12.0f, 12.0f);
    g.setColour(mutedColour());
    g.drawFittedText(abletonStatus_, ableton.reduced(36.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
  }
}

void MainComponent::drawFoot(juce::Graphics& g, const FootConfig& foot, juce::Rectangle<float> bounds) {
  const auto state = pedalboard_.stateForFoot(foot.number);
  const bool anyActive = state.primary || state.secondary || state.hold;
  const bool tapFoot = foot.isTap;
  const double pulseAge = nowMs() - pulseStartMs_;
  const float tapPulseLevel = tapFoot ? static_cast<float>(ui::tapPulseLevel(pulseAge)) : 0.0f;
  const bool tapPulse = tapPulseLevel > 0.001f;
  const auto primaryColour = foot.primary ? actionColour(*foot.primary) : redColour();
  const auto secondaryColour = foot.secondary ? actionColour(*foot.secondary) : redGlowColour();
  const auto holdColour = foot.hold ? actionColour(*foot.hold) : amberColour();
  auto stateColour = primaryColour;

  auto fill = panelColour();
  auto border = borderColour();
  if (state.primary && state.secondary) {
    stateColour = primaryColour.interpolatedWith(secondaryColour, 0.52f);
    fill = panelStrongColour().interpolatedWith(stateColour.darker(0.72f), 0.48f);
    border = stateColour.withAlpha(0.92f);
  } else if (state.hold) {
    stateColour = holdColour;
    fill = panelStrongColour().interpolatedWith(stateColour.darker(0.70f), 0.34f);
    border = stateColour.withAlpha(0.88f);
  } else if (state.primary || state.secondary) {
    stateColour = state.primary ? primaryColour : secondaryColour;
    fill = panelStrongColour().interpolatedWith(stateColour.darker(0.72f), 0.34f);
    border = stateColour.withAlpha(0.86f);
  }
  if (tapPulse) {
    fill = fill.interpolatedWith(primaryColour.darker(0.72f), 0.24f * tapPulseLevel);
    border = primaryColour.withAlpha(0.62f + (0.30f * tapPulseLevel));
  }

  g.setColour(fill);
  g.fillRoundedRectangle(bounds, 24.0f);
  if (tapPulse) {
    g.setColour(primaryColour.withAlpha(0.12f * tapPulseLevel));
    g.fillRoundedRectangle(bounds.reduced(5.0f), 20.0f);
  }
  g.setColour(border);
  g.drawRoundedRectangle(bounds, 24.0f, anyActive || tapPulse ? 1.8f + (1.2f * tapPulseLevel) : 1.0f);
  if (anyActive) {
    g.setColour(stateColour.withAlpha(0.16f));
    g.fillRoundedRectangle(bounds.reduced(8.0f), 20.0f);
  }

  auto content = bounds.reduced(24.0f, 22.0f);
  auto header = content.removeFromTop(112.0f);
  auto numberBox = header.removeFromRight(94.0f).withSizeKeepingCentre(76.0f, 76.0f);
  g.setColour(panelStrongColour());
  g.fillRoundedRectangle(numberBox, 18.0f);
  g.setColour(borderColour().withAlpha(0.55f));
  g.drawRoundedRectangle(numberBox, 18.0f, 1.0f);
  g.setColour(textColour());
  g.setFont(displayFont(54.0f, juce::Font::bold));
  g.drawText(juce::String(foot.number), numberBox, juce::Justification::centred);

  auto titleArea = header.withTrimmedRight(12.0f).removeFromTop(78.0f);
  g.setColour(textColour());
  g.setFont(displayFont(44.0f, juce::Font::bold));
  g.drawFittedText(toJuce(foot.name), titleArea.toNearestInt(), juce::Justification::centredLeft, 2, 0.70f);
  g.setColour(mutedColour());
  g.setFont(bodyFont(16.5f, juce::Font::bold));
  g.drawText("FOOT " + juce::String(foot.number), header.withTrimmedRight(12.0f).withHeight(24.0f), juce::Justification::centredLeft);

  const float rowHeight = 54.0f;
  const float rowGap = 11.0f;
  if (foot.isTap) {
    auto rows = content.removeFromBottom(144.0f);
    if (foot.primary) {
      drawActionRow(g, *foot.primary, ui::shouldPulseTapActionRow(tapActionPulseStartMs_, nowMs()), rows.removeFromTop(rowHeight), primaryColour);
    }
    rows.removeFromTop(rowGap);
    g.setColour(panelStrongColour().interpolatedWith(primaryColour.darker(0.72f), 0.32f + (0.18f * tapPulseLevel)));
    auto bpmBox = rows.removeFromTop(78.0f);
    g.fillRoundedRectangle(bpmBox, 18.0f);
    g.setColour(primaryColour.withAlpha(0.54f + (0.36f * tapPulseLevel)));
    g.drawRoundedRectangle(bpmBox, 18.0f, 1.0f + (1.4f * tapPulseLevel));
    g.setColour(juce::Colour(0xfffde68a));
    g.setFont(bodyFont(24.0f, juce::Font::bold));
    g.drawText("BPM", bpmBox.reduced(28.0f, 0.0f), juce::Justification::centredLeft);
    g.setColour(textColour());
    g.setFont(displayFont(62.0f, juce::Font::bold));
    g.drawText(juce::String(static_cast<int>(std::round(currentBpm_))), bpmBox.reduced(28.0f, 0.0f), juce::Justification::centredRight);
    return;
  }

  int visibleRows = 0;
  if (foot.primary) ++visibleRows;
  if (foot.secondary) ++visibleRows;
  if (foot.hold && foot.hold->visible) ++visibleRows;

  auto rows = content.removeFromBottom((visibleRows * rowHeight) + (std::max(0, visibleRows - 1) * rowGap));
  if (foot.primary) {
    drawActionRow(g, *foot.primary, state.primary, rows.removeFromTop(rowHeight), primaryColour);
    rows.removeFromTop(rowGap);
  }
  if (foot.secondary) {
    drawActionRow(g, *foot.secondary, state.secondary, rows.removeFromTop(rowHeight), secondaryColour);
    rows.removeFromTop(rowGap);
  }
  if (foot.hold && foot.hold->visible) {
    drawActionRow(g, *foot.hold, state.hold, rows.removeFromTop(rowHeight), holdColour);
  }
}

void MainComponent::drawActionRow(juce::Graphics& g, const FootAction& action, bool active, juce::Rectangle<float> bounds, juce::Colour activeColour) {
  g.setColour(active ? activeColour.withAlpha(0.24f) : panelStrongColour().withAlpha(0.76f));
  g.fillRoundedRectangle(bounds, 16.0f);
  g.setColour(active ? activeColour.withAlpha(0.78f) : borderColour().withAlpha(0.55f));
  g.drawRoundedRectangle(bounds, 16.0f, 1.0f);

  auto inner = bounds.reduced(22.0f, 0.0f);
  auto ccArea = inner.removeFromRight(ui::actionCcColumnWidth());
  auto labelArea = inner.withTrimmedRight(10.0f);

  g.setColour(active ? textColour() : juce::Colour(0xffd4d4d8));
  g.setFont(bodyFont(25.0f, juce::Font::bold));
  g.drawFittedText(toJuce(action.label), labelArea.toNearestInt(), juce::Justification::centredLeft, 1, 0.62f);

  g.setColour(textColour());
  g.setFont(bodyFont(17.0f, juce::Font::bold));
  g.drawFittedText(ccLabel(action), ccArea.toNearestInt(), juce::Justification::centredRight, 1, 0.70f);
}

void MainComponent::drawCoarseTuner(juce::Graphics& g, juce::Rectangle<float>& body, const std::optional<NoteInfo>& note, float visualCents, int absCents) {
  auto bars = body.removeFromTop(176.0f).reduced(120.0f, 18.0f);
  const int activeIndex = juce::jlimit(0, 9, static_cast<int>(std::round(((juce::jlimit(-50.0f, 50.0f, visualCents) + 50.0f) / 100.0f) * 9.0f)));
  for (int i = 0; i < 10; ++i) {
    auto bar = bars.removeFromLeft(bars.getWidth() / static_cast<float>(10 - i)).reduced(5.0f, 0.0f);
    const bool centre = i == 4 || i == 5;
    const bool active = note && (absCents <= inTuneCents ? centre : i == activeIndex);
    g.setColour(active ? (absCents <= inTuneCents ? greenColour() : textColour()) : juce::Colour(0xff333337));
    g.fillRoundedRectangle(bar, 3.0f);
  }
}

void MainComponent::drawStrobeTuner(juce::Graphics& g, juce::Rectangle<float>& body, const std::optional<NoteInfo>& note, float visualCents, int absCents) {
  auto region = body.removeFromTop(250.0f).reduced(42.0f, 8.0f);
  auto labels = region.removeFromTop(34.0f);
  g.setFont(bodyFont(17.0f, juce::Font::bold));
  g.setColour(note && visualCents < -inTuneCents ? redGlowColour() : mutedColour().withAlpha(0.45f));
  g.drawText("FLAT", labels.removeFromLeft(160.0f), juce::Justification::centredLeft);
  g.setColour(note && visualCents > inTuneCents ? redGlowColour() : mutedColour().withAlpha(0.45f));
  g.drawText("SHARP", labels.removeFromRight(160.0f), juce::Justification::centredRight);
  g.setColour(note && absCents <= inTuneCents ? greenColour() : mutedColour());
  g.drawText(note && absCents <= inTuneCents ? "LOCK" : "STROBE", labels, juce::Justification::centred);

  auto strip = region.reduced(0.0f, 12.0f);
  g.setColour(juce::Colour(0xff050607));
  g.fillRoundedRectangle(strip, 8.0f);
  g.setColour((note && absCents <= inTuneCents ? greenColour() : redColour()).withAlpha(0.34f));
  g.drawRoundedRectangle(strip, 8.0f, 1.4f);

  const float spacing = 56.0f;
  const float segmentWidth = 24.0f;
  const float clampedCents = juce::jlimit(-50.0f, 50.0f, visualCents);
  const double speed = note && absCents > inTuneCents ? juce::jlimit(90.0, 820.0, static_cast<double>(std::abs(clampedCents)) * 18.0) : 0.0;
  const float phase = speed > 0.0 ? static_cast<float>(std::fmod((nowMs() / 1000.0) * speed, static_cast<double>(spacing))) : 0.0f;
  const float offset = clampedCents > 0.0f ? phase : -phase;
  const auto strobeColour = note && absCents <= inTuneCents ? greenColour().brighter(0.25f) : juce::Colour(0xff18d8ff);

  for (float y = strip.getY() + 14.0f; y < strip.getBottom() - 12.0f; y += 30.0f) {
    const float rowOffset = std::fmod(y, 60.0f) > 20.0f ? spacing * 0.5f : 0.0f;
    for (float x = strip.getX() - spacing * 2.0f + offset + rowOffset; x < strip.getRight() + spacing; x += spacing) {
      auto block = juce::Rectangle<float>(x, y, segmentWidth, 18.0f).getIntersection(strip);
      g.setColour(strobeColour.withAlpha(note ? 0.84f : 0.18f));
      g.fillRoundedRectangle(block, 3.0f);
    }
  }

  const float centerX = strip.getCentreX();
  g.setColour((note && absCents <= inTuneCents ? greenColour() : textColour()).withAlpha(0.74f));
  g.fillRect(juce::Rectangle<float>(centerX - 2.0f, strip.getY() + 10.0f, 4.0f, strip.getHeight() - 20.0f));
}

void MainComponent::drawMonoTunerFocus(juce::Graphics& g, juce::Rectangle<float>& body, const TunerState& state, const juce::String& emptyText, float visualCents) {
  const auto note = state.note;
  const juce::String label = note ? toJuce(note->label) : "--";
  const int absCents = note ? note->absCents : 999;

  auto meter = body.removeFromTop(132.0f).reduced(72.0f, 22.0f);
  const float centerX = meter.getCentreX();
  const float needleX = centerX + juce::jlimit(-50.0f, 50.0f, visualCents) * (meter.getWidth() / 100.0f);
  g.setColour(juce::Colour(0xff303035));
  g.fillRoundedRectangle(meter.withHeight(6.0f).withCentre({centerX, meter.getCentreY()}), 3.0f);
  g.setColour(greenColour().withAlpha(0.34f));
  g.fillRoundedRectangle(centerX - 58.0f, meter.getCentreY() - 42.0f, 116.0f, 84.0f, 10.0f);
  const auto needleColour = absCents <= inTuneCents ? greenColour().brighter() : redGlowColour();
  g.setColour(needleColour.withAlpha(0.18f));
  g.fillRoundedRectangle(needleX - 18.0f, meter.getCentreY() - 48.0f, 36.0f, 96.0f, 12.0f);
  g.setColour(needleColour.withAlpha(0.42f));
  g.fillRoundedRectangle(needleX - 8.0f, meter.getCentreY() - 55.0f, 16.0f, 110.0f, 6.0f);
  g.setColour(needleColour);
  g.fillRoundedRectangle(needleX - 3.0f, meter.getCentreY() - 54.0f, 6.0f, 108.0f, 3.0f);

  auto notes = body.removeFromTop(178.0f);
  g.setColour(juce::Colour(0xff8f8f96));
  g.setFont(displayFont(44.0f));
  g.drawText(tunerNeighborName(label, -1), notes.removeFromLeft(260.0f), juce::Justification::centredLeft);
  g.drawText(tunerNeighborName(label, 1), notes.removeFromRight(260.0f), juce::Justification::centredRight);
  g.setColour(note && absCents <= inTuneCents ? greenColour().brighter(0.2f) : textColour());
  g.setFont(displayFont(124.0f, juce::Font::bold));
  g.drawText(label, notes, juce::Justification::centred);

  g.setColour(mutedColour());
  g.setFont(bodyFont(18.0f, juce::Font::bold));
  const auto freqText = note ? juce::String(state.frequency, 1) + " Hz -> alvo " + juce::String(note->targetFrequency, 1) + " Hz" : emptyText;
  g.drawText(freqText, body.removeFromTop(34.0f), juce::Justification::centred);
}

void MainComponent::drawPolyTuner(juce::Graphics& g,
                                  juce::Rectangle<float>& body,
                                  const PolyTunerState& state) {
  if (state.fallbackMono && state.mono.note) {
    drawMonoTunerFocus(g, body, state.mono, "sem sinal", visualTunerCents_);
    return;
  }

  std::vector<PolyStringState> lanes = state.strings;
  if (lanes.empty()) {
    for (const auto& string : stringsForProfile(TuningProfile::GuitarStandard)) {
      PolyStringState lane;
      lane.string = string;
      lanes.push_back(lane);
    }
  }

  const int columns = static_cast<int>(lanes.size());
  const float directionLabelWidth = juce::jmin(body.getWidth(), static_cast<float>(columns) * 128.0f + 260.0f);
  constexpr float polyContentHeight = 416.0f;
  body.removeFromTop(juce::jmin(96.0f, juce::jmax(0.0f, (body.getHeight() - polyContentHeight) * 0.42f)));

  auto caption = body.removeFromTop(42.0f).reduced(70.0f, 0.0f);
  caption = caption.withX(caption.getCentreX() - directionLabelWidth * 0.5f).withWidth(directionLabelWidth);
  g.setFont(bodyFont(16.0f, juce::Font::bold));
  g.setColour(redGlowColour().withAlpha(0.78f));
  g.drawText("SHARP", caption.removeFromTop(20.0f), juce::Justification::centredRight);
  g.setColour(mutedColour());
  g.drawText(profileLabel(state.profile), caption, juce::Justification::centred);

  auto matrix = body.removeFromTop(juce::jmin(330.0f, body.getHeight() - 44.0f)).reduced(116.0f, 6.0f);
  auto matrixLabel = matrix.removeFromBottom(58.0f);
  auto grid = matrix.reduced(8.0f, 4.0f);
  const int rows = ui::polyMatrixRows();
  const int centerRow = ui::polyMatrixCenterRow();
  const float compactWidth = juce::jmin(grid.getWidth(), static_cast<float>(columns) * 128.0f);
  grid = grid.withX(grid.getCentreX() - (compactWidth * 0.5f)).withWidth(compactWidth);
  const float cellW = columns > 0 ? grid.getWidth() / static_cast<float>(columns) : grid.getWidth();
  const float cellH = rows > 0 ? grid.getHeight() / static_cast<float>(rows) : grid.getHeight();
  const float ledSize = juce::jlimit(18.0f, 31.0f, juce::jmin(cellW * 0.34f, cellH * 0.72f));
  const float ledCorner = juce::jmin(5.0f, ledSize * 0.20f);

  auto ledBounds = [&](int column, float row) {
    const float x = grid.getX() + (static_cast<float>(column) + 0.5f) * cellW;
    const float y = grid.getY() + (row + 0.5f) * cellH;
    return juce::Rectangle<float>(x - ledSize * 0.5f, y - ledSize * 0.5f, ledSize, ledSize);
  };

  auto matrixFrame = grid.expanded(cellW * 0.12f, cellH * 0.18f);
  g.setColour(juce::Colour(0xff050506));
  g.fillRoundedRectangle(matrixFrame, 10.0f);
  g.setColour(juce::Colour(0xff1e1e22));
  g.drawRoundedRectangle(matrixFrame, 10.0f, 1.0f);

  for (int column = 0; column < columns; ++column) {
    for (int row = 0; row < rows; ++row) {
      const bool isCenter = row == centerRow;
      auto led = ledBounds(column, static_cast<float>(row));
      g.setColour(isCenter ? greenColour().withAlpha(0.14f) : juce::Colour(0xff222226));
      g.fillRoundedRectangle(led, ledCorner);
    }
  }

  for (int index = 0; index < columns; ++index) {
    const auto& lane = lanes[static_cast<std::size_t>(index)];
    const float activity = index < static_cast<int>(visualPolyActivity_.size())
      ? visualPolyActivity_[static_cast<std::size_t>(index)]
      : (lane.active ? 1.0f : 0.0f);
    const bool visuallyActive = activity > polyVisualActiveFloor;
    const float labelX = grid.getX() + (static_cast<float>(index) + 0.5f) * cellW;

    if (visuallyActive) {
      const float visualCents = index < static_cast<int>(visualPolyCents_.size())
        ? visualPolyCents_[static_cast<std::size_t>(index)]
        : static_cast<float>(lane.cents);
      const float activeRow = ui::polyMatrixRowPositionForCents(visualCents);
      auto led = ledBounds(index, activeRow);
      const auto activeColour = std::abs(visualCents) <= static_cast<float>(inTuneCents) ? greenColour().brighter(0.2f) : redGlowColour();
      const float railTop = juce::jmin(led.getCentreY(), ledBounds(index, static_cast<float>(centerRow)).getCentreY());
      const float railHeight = std::abs(led.getCentreY() - ledBounds(index, static_cast<float>(centerRow)).getCentreY());
      g.setColour(activeColour.withAlpha(0.10f * activity));
      g.fillRoundedRectangle(labelX - ledSize * 0.11f, railTop, ledSize * 0.22f, juce::jmax(2.0f, railHeight), ledCorner);
      g.setColour(activeColour.withAlpha(0.22f * activity));
      g.fillRoundedRectangle(led.expanded(7.0f), ledCorner + 4.0f);
      g.setColour(activeColour.withAlpha(0.58f + (0.42f * activity)));
      g.fillRoundedRectangle(led, ledCorner);
      g.setColour(textColour().withAlpha(0.18f));
      g.drawRoundedRectangle(led.reduced(2.0f), ledCorner, 1.0f);
    }

    auto label = matrixLabel.withX(labelX - cellW * 0.5f).withWidth(cellW);
    g.setFont(displayFont(28.0f, juce::Font::bold));
    g.setColour(visuallyActive ? textColour().withAlpha(0.52f + (0.48f * activity)) : mutedColour().withAlpha(0.36f));
    g.drawText(toJuce(lane.string.label), label, juce::Justification::centred);
  }

  auto bottomLabels = body.removeFromTop(44.0f).reduced(70.0f, 0.0f);
  bottomLabels = bottomLabels.withX(bottomLabels.getCentreX() - directionLabelWidth * 0.5f).withWidth(directionLabelWidth);
  g.setFont(bodyFont(16.0f, juce::Font::bold));
  g.setColour(redGlowColour().withAlpha(0.78f));
  g.drawText("FLAT", bottomLabels.removeFromTop(20.0f), juce::Justification::centredLeft);
  g.setColour(state.activeStringCount > 0 ? mutedColour() : amberColour());
  g.drawText(state.activeStringCount > 0 ? "STRUM" : "WAIT", bottomLabels, juce::Justification::centred);
}

void MainComponent::drawTunerOverlay(juce::Graphics& g) {
  auto overlay = getLocalBounds().withTrimmedTop(topbarHeight).toFloat();
  g.setColour(juce::Colour(0xf7050505));
  g.fillRect(overlay);

  auto panel = overlay.reduced(44.0f, 32.0f);
  g.setColour(juce::Colour(0xff08080a));
  g.fillRoundedRectangle(panel, 8.0f);
  g.setColour(redColour().withAlpha(0.34f));
  g.drawRoundedRectangle(panel, 8.0f, 1.2f);

  auto header = panel.removeFromTop(94.0f);
  g.setColour(juce::Colour(0xff050506));
  g.fillRect(header);
  g.setColour(textColour());
  g.setFont(displayFont(34.0f, juce::Font::bold));
  g.drawText(tunerModeTitle(tunerType_), header.reduced(34.0f, 0.0f), juce::Justification::centredLeft);
  g.setColour(greenColour());
  g.setFont(bodyFont(15.0f, juce::Font::bold));
  g.drawText("MUTE ABLETON: CC66 CH1 ON", header.reduced(34.0f, 0.0f), juce::Justification::centredRight);

  auto footer = panel.removeFromBottom(74.0f);
  g.setColour(juce::Colour(0xff111113));
  g.fillRect(footer);

  auto body = panel.reduced(54.0f, 28.0f);
  const auto& state = displayUsesAbletonTuner_ ? abletonTunerState_ : tunerState_;
  const auto& polyState = displayUsesAbletonTuner_ ? abletonPolyTunerState_ : polyTunerState_;
  const auto inputName = tunerInputName(audioDiagnosticDeviceName_, selectedTunerInputName_);
  const int selectedChannel = audioProbeSelectedChannel_.load();
  const float selectedPeak = selectedAudioProbeValue(audioProbeChannelPeaks_, selectedChannel);
  const auto inputStatus = displayedTunerInputStatus(displayUsesAbletonTuner_,
                                                      audioDeviceRunning_,
                                                      selectedChannel,
                                                      audioProbeBufferFilled_.load(),
                                                      selectedPeak,
                                                      localTunerHasCurrentPitch_,
                                                       state,
                                                       polyState);
  const bool hasVisualPitch = hasPitchInSelectedSnapshot(state, polyState);
  const auto note = state.note;
  const int absCents = note ? note->absCents : 999;

  if (inputStatus == ui::TunerInputStatus::OpenFailed || !hasVisualPitch) {
    const auto message = tunerStatusMessage(inputStatus, inputName);
    g.setColour(inputStatus == ui::TunerInputStatus::OpenFailed ? redGlowColour() : amberColour());
    g.setFont(displayFont(34.0f, juce::Font::bold));
    g.drawFittedText(message, body.reduced(80.0f, 120.0f).toNearestInt(), juce::Justification::centred, 3, 0.74f);
  } else if (tunerType_ == "poly") {
    drawPolyTuner(g, body, polyState);
  } else {
    if (tunerType_ == "coarse") {
      drawCoarseTuner(g, body, note, visualTunerCents_, absCents);
    } else {
      drawStrobeTuner(g, body, note, visualTunerCents_, absCents);
    }
    drawMonoTunerFocus(g, body, state, "sem sinal", visualTunerCents_);
  }

  juce::String centsText;
  if (inputStatus != ui::TunerInputStatus::NoteDetected) {
    centsText = tunerStatusMessage(inputStatus, inputName);
  } else if (tunerType_ == "poly") {
    if (polyState.fallbackMono && polyState.mono.note) {
      const auto monoNote = polyState.mono.note;
      const int shownCents = static_cast<int>(std::round(visualTunerCents_));
      centsText = std::abs(shownCents) <= inTuneCents ? "FOCUS: " + toJuce(monoNote->label) + " OK" : "FOCUS: " + toJuce(monoNote->label) + " " + juce::String(shownCents) + " cents";
    } else if (polyState.activeStringCount > 0) {
      centsText = juce::String(polyState.activeStringCount) + " strings | " + profileLabel(polyState.profile);
    } else {
      centsText = "sem sinal";
    }
  } else {
    const int shownCents = static_cast<int>(std::round(visualTunerCents_));
    centsText = !note ? "sem sinal" : std::abs(shownCents) <= inTuneCents ? "no centro" : juce::String(shownCents) + " cents";
  }

  g.setColour(textColour());
  g.setFont(bodyFont(22.0f, juce::Font::bold));
  auto footerInner = footer.reduced(30.0f, 0.0f);
  auto rightFooter = footerInner.removeFromRight(740.0f);
  const float tunerLevel = displayUsesAbletonTuner_ ? abletonTunerLevel_ : audioInputPeak_.load();
  const auto peakPercent = juce::jlimit(0, 100, static_cast<int>(std::round(tunerLevel * 100.0f)));
  const auto analysisRate = tunerAnalysisSampleRateHz(audioSampleRate_);
  const auto sampleRateText = std::abs(analysisRate - audioSampleRate_) > 1.0
    ? juce::String(audioSampleRate_ / 1000.0, 1) + "k->" + juce::String(analysisRate / 1000.0, 1) + "k"
    : juce::String(audioSampleRate_ / 1000.0, 1) + "k";
  const juce::String sourceText = displayUsesAbletonTuner_ ? "Fonte Ableton" : "Fonte Interface";
  const juce::String sourceContext = displayUsesAbletonTuner_
    ? (abletonTunerSourceName_.isNotEmpty() ? abletonTunerSourceName_ : "Ableton audio")
    : "entrada local";
  const juce::String channelText = selectedChannel >= 0 ? "CH " + juce::String(selectedChannel + 1) : "CH --";
  const juce::String levelText = ui::shouldShowAudioLevel(tunerLevel)
    ? "Nivel " + juce::String(peakPercent) + "%"
    : "Nivel baixo";
  const auto audioText = sourceText
    + " (" + sourceContext + ") | "
    + inputName + " | "
    + channelText + " | "
    + levelText + " / " + sampleRateText;
  g.drawFittedText(centsText, footerInner.toNearestInt(), juce::Justification::centredLeft, 1, 0.72f);
  g.setColour(mutedColour());
  g.drawFittedText(audioText + " | Mode " + tunerModeTitle(tunerType_) + " | mute por CC66 CH1", rightFooter.toNearestInt(), juce::Justification::centredRight, 1, 0.66f);
}

void MainComponent::timerCallback() {
  pollAbletonBridge();
  const double now = nowMs();
  const bool nextDisplayUsesAbletonTuner = usingAbletonTuner(now);
  if (displayUsesAbletonTuner_ != nextDisplayUsesAbletonTuner) {
    resetTunerVisualSmoothing();
    displayUsesAbletonTuner_ = nextDisplayUsesAbletonTuner;
  }
  updateTunerFromAudio();
  updateTunerVisualSmoothing(now);
  writeAudioInputDiagnosticTick(now);

  if (!midiInput_ && now - lastMidiConnectAttemptMs_ > 2500.0) {
    lastMidiConnectAttemptMs_ = now;
    connectMidi(true);
  }

  if (ui::shouldRunTapPulseClock(manualPulseRunning_, lastAbletonTempoMs_, now) && now - lastPulseMs_ >= beatMs()) {
    triggerTempoPulse();
  }

  const bool pulseStillVisible = ui::tapPulseLevel(now - pulseStartMs_) > 0.0;
  if (tunerEnabled_.load()) {
    if (tunerType_ == "strobe" || now - lastTunerRepaintMs_ >= staticTunerRepaintMs) {
      lastTunerRepaintMs_ = now;
      repaint();
    }
  } else if (pulseStillVisible) {
    repaint(tapCardBounds_.expanded(10.0f).toNearestInt());
  }
}

void MainComponent::handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& message) {
  if (!message.isController()) {
    return;
  }

  const int cc = message.getControllerNumber();
  const int channel = message.getChannel();
  const int value = message.getControllerValue();
  juce::Component::SafePointer<MainComponent> safe(this);
  juce::MessageManager::callAsync([safe, cc, channel, value] {
    if (safe != nullptr) {
      safe->processControlChange(cc, channel, value);
    }
  });
}

void MainComponent::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                     int numInputChannels,
                                                     float* const* outputChannelData,
                                                     int numOutputChannels,
                                                     int numSamples,
                                                     const juce::AudioIODeviceCallbackContext&) {
  for (int channel = 0; channel < numOutputChannels; ++channel) {
    if (outputChannelData[channel] != nullptr) {
      std::fill(outputChannelData[channel], outputChannelData[channel] + numSamples, 0.0f);
    }
  }

  if (!tunerEnabled_.load() || numInputChannels <= 0 || inputChannelData == nullptr) {
    return;
  }

  const int inputChannel = selectTunerInputChannelIndex(inputChannelData, numInputChannels, numSamples, audioInputChannelPreference_.load());
  const int channelsToMeasure = std::clamp(numInputChannels, 0, audioDiagnosticMaxChannels);
  audioProbeInputChannels_.store(numInputChannels);
  audioProbeCallbackSamples_.store(numSamples);
  audioProbeSelectedChannel_.store(inputChannel);
  audioProbeBufferFilled_.store(audioBufferFilled_);
  for (int channel = 0; channel < audioDiagnosticMaxChannels; ++channel) {
    if (channel < channelsToMeasure) {
      const auto stats = measureAudioChannel(inputChannelData[channel], numSamples);
      audioProbeChannelPeaks_[static_cast<std::size_t>(channel)].store(stats.peak);
      audioProbeChannelRms_[static_cast<std::size_t>(channel)].store(stats.rms);
    } else {
      audioProbeChannelPeaks_[static_cast<std::size_t>(channel)].store(0.0f);
      audioProbeChannelRms_[static_cast<std::size_t>(channel)].store(0.0f);
    }
  }

  if (inputChannel < 0 || inputChannelData[inputChannel] == nullptr) {
    audioProbeAnalysisGain_.store(1.0f);
    audioInputPeak_.store(0.0f);
    return;
  }

  const auto selectedStats = measureAudioChannel(inputChannelData[inputChannel], numSamples);
  audioProbeAnalysisGain_.store(tunerAnalysisGainForPeak(selectedStats.peak));

  std::unique_lock lock(audioMutex_, std::try_to_lock);
  if (!lock.owns_lock()) {
    return;
  }

  const float* input = inputChannelData[inputChannel];
  const float framePeak = selectedStats.peak;

  const float analysisGain = audioProbeAnalysisGain_.load();
  for (int i = 0; i < numSamples; ++i) {
    const float sample = juce::jlimit(-1.0f, 1.0f, input[i] * analysisGain);
    audioAnalysisBuffer_[static_cast<std::size_t>(audioWritePosition_)] = sample;
    audioWritePosition_ = (audioWritePosition_ + 1) % static_cast<int>(audioAnalysisBuffer_.size());
    if (audioWritePosition_ == 0) {
      audioBufferFilled_ = true;
    }
  }

  const float previousPeak = audioInputPeak_.load();
  audioInputPeak_.store(std::max(framePeak, previousPeak * 0.86f));
  audioProbeBufferFilled_.store(audioBufferFilled_);
}

void MainComponent::audioDeviceAboutToStart(juce::AudioIODevice* device) {
  if (device != nullptr) {
    audioSampleRate_ = device->getCurrentSampleRate();
    audioDiagnosticDeviceName_ = device->getName();
    audioDiagnosticDeviceType_ = device->getTypeName();
    audioDiagnosticBufferSize_ = device->getCurrentBufferSizeSamples();
    audioInputChannelPreference_.store(tunerPreferredInputChannelIndexForDevice(device->getName().toStdString()));
  } else {
    audioInputChannelPreference_.store(-1);
  }
  audioInputPeak_.store(0.0f);
  resetAudioInputProbe();
}

void MainComponent::audioDeviceStopped() {
  audioInputPeak_.store(0.0f);
  audioInputChannelPreference_.store(-1);
  audioProbeSelectedChannel_.store(-1);
}

double MainComponent::clampBpm(double value) {
  return std::max(30.0, std::min(300.0, value));
}

double MainComponent::beatMs() const {
  return 60000.0 / clampBpm(currentBpm_);
}

juce::String MainComponent::ccLabel(const FootAction& action) const {
  if (action.target.cc <= 0) {
    return "interno";
  }
  return "CC" + juce::String(action.target.cc) + " CH" + juce::String(action.target.channel);
}

} // namespace stomper
