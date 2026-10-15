#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "DrumAssignmentState.h"
#include <array>

namespace pads
{
class DrumBlock final : public juce::Component
{
public:
    DrumBlock(PadsWorshipProcessor& processor, int slot, juce::String key);
    void paint(juce::Graphics& graphics) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void refresh();
    /** Changes click behavior between playback and loop assignment; e.g. setAssignmentMode(true). */
    void setAssignmentMode(bool enabled);
    std::function<void()> onChoose;
    std::function<void()> onRemove;
    std::function<void(int)> onLoopChanged;

private:
    PadsWorshipProcessor& processor;
    int slot;
    juce::String key;
    juce::TextButton choose { "SOM" };
    bool assignmentMode = false;
    void paintBackground(juce::Graphics& graphics, bool lit, bool loop) const;
    void paintIdentity(juce::Graphics& graphics, bool loop) const;
    void paintLoopMarker(juce::Graphics& graphics, bool loop) const;
};

class DrumPanel final : public juce::Component, private juce::Timer
{
public:
    explicit DrumPanel(PadsWorshipProcessor& processor);
    void resized() override;
    void paint(juce::Graphics& graphics) override;

private:
    PadsWorshipProcessor& processor;
    std::array<std::unique_ptr<DrumBlock>, DrumSampleBank::slotCount> blocks;
    juce::TextButton armButton { "ATIVAR DRUMS" };
    juce::TextButton loopButton { "ATRIBUIR LOOP+BPM" };
    juce::TextButton exportButton { "EXPORTAR KIT" };
    juce::TextButton importButton { "IMPORTAR KIT" };
    juce::Label volumeLabel;
    juce::Slider drumVolume;
    juce::Label bpmLabel;
    juce::TextEditor bpmEditor;
    juce::ToggleButton followNotebook { "SEGUIR VOLUME DO NOTE (ASIO)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> notebookAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    bool assignmentMode = false;
    DrumAssignmentState assignmentState;
    int selectedBpmSlot = -1;
    void setLoopAssignmentMode(bool enabled);
    void refreshArmButton();
    void selectLoopBlock(int slot);
    void applyOriginalBpm();
    void chooseSample(int slot);
    void confirmRemoveSample(int slot);
    void exportKit();
    void importKit();
    void timerCallback() override;
};
}
