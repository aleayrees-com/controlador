#include "PluginEditor.h"

namespace pads
{
void PadFader::mouseWheelMove(const juce::MouseEvent&,
    const juce::MouseWheelDetails& wheel)
{
    if (wheel.deltaY != 0)
        setValue(juce::jlimit(0.0, 1.0, getValue() + (wheel.deltaY > 0 ? 0.05 : -0.05)));
}

PadsWorshipEditor::PadsWorshipEditor(PadsWorshipProcessor& owner)
    : AudioProcessorEditor(&owner), processor(owner)
{
    setSize(1040, 640);
    configureHeader();
    configureChannels();
    startTimerHz(10);
}

PadsWorshipEditor::~PadsWorshipEditor() { stopTimer(); }

void PadsWorshipEditor::configureHeader()
{
    title.setText("PADS WORSHIP", juce::dontSendNotification);
    title.setFont(juce::FontOptions(29.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, juce::Colours::white);
    subtitle.setText(juce::String::fromUTF8("Quatro camadas  ·  loop contínuo  ·  troca de tom ao vivo"),
        juce::dontSendNotification);
    subtitle.setColour(juce::Label::textColourId, juce::Colour(0xffaeb8d0));
    toneLabel.setText("TOM GLOBAL", juce::dontSendNotification);
    transitionLabel.setText(juce::String::fromUTF8("TRANSIÇÃO"), juce::dontSendNotification);
    for (auto* label : { &toneLabel, &transitionLabel })
        label->setColour(juce::Label::textColourId, juce::Colour(0xffaeb8d0));
    int index = 1;
    for (const auto& name : Catalog::getToneNames())
        tone.addItem(name, index++);
    toneAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, "tone", tone);
    transition.setSliderStyle(juce::Slider::LinearHorizontal);
    transition.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 24);
    transition.setRange(1, 10, 0.1);
    transitionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, "transition", transition);
    stopAll.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff672d51));
    stopAll.onClick = [this] { processor.stopAll(); };
    credit.setText("PADS CRIADOS POR ALEXANDRE AYRES", juce::dontSendNotification);
    credit.setColour(juce::Label::textColourId, juce::Colour(0xff8d99b4));
    status.setColour(juce::Label::textColourId, juce::Colour(0xff8d99b4));
    const std::array<juce::Component*, 9> components {
        &title, &subtitle, &toneLabel, &transitionLabel, &tone,
        &transition, &stopAll, &credit, &status
    };
    for (auto* component : components)
        addAndMakeVisible(component);
}

void PadsWorshipEditor::configureChannels()
{
    const auto names = processor.getCatalog().getFamilyNames();
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto suffix = juce::String(slot + 1);
        channelLabels[static_cast<size_t>(slot)].setText(
            "CAMADA 0" + suffix, juce::dontSendNotification);
        channelLabels[static_cast<size_t>(slot)].setColour(
            juce::Label::textColourId, juce::Colours::white);
        auto& family = families[static_cast<size_t>(slot)];
        for (int index = 0; index < names.size(); ++index)
            family.addItem(names[index], index + 1);
        if (names.isEmpty())
            family.addItem("Pads ausentes", 1);
        auto& fader = faders[static_cast<size_t>(slot)];
        fader.setSliderStyle(juce::Slider::LinearVertical);
        fader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 24);
        fader.setRange(0, 1, 0.01);
        fader.setSliderSnapsToMousePosition(true);
        auto& button = playButtons[static_cast<size_t>(slot)];
        button.setClickingTogglesState(true);
        button.setButtonText("TOCAR");
        button.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff38275d));
        familyAttachments[static_cast<size_t>(slot)] =
            std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                processor.parameters, "family" + suffix, family);
        faderAttachments[static_cast<size_t>(slot)] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                processor.parameters, "gain" + suffix, fader);
        playAttachments[static_cast<size_t>(slot)] =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.parameters, "play" + suffix, button);
        addAndMakeVisible(channelLabels[static_cast<size_t>(slot)]);
        addAndMakeVisible(family);
        addAndMakeVisible(fader);
        addAndMakeVisible(button);
    }
}

void PadsWorshipEditor::paint(juce::Graphics& graphics)
{
    graphics.fillAll(juce::Colour(0xff0e1017));
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto width = (getWidth() - 48) / 4;
        const auto x = 24 + slot * width;
        graphics.setColour(juce::Colour(0xff171a25));
        graphics.fillRoundedRectangle(static_cast<float>(x + 4), 128.0f,
            static_cast<float>(width - 8), static_cast<float>(getHeight() - 190), 15.0f);
        graphics.setColour(juce::Colour(0xff30364a));
        graphics.drawRoundedRectangle(static_cast<float>(x + 4), 128.0f,
            static_cast<float>(width - 8), static_cast<float>(getHeight() - 190), 15.0f, 1.0f);
    }
}

void PadsWorshipEditor::resized()
{
    title.setBounds(26, 20, 350, 42);
    subtitle.setBounds(26, 62, 560, 24);
    toneLabel.setBounds(660, 20, 125, 20);
    tone.setBounds(660, 45, 125, 38);
    transitionLabel.setBounds(800, 20, 110, 20);
    transition.setBounds(800, 45, 120, 38);
    stopAll.setBounds(928, 45, 90, 38);
    const auto width = (getWidth() - 48) / 4;
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto x = 24 + slot * width;
        channelLabels[static_cast<size_t>(slot)].setBounds(x + 24, 152, width - 48, 28);
        families[static_cast<size_t>(slot)].setBounds(x + 24, 192, width - 48, 40);
        faders[static_cast<size_t>(slot)].setBounds(x + width / 2 - 36, 248, 72, 266);
        playButtons[static_cast<size_t>(slot)].setBounds(x + 24, 530, width - 48, 42);
    }
    status.setBounds(28, getHeight() - 48, 660, 28);
    credit.setBounds(getWidth() - 360, getHeight() - 48, 330, 28);
}

void PadsWorshipEditor::timerCallback()
{
    status.setText(processor.getStatus(), juce::dontSendNotification);
    for (auto& button : playButtons)
    {
        const auto playing = button.getToggleState();
        button.setButtonText(playing ? "PARAR" : "TOCAR");
        button.setColour(juce::TextButton::buttonColourId,
            juce::Colour(playing ? 0xff672d51 : 0xff38275d));
    }
}
}
