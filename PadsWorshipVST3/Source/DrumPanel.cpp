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
    choose.addMouseListener(this, false);
    choose.setTooltip("Clique direito para remover o som deste bloco.");
    addAndMakeVisible(choose);
}

void DrumBlock::paint(juce::Graphics& graphics)
{
    const auto lit = processor.isDrumPlaying(slot);
    const auto loop = processor.getDrumSample(slot).loop;
    paintBackground(graphics, lit, loop);
    paintIdentity(graphics, loop);
    paintLoopMarker(graphics, loop);
}

void DrumBlock::paintBackground(juce::Graphics& graphics, bool lit, bool loop) const
{
    const auto neonYellow = assignmentMode && loop;
    const auto blocked = !processor.isDrumArmed();
    const auto fill = neonYellow ? 0xfff6db13 : lit ? 0xffeb244d
        : assignmentMode ? 0xff514619 : blocked ? 0xff343b4d : 0xff17478a;
    const auto border = neonYellow ? 0xffffff7a : lit ? 0xffff7894
        : assignmentMode ? 0xffd9b732 : blocked ? 0xff768095 : 0xff58aaff;
    graphics.setColour(juce::Colour(fill));
    graphics.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2), 9.0f);
    graphics.setColour(juce::Colour(border));
    graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2), 9.0f, 2.0f);
}

void DrumBlock::paintIdentity(juce::Graphics& graphics, bool loop) const
{
    graphics.setColour(assignmentMode && loop ? juce::Colours::black : juce::Colours::white);
    graphics.setFont(juce::FontOptions(21.0f, juce::Font::bold));
    graphics.drawText(key, 4, 6, getWidth() - 8, 28, juce::Justification::centred);
    const auto name = processor.getDrumSample(slot).label;
    graphics.setFont(juce::FontOptions(11.0f));
    graphics.drawFittedText(name.isNotEmpty() ? name : "SEM SOM",
        5, 38, getWidth() - 10, 34, juce::Justification::centred, 2);
}

void DrumBlock::paintLoopMarker(juce::Graphics& graphics, bool loop) const
{
    if (!loop)
        return;
    graphics.setColour(assignmentMode ? juce::Colours::black : juce::Colour(0xffffe548));
    graphics.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    const auto sample = processor.getDrumSample(slot);
    const auto text = sample.needsTimingReview ? "REVISAR LOOP"
        : sample.originalBpm > 0 ? "LOOP " + juce::String(sample.originalBpm, 0) + " BPM"
            : "LOOP BPM ?";
    graphics.drawFittedText(text, 4, 75, getWidth() - 8, 15,
        juce::Justification::centred, 1);
}

void DrumBlock::resized()
{
    choose.setBounds(5, getHeight() - 30, getWidth() - 10, 24);
}

void DrumBlock::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        if (onRemove) onRemove();
        return;
    }
    if (event.eventComponent == &choose)
        return;
    grabKeyboardFocus();
    if (assignmentMode)
    {
        processor.setDrumLoop(slot, !processor.getDrumSample(slot).loop);
        if (onLoopChanged) onLoopChanged(slot);
    }
    else
        processor.triggerDrum(slot);
    repaint();
}

void DrumBlock::setAssignmentMode(bool enabled)
{
    assignmentMode = enabled;
    choose.setVisible(!enabled);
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
        block->onRemove = [this, slot] { confirmRemoveSample(slot); };
        block->onLoopChanged = [this](int slot) { selectLoopBlock(slot); };
        addAndMakeVisible(*block);
        blocks[static_cast<size_t>(slot)] = std::move(block);
    }
    exportButton.onClick = [this] { exportKit(); };
    importButton.onClick = [this] { importKit(); };
    armButton.setClickingTogglesState(true);
    armButton.onClick = [this] { processor.setDrumArmed(armButton.getToggleState()); };
    armButton.setTooltip("Ativar libera os blocos e as teclas 1-0, - e =. Bloquear para todos os drums.");
    loopButton.setClickingTogglesState(true);
    loopButton.onClick = [this] { setLoopAssignmentMode(loopButton.getToggleState()); };
    volumeLabel.setText("VOLUME DRUMS", juce::dontSendNotification);
    volumeLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    drumVolume.setSliderStyle(juce::Slider::LinearHorizontal);
    drumVolume.setTextBoxStyle(juce::Slider::TextBoxRight, false, 55, 24);
    drumVolume.setRange(0, 1, 0.01);
    bpmLabel.setText("BPM ORIGINAL", juce::dontSendNotification);
    bpmLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    bpmEditor.setInputRestrictions(6, "0123456789.,");
    bpmEditor.setTooltip("BPM do arquivo antes da sincronização. Digite e pressione Enter.");
    bpmEditor.onReturnKey = [this] { applyOriginalBpm(); };
    volumeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor.parameters, "drumGain", drumVolume);
    followNotebook.setTooltip("Use com ASIO ou saída que ignora o volume do Windows. Em DirectSound, deixe desligado.");
    notebookAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, "followWindows", followNotebook);
    addAndMakeVisible(exportButton);
    addAndMakeVisible(importButton);
    addAndMakeVisible(armButton);
    addAndMakeVisible(loopButton);
    addAndMakeVisible(volumeLabel);
    addAndMakeVisible(drumVolume);
    addAndMakeVisible(bpmLabel);
    addAndMakeVisible(bpmEditor);
    addAndMakeVisible(followNotebook);
    setLoopAssignmentMode(false);
    refreshArmButton();
    startTimerHz(60);
}

