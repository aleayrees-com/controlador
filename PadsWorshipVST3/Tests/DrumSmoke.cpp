#include "DrumSmoke.h"
#include "../Source/DrumSampleBank.h"
#include "../Source/DrumPlayback.h"
#include "../Source/DrumKeys.h"
#include "../Source/DrumKeyboardCapture.h"
#include <cmath>
#include <stdexcept>

namespace
{
void createTestWav(const juce::File& file)
{
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> output = file.createOutputStream();
    const auto options = juce::AudioFormatWriterOptions()
        .withSampleRate(44100).withNumChannels(2).withBitsPerSample(16);
    auto writer = format.createWriterFor(output, options);
    if (writer == nullptr)
        throw std::runtime_error("Nao criou WAV de teste: " + file.getFullPathName().toStdString());
    juce::AudioBuffer<float> tone(2, 4096);
    for (int sample = 0; sample < tone.getNumSamples(); ++sample)
        for (int channel = 0; channel < 2; ++channel)
            tone.setSample(channel, sample, std::sin(sample * 0.06f) * 0.4f);
    if (!writer->writeFromAudioSampleBuffer(tone, 0, tone.getNumSamples()))
        throw std::runtime_error("Nao gravou WAV de teste: " + file.getFullPathName().toStdString());
}

double renderDrumEnergy(pads::DrumPlayback& playback, int blocks, float gain)
{
    juce::AudioBuffer<float> output(2, 512);
    double energy = 0;
    for (int block = 0; block < blocks; ++block)
    {
        output.clear();
        playback.render(output, 512, gain);
        for (int sample = 0; sample < 512; ++sample)
            energy += std::abs(output.getSample(0, sample));
        juce::Thread::sleep(5);
    }
    return energy;
}

void verifyOneShot(const juce::File& file)
{
    pads::DrumPlayback playback;
    playback.prepare(44100, 512);
    if (!playback.load(0, file))
        throw std::runtime_error("Nao carregou sample: " + file.getFullPathName().toStdString());
    playback.trigger(0, false);
    if (renderDrumEnergy(playback, 40, 0.8f) <= 0)
        throw std::runtime_error("Sample carregado nao produziu audio: "
            + file.getFullPathName().toStdString());
    playback.trigger(0, false);
    if (renderDrumEnergy(playback, 4, 0.8f) <= 0)
        throw std::runtime_error("Sample nao reiniciou: " + file.getFullPathName().toStdString());
    playback.trigger(0, false);
    if (renderDrumEnergy(playback, 4, 0.0f) != 0)
        throw std::runtime_error("Volume zero nao silenciou: "
            + file.getFullPathName().toStdString());
    playback.stopAll();
    if (renderDrumEnergy(playback, 4, 0.8f) != 0)
        throw std::runtime_error("PARAR TUDO nao parou o sample: "
            + file.getFullPathName().toStdString());
}

void verifyLoop(const juce::File& file)
{
    pads::DrumPlayback playback;
    playback.prepare(44100, 512);
    if (!playback.load(0, file))
        throw std::runtime_error("Nao carregou loop: " + file.getFullPathName().toStdString());
    if (playback.trigger(0, true) != pads::DrumTriggerResult::started
        || renderDrumEnergy(playback, 40, 0.8f) <= 0)
        throw std::runtime_error("Loop nao repetiu: " + file.getFullPathName().toStdString());
    if (playback.trigger(0, true) != pads::DrumTriggerResult::stopped
        || renderDrumEnergy(playback, 4, 0.8f) != 0)
        throw std::runtime_error("Loop nao parou: " + file.getFullPathName().toStdString());
}

class FakeDrumKeySource final : public pads::DrumKeySource
{
public:
    bool foreground = false;
    bool shortcut = false;
    uint16_t down = 0;
    bool hostForeground() const override { return foreground; }
    uint16_t pressedSlots() const override { return down; }
    bool shortcutHeld() const override { return shortcut; }
};

void verifyKeyboardCapture()
{
    FakeDrumKeySource keys;
    int hits = 0;
    pads::DrumKeyboardCapture capture(keys, [&](int slot) { hits += slot + 1; }, false);
    capture.setArmed(true);
    keys.down = 1;
    capture.pollOnce();
    keys.foreground = true;
    capture.pollOnce();
    if (hits != 0)
        throw std::runtime_error("Tecla pressionada antes do REAPER disparou");
    keys.down = 0;
    capture.pollOnce();
    keys.down = 1;
    capture.pollOnce();
    capture.pollOnce();
    if (hits != 1)
        throw std::runtime_error("Captura de tecla repetiu ou falhou");
    capture.setArmed(false);
    keys.down = 0;
    capture.pollOnce();
    keys.down = 1;
    capture.pollOnce();
    if (hits != 1)
        throw std::runtime_error("Trava nao bloqueou tecla");
}

void verifyRemovedAssignment(pads::DrumSampleBank& bank)
{
    const auto stored = bank.fileFor(0);
    if (!stored.existsAsFile() || !bank.clear(0))
        throw std::runtime_error("Nao removeu atribuicao do bloco 1");
    const auto removed = bank.sample(0);
    if (removed.fileName.isNotEmpty() || removed.label.isNotEmpty() || removed.loop)
        throw std::runtime_error("Bloco 1 manteve som ou loop apos remocao");
    if (!stored.existsAsFile())
        throw std::runtime_error("Remocao apagou arquivo de audio da biblioteca");
    pads::DrumSampleBank restored(stored.getParentDirectory());
    restored.restoreState(bank.saveState());
    if (restored.sample(0).fileName.isNotEmpty())
        throw std::runtime_error("Som removido reapareceu ao restaurar projeto");
}
}

void verifyDrumWorkflow()
{
    for (int slot = 0; slot < pads::DrumSampleBank::slotCount; ++slot)
        if (pads::drumSlotForKey(pads::drumKeyForSlot(slot)[0]) != slot)
            throw std::runtime_error("Mapa de tecla incorreto no bloco " + std::to_string(slot));
    if (pads::drumSlotForKey('Q') != -1)
        throw std::runtime_error("Tecla Q nao deve disparar drums");
    const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory);
    const auto folder = temp.getChildFile("PadsWorshipSmoke-" + juce::Uuid().toString());
    folder.createDirectory();
    const auto wav = folder.getChildFile("kick.wav");
    createTestWav(wav);
    pads::DrumSampleBank original(folder.getChildFile("original"));
    juce::String error;
    if (!original.assign(0, wav, error))
        throw std::runtime_error(error.toStdString());
    original.setLoop(0, true);
    const auto zip = folder.getChildFile("kit.zip");
    if (!original.exportKit(zip, error))
        throw std::runtime_error(error.toStdString());
    pads::DrumSampleBank imported(folder.getChildFile("imported"));
    if (!imported.importKit(zip, error) || imported.sample(0).label != "kick"
        || !imported.sample(0).loop)
        throw std::runtime_error("Kit importado incorretamente: " + error.toStdString());
    verifyOneShot(imported.fileFor(0));
    verifyLoop(imported.fileFor(0));
    verifyKeyboardCapture();
    verifyRemovedAssignment(imported);
    if (folder.getParentDirectory() == temp)
        folder.deleteRecursively();
}
