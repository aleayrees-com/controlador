#include "DrumPanel.h"
#include "DrumKeys.h"

namespace pads
{
DrumBlock::DrumBlock(PadsWorshipProcessor& owner, int index, juce::String triggerKey)
    : processor(owner), slot(index), key(std::move(triggerKey))
{
    setWantsKeyboardFocus(true);
    choose.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff38275d));
    choose.onClick = [this] { if (onChoose) onChoose(); };
    addAndMakeVisible(choose);
}

void DrumBlock::paint(juce::Graphics& graphics)
{
    const auto lit = processor.isDrumPlaying(slot);
    const auto background = juce::Colour(lit ? 0xffb54d57 : 0xff242936);
    graphics.setColour(background);
    graphics.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2), 9.0f);
    graphics.setColour(juce::Colour(lit ? 0xffffc1a4 : 0xff65718b));
    graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2), 9.0f, 2.0f);
    graphics.setColour(juce::Colours::white);
    graphics.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    graphics.drawText(key, 4, 13, getWidth() - 8, 34, juce::Justification::centred);
    const auto name = processor.getDrumSample(slot).label;
    graphics.setFont(juce::FontOptions(12.0f));
    graphics.drawFittedText(name.isNotEmpty() ? name : "SEM SOM",
        7, 60, getWidth() - 14, 58, juce::Justification::centred, 3);
}

void DrumBlock::resized()
{
    choose.setBounds(6, getHeight() - 42, getWidth() - 12, 30);
}

void DrumBlock::mouseDown(const juce::MouseEvent&)
{
    grabKeyboardFocus();
    processor.triggerDrum(slot);
    repaint();
}

void DrumBlock::refresh()
{
    repaint();
}

DrumPanel::DrumPanel(PadsWorshipProcessor& owner) : processor(owner)
{
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot)
    {
        auto block = std::make_unique<DrumBlock>(processor, slot, drumKeyForSlot(slot));
        block->onChoose = [this, slot] { chooseSample(slot); };
        addAndMakeVisible(*block);
        blocks[static_cast<size_t>(slot)] = std::move(block);
    }
    exportButton.onClick = [this] { exportKit(); };
    importButton.onClick = [this] { importKit(); };
    volumeLabel.setText("VOLUME DRUMS", juce::dontSendNotification);
    volumeLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    drumVolume.setSliderStyle(juce::Slider::LinearHorizontal);
    drumVolume.setTextBoxStyle(juce::Slider::TextBoxRight, false, 55, 24);
    drumVolume.setRange(0, 1, 0.01);
    volumeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, "drumGain", drumVolume);
    followNotebook.setTooltip("Use com ASIO ou saída que ignora o volume do Windows. Em DirectSound, deixe desligado.");
    notebookAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, "followWindows", followNotebook);
    addAndMakeVisible(exportButton);
    addAndMakeVisible(importButton);
    addAndMakeVisible(volumeLabel);
    addAndMakeVisible(drumVolume);
    addAndMakeVisible(followNotebook);
    startTimerHz(12);
}

void DrumPanel::paint(juce::Graphics& graphics)
{
    graphics.setColour(juce::Colour(0xffaeb8d0));
    graphics.setFont(juce::FontOptions(16.0f));
    graphics.drawText("Clique em SOM para escolher um arquivo. Clique no bloco ou use a tecla indicada para tocar.",
        8, 16, getWidth() - 16, 30, juce::Justification::centredLeft);
}

void DrumPanel::resized()
{
    const auto gap = 4;
    const auto width = (getWidth() - 16 - gap * 11) / 12;
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot)
        blocks[static_cast<size_t>(slot)]->setBounds(8 + slot * (width + gap), 74, width, 180);
    exportButton.setBounds(8, 290, 150, 38);
    importButton.setBounds(170, 290, 150, 38);
    volumeLabel.setBounds(getWidth() - 312, 288, 132, 38);
    drumVolume.setBounds(getWidth() - 180, 288, 172, 38);
    followNotebook.setBounds(8, 348, 320, 36);
}

void DrumPanel::chooseSample(int slot)
{
    const auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
    const auto samples = home.getChildFile("Downloads/PRODUÇAO/SAMPLES");
    chooser = std::make_unique<juce::FileChooser>("Escolha o som do bloco",
        samples.isDirectory() ? samples : home, "*.wav;*.mp3");
    juce::Component::SafePointer<DrumPanel> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode
        | juce::FileBrowserComponent::canSelectFiles,
        [safe, slot](const juce::FileChooser& selected)
        {
            if (safe == nullptr || selected.getResult() == juce::File())
                return;
            juce::String error;
            if (!safe->processor.assignDrumSample(slot, selected.getResult(), error))
                safe->processor.reportLoadError(error);
            else
                safe->processor.reportStatus("Som " + juce::String(slot + 1) + ": "
                    + selected.getResult().getFileName());
            safe->blocks[static_cast<size_t>(slot)]->refresh();
        });
}

void DrumPanel::exportKit()
{
    chooser = std::make_unique<juce::FileChooser>("Exportar kit de drums",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("Pads Worship Drums.zip"), "*.zip");
    juce::Component::SafePointer<DrumPanel> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode
        | juce::FileBrowserComponent::canSelectFiles
        | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe](const juce::FileChooser& selected)
        {
            if (safe == nullptr || selected.getResult() == juce::File())
                return;
            juce::String error;
            if (!safe->processor.exportDrumKit(selected.getResult().withFileExtension(".zip"), error))
                safe->processor.reportLoadError(error);
            else
                safe->processor.reportStatus("Kit exportado: "
                    + selected.getResult().withFileExtension(".zip").getFileName());
        });
}

void DrumPanel::importKit()
{
    chooser = std::make_unique<juce::FileChooser>("Importar kit de drums",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.zip");
    juce::Component::SafePointer<DrumPanel> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode
        | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& selected)
        {
            if (safe == nullptr || selected.getResult() == juce::File())
                return;
            juce::String error;
            if (!safe->processor.importDrumKit(selected.getResult(), error))
                safe->processor.reportLoadError(error);
            else
                safe->processor.reportStatus("Kit importado: " + selected.getResult().getFileName());
            safe->repaint();
        });
}

void DrumPanel::timerCallback()
{
    if (!isVisible())
        return;
    for (auto& block : blocks)
        block->refresh();
}
}