void DrumPanel::paint(juce::Graphics& graphics)
{
    graphics.setColour(juce::Colour(0xff171b2a));
    graphics.fillRoundedRectangle(getLocalBounds().toFloat(), 10.0f);
    graphics.setColour(juce::Colour(0xff364362));
    graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 10.0f, 1.0f);
    graphics.setColour(juce::Colour(0xffaeb8d0));
    graphics.setFont(juce::FontOptions(13.0f));
    const auto instruction = assignmentMode
        ? "MODO LOOP+BPM: marque blocos; corrija o BPM original à direita, se necessário."
        : "DRUM PADS: escolha SOM, ative e toque com 1-0, - e =. Clique direito para remover.";
    graphics.drawText(instruction,
        9, 4, getWidth() - 18, 22, juce::Justification::centredLeft);
}

void DrumPanel::resized()
{
    const auto gap = 4;
    const auto width = (getWidth() - 16 - gap * 11) / 12;
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot)
        blocks[static_cast<size_t>(slot)]->setBounds(8 + slot * (width + gap), 64, width, 125);
    armButton.setBounds(8, 28, 122, 30);
    loopButton.setBounds(136, 28, 174, 30);
    exportButton.setBounds(316, 28, 130, 30);
    importButton.setBounds(452, 28, 130, 30);
    volumeLabel.setBounds(getWidth() - 317, 28, 133, 30);
    drumVolume.setBounds(getWidth() - 184, 28, 176, 30);
    bpmLabel.setBounds(getWidth() - 317, 28, 140, 30);
    bpmEditor.setBounds(getWidth() - 174, 29, 166, 28);
    followNotebook.setBounds(8, 196, 320, 26);
}

void DrumPanel::setLoopAssignmentMode(bool enabled)
{
    if (enabled && !assignmentMode)
    {
        assignmentState.begin(processor.isDrumArmed());
        processor.setDrumArmed(false);
    }
    else if (!enabled && assignmentMode && assignmentState.shouldRestore())
        processor.setDrumArmed(true);
    assignmentMode = enabled;
    volumeLabel.setVisible(!enabled);
    drumVolume.setVisible(!enabled);
    bpmLabel.setVisible(enabled);
    bpmEditor.setVisible(enabled);
    if (!enabled)
        selectedBpmSlot = -1;
    armButton.setEnabled(!enabled);
    for (auto& block : blocks)
        block->setAssignmentMode(enabled);
    loopButton.setButtonText(enabled ? "FECHAR LOOP+BPM" : "ATRIBUIR LOOP+BPM");
    loopButton.setColour(juce::TextButton::buttonColourId,
        juce::Colour(enabled ? 0xffbda400 : 0xff38275d));
    repaint();
}

void DrumPanel::selectLoopBlock(int slot)
{
    selectedBpmSlot = slot;
    const auto sample = processor.getDrumSample(slot);
    bpmLabel.setText("BPM ORIGINAL " + drumKeyForSlot(slot), juce::dontSendNotification);
    bpmEditor.setText(sample.originalBpm > 0 ? juce::String(sample.originalBpm, 1) : "",
        juce::dontSendNotification);
}

void DrumPanel::applyOriginalBpm()
{
    if (selectedBpmSlot < 0)
        return;
    const auto bpm = bpmEditor.getText().replaceCharacter(',', '.').getFloatValue();
    if (processor.setDrumOriginalBpm(selectedBpmSlot, bpm))
        blocks[static_cast<size_t>(selectedBpmSlot)]->refresh();
    bpmEditor.giveAwayKeyboardFocus();
}

void DrumPanel::refreshArmButton()
{
    const auto armed = processor.isDrumArmed();
    armButton.setToggleState(armed, juce::dontSendNotification);
    armButton.setButtonText(armed ? "BLOQUEAR DRUMS" : "ATIVAR DRUMS");
    armButton.setColour(juce::TextButton::buttonColourId,
        juce::Colour(armed ? 0xff862944 : 0xff246d73));
}

void DrumPanel::chooseSample(int slot)
{
    processor.setDrumArmed(false);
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

void DrumPanel::confirmRemoveSample(int slot)
{
    const auto sample = processor.getDrumSample(slot);
    if (sample.fileName.isEmpty())
        return;
    const auto key = drumKeyForSlot(slot);
    const auto message = "Remover \"" + sample.label + "\" do bloco " + key
        + juce::String::fromUTF8("?\nO arquivo original não será apagado.");
    const auto options = juce::MessageBoxOptions::makeOptionsOkCancel(
        juce::MessageBoxIconType::WarningIcon, "Remover som", message,
        "REMOVER", "CANCELAR", this);
    juce::Component::SafePointer<DrumPanel> safe(this);
    juce::AlertWindow::showAsync(options, [safe, slot, key](int result)
    {
        if (result != 1 || safe == nullptr)
            return;
        if (safe->processor.removeDrumSample(slot))
            safe->processor.reportStatus("Som removido do bloco " + key);
        safe->blocks[static_cast<size_t>(slot)]->refresh();
    });
}

void DrumPanel::exportKit()
{
    processor.setDrumArmed(false);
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
    processor.setDrumArmed(false);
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
    refreshArmButton();
    if (!isVisible())
        return;
    for (auto& block : blocks)
        block->refresh();
}
}
