#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "DrumPanel.h"
#include "PhoneSetupPanel.h"
#include <array>

namespace pads
{
class PadFader final : public juce::Slider
{
public:
    void mouseWheelMove(const juce::MouseEvent& event,
        const juce::MouseWheelDetails& wheel) override;
};

class PadsWorshipEditor final : public juce::AudioProcessorEditor,
    private juce::Timer, private juce::ListBoxModel
{
public:
    explicit PadsWorshipEditor(PadsWorshipProcessor& processor);
    ~PadsWorshipEditor() override;
    void paint(juce::Graphics& graphics) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    PadsWorshipProcessor& processor;
    PhoneSetupClient phoneClient;
    PhonePopupLayer phonePopup;
    PhoneSetupPanel phonePanel;
    bool phoneExpanded = false;
    juce::TextButton phoneToggle { "CELULAR / QR" };
    juce::Label title;
    juce::Label subtitle;
    juce::Label toneLabel;
    juce::Label noteLabel;
    juce::Label transitionLabel;
    juce::Label status;
    juce::Label credit;
    juce::TextButton toneButton;
    juce::ListBox toneList;
    juce::TextEditor noteInput;
    juce::Slider transition;
    juce::TextButton stopAll { "PARAR TUDO" };
    DrumPanel drumPanel;
    std::array<juce::Label, 4> channelLabels;
    std::array<juce::ComboBox, 4> families;
    std::array<PadFader, 4> faders;
    std::array<juce::TextButton, 4> playButtons;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> transitionAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 4> familyAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> faderAttachments;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 4> playAttachments;
    void timerCallback() override;
    void configureHeader();
    void configureToneList();
    void configureNoteEntry();
    void applyTypedNote();
    void setToneIndex(int index);
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& graphics,
        int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    void returnKeyPressed(int row) override;
    void configureChannels();
    void setPhoneExpanded(bool expanded);
};
}
