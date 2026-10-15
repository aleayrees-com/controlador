#include "DrumSmoke.h"
#include "../Source/DrumSampleBank.h"
#include "../Source/DrumPlayback.h"
#include "../Source/DrumKeys.h"
#include "../Source/DrumKeyboardCapture.h"
#include "../Source/DrumTempo.h"
#include "../Source/DrumAssignmentState.h"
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

double renderDrumEnergy(pads::DrumPlayback& playback, int blocks,
    float gain, double hostBpm = 0)
{
    juce::AudioBuffer<float> output(2, 512);
    double energy = 0;
    for (int block = 0; block < blocks; ++block)
    {
        output.clear();
        playback.render(output, 512, gain, hostBpm);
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
    capture.setArmed(true);
    keys.down = 0;
    capture.pollOnce();
    for (int slot : { 8, 7, 6, 9 })
    {
        keys.down = static_cast<uint16_t>(1u << slot);
        capture.pollOnce();
        keys.down = 0;
        capture.pollOnce();
    }
    if (hits != 35)
        throw std::runtime_error("Sequencia rapida 9-8-7-0 perdeu teclas");
}

void verifyTempoAvailable(const juce::File& file)
{
    pads::DrumTempo tempo;
    if (!tempo.available())
        throw std::runtime_error("SoundTouchDLL ausente ao testar sincronizacao");
    tempo.prepare(44100);
    pads::DrumPlayback playback;
    playback.prepare(44100, 512);
    if (!playback.load(5, file, 120))
        throw std::runtime_error("Nao carregou loop para BPM de teste");
    playback.trigger(5, true);
    juce::AudioBuffer<float> output(2, 512);
    output.clear();
    playback.render(output, 512, 0.8f, 90);
    if (renderDrumEnergy(playback, 24, 0.8f, 90) <= 0)
        throw std::runtime_error("Loop sincronizado ficou silencioso");
    int crossings = 0;
    float previous = 0;
    for (int block = 0; block < 8; ++block)
    {
        output.clear();
        playback.render(output, 512, 0.8f, 90);
        for (int frame = 0; frame < 512; ++frame)
        {
            const auto current = output.getSample(0, frame);
            crossings += previous <= 0 && current > 0 ? 1 : 0;
            previous = current;
        }
    }
    const auto frequency = crossings * 44100.0 / (8 * 512);
    if (frequency < 370 || frequency > 470)
        throw std::runtime_error("Sincronizacao mudou o pitch: "
            + std::to_string(frequency) + " Hz; esperado 421 Hz");
}

void verifyRemovedAssignment(pads::DrumSampleBank& bank)
{
    const auto stored = bank.fileFor(0);
    juce::String error;
    if (!stored.existsAsFile() || !bank.clear(0, error))
        throw std::runtime_error("Nao removeu atribuicao do bloco 1");
    const auto removed = bank.sample(0);
    if (removed.fileName.isNotEmpty() || removed.label.isNotEmpty() || removed.loop)
        throw std::runtime_error("Bloco 1 manteve som ou loop apos remocao");
    if (!stored.existsAsFile())
        throw std::runtime_error("Remocao apagou arquivo de audio da biblioteca");
    pads::DrumSampleBank restored(stored.getParentDirectory());
    if (restored.sample(0).fileName.isNotEmpty())
        throw std::runtime_error("Som removido reapareceu ao restaurar projeto");
}

void verifyAssignmentSurvivesReopen(const juce::File& folder, const juce::File& wav)
{
    {
        pads::DrumSampleBank first(folder);
        juce::String error;
        if (!first.assign(9, wav, error) || !first.setLoop(9, true, error))
            throw std::runtime_error("Nao atribuiu som persistente: " + error.toStdString());
    }
    pads::DrumSampleBank reopened(folder);
    if (reopened.sample(9).label != "kick" || !reopened.sample(9).loop
        || !reopened.fileFor(9).existsAsFile())
        throw std::runtime_error("Som do bloco 0 sumiu apos reabrir o VST");
    juce::String error;
    if (!reopened.restoreProjectState(juce::ValueTree("DrumKit"), error)
        || reopened.sample(9).label != "kick")
        throw std::runtime_error("Projeto antigo sobrescreveu kit local: " + error.toStdString());
}

void verifyLegacyProjectMigration(const juce::File& folder,
    const pads::DrumSampleBank& source)
{
    folder.createDirectory();
    const auto sample = source.sample(0);
    if (!source.fileFor(0).copyFileTo(folder.getChildFile(sample.fileName)))
        throw std::runtime_error("Nao preparou amostra do projeto legado");
    juce::String error;
    pads::DrumSampleBank migrated(folder);
    if (!migrated.restoreProjectState(source.saveState(), error))
        throw std::runtime_error("Nao migrou projeto legado: " + error.toStdString());
    pads::DrumSampleBank reopened(folder);
    if (reopened.sample(0).label != "kick" || !reopened.fileFor(0).existsAsFile())
        throw std::runtime_error("Projeto legado nao gerou kit local");
}
}

void verifyDrumWorkflow()
{
    pads::DrumAssignmentState assignment;
    assignment.begin(true);
    if (!assignment.shouldRestore())
        throw std::runtime_error("Ativacao anterior nao foi guardada para atribuir loop");
    assignment.begin(false);
    if (assignment.shouldRestore())
        throw std::runtime_error("Modo bloqueado nao deve religar drums");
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
    verifyAssignmentSurvivesReopen(folder.getChildFile("persistent"), wav);
    pads::DrumSampleBank original(folder.getChildFile("original"));
    juce::String error;
    if (!original.assign(0, wav, error))
        throw std::runtime_error(error.toStdString());
    if (!original.setLoop(0, true, error))
        throw std::runtime_error("Nao salvou loop do bloco 1: " + error.toStdString());
    if (!original.setOriginalBpm(0, 108.0f, error))
        throw std::runtime_error("Nao salvou BPM original: " + error.toStdString());
    verifyLegacyProjectMigration(folder.getChildFile("legacy"), original);
    const auto zip = folder.getChildFile("kit.zip");
    if (!original.exportKit(zip, error))
        throw std::runtime_error(error.toStdString());
    pads::DrumSampleBank imported(folder.getChildFile("imported"));
    if (!imported.importKit(zip, error) || imported.sample(0).label != "kick"
        || !imported.sample(0).loop || imported.sample(0).originalBpm != 108.0f)
        throw std::runtime_error("Kit importado incorretamente: " + error.toStdString());
    pads::DrumSampleBank reimported(folder.getChildFile("imported"));
    if (reimported.sample(0).label != "kick"
        || reimported.sample(0).originalBpm != 108.0f)
        throw std::runtime_error("Kit importado nao persistiu apos reabrir");
    verifyOneShot(imported.fileFor(0));
    verifyLoop(imported.fileFor(0));
    verifyTempoAvailable(imported.fileFor(0));
    verifyKeyboardCapture();
    verifyRemovedAssignment(imported);
    if (folder.getParentDirectory() == temp)
        folder.deleteRecursively();
}
