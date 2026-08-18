#pragma once

#include <JuceHeader.h>

#include "AbletonBridgePacket.h"
#include "AppConfig.h"
#include "AudioInputDiagnostics.h"
#include "TapTempo.h"
#include "TunerCore.h"
#include "UiConfig.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace stomper {

class StomperLookAndFeel final : public juce::LookAndFeel_V4 {
public:
  juce::Font getTextButtonFont(juce::TextButton& button, int buttonHeight) override;
  void drawButtonBackground(juce::Graphics& g,
                            juce::Button& button,
                            const juce::Colour& backgroundColour,
                            bool shouldDrawButtonAsHighlighted,
                            bool shouldDrawButtonAsDown) override;
  void drawButtonText(juce::Graphics& g,
                      juce::TextButton& button,
                      bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;
  juce::Font getComboBoxFont(juce::ComboBox& box) override;
  void drawComboBox(juce::Graphics& g,
                    int width,
                    int height,
                    bool isButtonDown,
                    int buttonX,
                    int buttonY,
                    int buttonW,
                    int buttonH,
                    juce::ComboBox& box) override;
  void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override;
};

class MainComponent final
  : public juce::Component,
    private juce::Timer,
    private juce::MidiInputCallback,
    private juce::AudioIODeviceCallback {
public:
  MainComponent();
  ~MainComponent() override;

  void paint(juce::Graphics& g) override;
  void resized() override;

private:
  void connectMidi(bool quiet);
  void processControlChange(int cc, int channel, int value);
  void setTunerEnabled(bool enabled);
  bool startTunerAudio();
  void stopTunerAudio();
  void refreshTunerInputDevices();
  void loadTunerAudioInputPreference();
  void saveTunerAudioInputPreference() const;
  void resetAudioInputProbe();
  void writeAudioInputDiagnosticTick(double now);
  void pollAbletonBridge();
  void applyAbletonState(const AbletonState& state);
  void applyAbletonTunerState(const AbletonTunerState& state);
  void applyAbletonDevicesState(const AbletonDevicesState& state);
  bool usingAbletonTuner(double now) const;
  void triggerTempoPulse();
  void updateTunerFromAudio();
  void updateTunerVisualSmoothing(double now);
  void resetTunerVisualSmoothing();
  void loadPedalboardState();
  void savePedalboardState() const;
  void styleControls();

  void drawTopBar(juce::Graphics& g, juce::Rectangle<int> bounds);
  void drawFoot(juce::Graphics& g, const FootConfig& foot, juce::Rectangle<float> bounds);
  void drawActionRow(juce::Graphics& g, const FootAction& action, bool active, juce::Rectangle<float> bounds, juce::Colour activeColour);
  void drawTunerOverlay(juce::Graphics& g);
  void drawCoarseTuner(juce::Graphics& g, juce::Rectangle<float>& body, const std::optional<NoteInfo>& note, float visualCents, int absCents);
  void drawStrobeTuner(juce::Graphics& g, juce::Rectangle<float>& body, const std::optional<NoteInfo>& note, float visualCents, int absCents);
  void drawMonoTunerFocus(juce::Graphics& g, juce::Rectangle<float>& body, const TunerState& state, const juce::String& emptyText, float visualCents);
  void drawPolyTuner(juce::Graphics& g, juce::Rectangle<float>& body, const PolyTunerState& state);

  void timerCallback() override;
  void handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) override;
  void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                        int numInputChannels,
                                        float* const* outputChannelData,
                                        int numOutputChannels,
                                        int numSamples,
                                        const juce::AudioIODeviceCallbackContext& context) override;
  void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
  void audioDeviceStopped() override;

  static double clampBpm(double value);
  double beatMs() const;
  juce::String ccLabel(const FootAction& action) const;

  PedalboardState pedalboard_;
  TapTempo tapTempo_;
  StomperLookAndFeel lookAndFeel_;

  juce::TextButton connectMidiButton_{"Conectar MIDI"};
  juce::TextButton tunerButton_{"Tuner"};
  juce::TextButton fullscreenButton_{"Tela cheia"};
  juce::TextButton resetButton_{"Reset"};
  juce::ComboBox tunerTypeBox_;
  juce::ComboBox tunerInputBox_;

  std::unique_ptr<juce::MidiInput> midiInput_;
  juce::String midiStatus_{"sem entrada"};
  juce::String abletonStatus_{"Ableton off"};
  juce::String abletonContext_;
  juce::String subtitle_{"Nenhuma entrada MIDI encontrada"};
  juce::String lastMidiMessage_;

  juce::DatagramSocket abletonSocket_;
  bool abletonSocketReady_ = false;
  bool abletonPlaying_ = false;
  bool manualPulseRunning_ = false;
  double currentBpm_ = 120.0;
  double lastAbletonTempoMs_ = -10000.0;
  double lastPulseMs_ = 0.0;
  double pulseStartMs_ = -1000.0;
  double tapActionPulseStartMs_ = -1000.0;
  double lastMidiConnectAttemptMs_ = 0.0;
  juce::Rectangle<float> tapCardBounds_;

  std::atomic_bool tunerEnabled_{false};
  bool audioDeviceRunning_ = false;
  juce::String tunerType_{"poly"};
  juce::String selectedTunerInputName_;
  juce::String abletonTunerSourceName_;
  std::vector<juce::String> tunerInputDeviceNames_;
  TunerState tunerState_;
  TunerState heldTunerState_;
  PolyTunerState polyTunerState_;
  PolyTunerState heldPolyTunerState_;
  PolyTunerState heldPolyFocusState_;
  bool localTunerHasCurrentPitch_ = false;
  AbletonTunerPriorityState abletonTunerPriority_;
  TunerState abletonTunerState_;
  PolyTunerState abletonPolyTunerState_;
  float abletonTunerLevel_ = 0.0f;
  double heldTunerStateAtMs_ = -1000.0;
  double heldPolyTunerStateAtMs_ = -1000.0;
  double heldPolyFocusStateAtMs_ = -1000.0;
  double polyFallbackCandidateSinceMs_ = -1000.0;
  double polyFallbackCandidateLastSeenMs_ = -1000.0;
  int polyFallbackCandidateMidi_ = -1;
  TuningProfile polyFallbackCandidateProfile_ = TuningProfile::Auto;
  double lastTunerVisualMs_ = 0.0;
  float visualTunerCents_ = 0.0f;
  int visualTunerMidi_ = -1;
  bool displayUsesAbletonTuner_ = false;
  std::array<float, 7> visualPolyCents_{};
  std::array<float, 7> visualPolyActivity_{};
  std::array<int, 7> visualPolyMidi_{{-1, -1, -1, -1, -1, -1, -1}};
  double lastTunerAnalysisMs_ = 0.0;
  double lastTunerRepaintMs_ = 0.0;
  double audioSampleRate_ = 48000.0;
  std::atomic<float> audioInputPeak_{0.0f};
  std::atomic<int> audioInputChannelPreference_{-1};
  double lastAudioDiagnosticLogMs_ = -1000.0;
  juce::String audioDiagnosticDeviceName_;
  juce::String audioDiagnosticDeviceType_;
  int audioDiagnosticBufferSize_ = 0;
  std::atomic<int> audioProbeInputChannels_{0};
  std::atomic<int> audioProbeCallbackSamples_{0};
  std::atomic<int> audioProbeSelectedChannel_{-1};
  std::atomic<float> audioProbeAnalysisGain_{1.0f};
  std::atomic_bool audioProbeBufferFilled_{false};
  std::array<std::atomic<float>, audioDiagnosticMaxChannels> audioProbeChannelPeaks_{};
  std::array<std::atomic<float>, audioDiagnosticMaxChannels> audioProbeChannelRms_{};

  juce::AudioDeviceManager audioDeviceManager_;
  std::mutex audioMutex_;
  std::array<float, 8192> audioAnalysisBuffer_{};
  int audioWritePosition_ = 0;
  bool audioBufferFilled_ = false;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};

} // namespace stomper
