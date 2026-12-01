#include "PluginEditor.h"
#include "NoteInput.h"
#include "DrumKeys.h"

namespace pads
{
void PadFader::mouseWheelMove(const juce::MouseEvent&,
    const juce::MouseWheelDetails& wheel)
{
    if (wheel.deltaY != 0)
        setValue(juce::jlimit(0.0, 1.0, getValue() + (wheel.deltaY > 0 ? 0.05 : -0.05)));
}

PadsWorshipEditor::PadsWorshipEditor(PadsWorshipProcessor& owner)
    : AudioProcessorEditor(&owner), processor(owner), phonePanel(phoneClient), drumPanel(owner)
{
    setSize(1040, 700);
    setWantsKeyboardFocus(true);
    configureHeader();
    configureChannels();
    phoneClient.start();
    phoneClient.launchCompanion();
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
    noteLabel.setText("NOTA", juce::dontSendNotification);
    transitionLabel.setText(juce::String::fromUTF8("TRANSIÇÃO"), juce::dontSendNotification);
    for (auto* label : { &toneLabel, &noteLabel, &transitionLabel })
        label->setColour(juce::Label::textColourId, juce::Colour(0xffaeb8d0));
    configureToneList();
    configureNoteEntry();
    transition.setSliderStyle(juce::Slider::LinearHorizontal);
    transition.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 24);
    transition.setRange(1, 10, 0.1);
    transitionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, "transition", transition);
    stopAll.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff672d51));
    stopAll.onClick = [this] { processor.stopAll(); };
    phoneToggle.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff235f70));
    phoneToggle.onClick = [this] { setPhoneExpanded(!phoneExpanded); };
    credit.setText("PADS CRIADOS POR ALEXANDRE AYRES", juce::dontSendNotification);
    credit.setColour(juce::Label::textColourId, juce::Colour(0xff8d99b4));
    status.setColour(juce::Label::textColourId, juce::Colour(0xff8d99b4));
    const std::array<juce::Component*, 12> components {
        &title, &subtitle, &toneLabel, &noteLabel, &transitionLabel,
        &toneButton, &noteInput, &transition, &stopAll, &credit, &status, &phoneToggle
    };
    for (auto* component : components)
        addAndMakeVisible(component);
    addChildComponent(toneList);
    addAndMakeVisible(drumPanel);
    addChildComponent(phonePopup);
    phonePopup.addAndMakeVisible(phonePanel);
    phonePanel.onClose = [this] { setPhoneExpanded(false); };
}

void PadsWorshipEditor::setPhoneExpanded(bool expanded)
{
    phoneExpanded = expanded;
    phonePopup.setVisible(expanded);
    phoneToggle.setButtonText("CELULAR / QR");
    if (expanded)
        phonePopup.toFront(true);
}

bool PadsWorshipEditor::keyPressed(const juce::KeyPress& key)
{
    const auto modifiers = key.getModifiers();
    if (modifiers.isCtrlDown() || modifiers.isAltDown() || modifiers.isCommandDown())
        return false;
    const auto slot = drumSlotForKey(key.getTextCharacter());
    if (slot < 0)
        return false;
#if JUCE_WINDOWS
    // The processor captures Windows key state even when this editor is hidden.
    return processor.isDrumArmed();
#else
    processor.triggerDrum(slot);
    return true;
#endif
}

void PadsWorshipEditor::mouseDown(const juce::MouseEvent&)
{
    grabKeyboardFocus();
}

void PadsWorshipEditor::configureToneList()
{
    toneButton.setComponentID("toneButton");
    toneButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff26333a));
    toneButton.onClick = [this]
    {
        toneList.setVisible(!toneList.isVisible());
        if (toneList.isVisible())
            toneList.toFront(true);
    };
    toneList.setComponentID("toneList");
    toneList.setModel(this);
    toneList.setRowHeight(30);
    toneList.setOutlineThickness(1);
    toneList.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff26333a));
    toneList.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff647287));
}

void PadsWorshipEditor::configureNoteEntry()
{
    noteInput.setMultiLine(false);
    noteInput.setReturnKeyStartsNewLine(false);
    noteInput.setWantsKeyboardFocus(true);
    noteInput.setSelectAllWhenFocused(true);
    noteInput.setInputRestrictions(3);
    noteInput.setTextToShowWhenEmpty("C#", juce::Colour(0xff8d99b4));
    noteInput.setTooltip("Digite C, D#, Bb etc. e pressione Enter");
    noteInput.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff222637));
    noteInput.setColour(juce::TextEditor::textColourId, juce::Colours::white);
    noteInput.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff454b62));
    noteInput.onReturnKey = [this] { applyTypedNote(); };
    noteInput.onEscapeKey = [this] { noteInput.clear(); noteInput.giveAwayKeyboardFocus(); };
}

