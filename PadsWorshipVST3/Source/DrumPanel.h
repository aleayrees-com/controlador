#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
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
    std::function<void()> onChoose;

private:
    PadsWorshipProcessor& processor;
    int slot;
    juce::String key;
    juce::TextButton choose { "SOM" };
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
    juce::TextButton exportButton { "EXPORTAR KIT" };
    juce::TextButton importButton { "IMPORTAR KIT" };
    juce::Label volumeLabel;
    juce::Slider drumVolume;
    juce::ToggleButton followNotebook { "SEGUIR VOLUME DO NOTE (ASIO)" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> notebookAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    void chooseSample(int slot);
    void exportKit();
    void importKit();
    void timerCallback() override;
};
}