void PadsWorshipEditor::applyTypedNote()
{
    const auto entered = noteInput.getText();
    const auto toneIndex = toneIndexForNote(entered);
    if (!toneIndex.has_value())
    {
        processor.reportLoadError(juce::String::fromUTF8("Nota inválida: ")
            + entered + ". Use A-G, # ou b.");
        noteInput.selectAll();
        return;
    }
    setToneIndex(*toneIndex);
    noteInput.clear();
    noteInput.giveAwayKeyboardFocus();
}

void PadsWorshipEditor::setToneIndex(int index)
{
    if (index < 0 || index >= Catalog::getToneNames().size())
        return;
    auto* parameter = processor.parameters.getParameter("tone");
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(index)));
    parameter->endChangeGesture();
    toneList.setVisible(false);
}

int PadsWorshipEditor::getNumRows()
{
    return Catalog::getToneNames().size();
}

void PadsWorshipEditor::paintListBoxItem(int row, juce::Graphics& graphics,
    int width, int height, bool selected)
{
    graphics.fillAll(juce::Colour(selected ? 0xff365267 : 0xff26333a));
    graphics.setColour(juce::Colours::white);
    graphics.setFont(juce::FontOptions(16.0f));
    graphics.drawText(Catalog::getToneNames()[row], 10, 0, width - 16, height,
        juce::Justification::centredLeft);
}

void PadsWorshipEditor::listBoxItemClicked(int row, const juce::MouseEvent&)
{
    setToneIndex(row);
}

void PadsWorshipEditor::returnKeyPressed(int row)
{
    setToneIndex(row);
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
        graphics.fillRoundedRectangle(static_cast<float>(x + 4), 334.0f,
            static_cast<float>(width - 8), 310.0f, 15.0f);
        graphics.setColour(juce::Colour(0xff30364a));
        graphics.drawRoundedRectangle(static_cast<float>(x + 4), 334.0f,
            static_cast<float>(width - 8), 310.0f, 15.0f, 1.0f);
    }
}

void PadsWorshipEditor::resized()
{
    title.setBounds(26, 20, 350, 42);
    subtitle.setBounds(26, 62, 560, 24);
    phoneToggle.setBounds(392, 24, 170, 38);
    toneLabel.setBounds(610, 20, 90, 20);
    toneButton.setBounds(610, 45, 80, 38);
    // A lista fica dentro do editor para não ser cortada pela borda da tela.
    toneList.setBounds(610, 85, 105, 250);
    noteLabel.setBounds(700, 20, 90, 20);
    noteInput.setBounds(700, 45, 88, 38);
    transitionLabel.setBounds(800, 20, 110, 20);
    transition.setBounds(800, 45, 120, 38);
    stopAll.setBounds(928, 45, 90, 38);
    drumPanel.setBounds(24, 94, getWidth() - 48, 232);
    phonePopup.setBounds(getLocalBounds());
    phonePanel.setBounds(40, 202, getWidth() - 80, 275);
    const auto width = (getWidth() - 48) / 4;
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto x = 24 + slot * width;
        channelLabels[static_cast<size_t>(slot)].setBounds(x + 24, 346, width - 48, 25);
        families[static_cast<size_t>(slot)].setBounds(x + 24, 376, width - 48, 37);
        faders[static_cast<size_t>(slot)].setBounds(x + width / 2 - 36, 420, 72, 166);
        playButtons[static_cast<size_t>(slot)].setBounds(x + 24, 598, width - 48, 40);
    }
    status.setBounds(28, getHeight() - 48, 660, 28);
    credit.setBounds(getWidth() - 360, getHeight() - 48, 330, 28);
}

void PadsWorshipEditor::timerCallback()
{
    status.setText(processor.getStatus(), juce::dontSendNotification);
    const auto index = juce::jlimit(0, 11,
        juce::roundToInt(processor.parameters.getRawParameterValue("tone")->load()));
    toneButton.setButtonText(Catalog::getToneNames()[index] + "  v");
    for (auto& button : playButtons)
    {
        const auto playing = button.getToggleState();
        button.setButtonText(playing ? "PARAR" : "TOCAR");
        button.setColour(juce::TextButton::buttonColourId,
            juce::Colour(playing ? 0xff672d51 : 0xff38275d));
    }
    if (phoneExpanded)
        phonePanel.refresh();
}
}
