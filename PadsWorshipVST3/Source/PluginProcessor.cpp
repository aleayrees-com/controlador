#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RemoteLink.h"
#include <stdexcept>

namespace pads
{
namespace
{
class LoadJob final : public juce::ThreadPoolJob
{
public:
    LoadJob(PadsWorshipProcessor& processor, int index, uint64_t version,
        juce::File file, bool skipIntro)
        : ThreadPoolJob("Carregar MP3"), owner(processor), slot(index),
          requestVersion(version), audioFile(std::move(file)), startAtTen(skipIntro) {}

    JobStatus runJob() override
    {
        if (!owner.isLoadCurrent(slot, requestVersion))
            return jobHasFinished;
        try
        {
            auto voice = std::make_unique<PlaybackVoice>(audioFile, owner.getReaderThread(),
                owner.getBlockSize(), owner.getHostRate(), startAtTen);
            owner.installLoaded(slot, requestVersion, std::move(voice));
        }
        catch (const std::exception& error)
        {
            owner.reportLoadError("Falha ao abrir " + audioFile.getFileName() + ": " + error.what());
        }
        return jobHasFinished;
    }

private:
    PadsWorshipProcessor& owner;
    int slot;
    uint64_t requestVersion;
    juce::File audioFile;
    bool startAtTen;
};
}

juce::AudioProcessorValueTreeState::ParameterLayout
PadsWorshipProcessor::createLayout(const Catalog& catalog)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "tone", 1 }, "Tom global", Catalog::getToneNames(), 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "transition", 1 }, juce::String::fromUTF8("Transição em segundos"),
        juce::NormalisableRange<float>(1.0f, 10.0f, 0.1f), 3.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "drumGain", 1 }, "Volume drums",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.8f));
    auto names = catalog.getFamilyNames();
    if (names.isEmpty())
        names.add("Pads ausentes");
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto suffix = juce::String(slot + 1);
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { "family" + suffix, 1 }, "Pad " + suffix, names,
            std::min(slot, names.size() - 1)));
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { "gain" + suffix, 1 }, "Volume " + suffix,
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.75f));
        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { "play" + suffix, 1 }, "Tocar " + suffix, false));
    }
    return layout;
}

PadsWorshipProcessor::PadsWorshipProcessor()
    : AudioProcessor(BusesProperties().withOutput("Stereo", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PadsState", createLayout(catalog)),
      drumBank(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
          .getChildFile("Pads Worship").getChildFile("DrumSamples")),
      drumCapture(drumKeys, [this](int slot) { triggerDrum(slot); })
{
    readerThread.startThread();
    for (int slot = 0; slot < 4; ++slot)
        gainParameters[static_cast<size_t>(slot)] =
            parameters.getRawParameterValue("gain" + juce::String(slot + 1));
    drumGainParameter = parameters.getRawParameterValue("drumGain");
    statusMessage = catalog.getFamilyCount() > 0
        ? juce::String(catalog.getFamilyCount()) + " tipos de pad carregados"
        : juce::String::fromUTF8("Biblioteca Pads não encontrada no pacote VST3");
    loadDrumSounds();
    remoteLink = std::make_unique<RemoteLink>(*this);
    startTimerHz(20);
}

PadsWorshipProcessor::~PadsWorshipProcessor()
{
    stopTimer();
    remoteLink.reset();
    loadPool.removeAllJobs(true, 5000);
    for (auto& layer : layers)
        layer.clear();
    readerThread.stopThread(5000);
}

const Catalog& PadsWorshipProcessor::getCatalog() const { return catalog; }
juce::TimeSliceThread& PadsWorshipProcessor::getReaderThread() { return readerThread; }
int PadsWorshipProcessor::getBlockSize() const { return blockSize.load(); }
double PadsWorshipProcessor::getHostRate() const { return hostRate.load(); }

DrumSample PadsWorshipProcessor::getDrumSample(int slot) const
{
    return drumBank.sample(slot);
}

bool PadsWorshipProcessor::assignDrumSample(int slot, const juce::File& file,
    juce::String& error)
{
    if (!drumBank.assign(slot, file, error))
        return false;
    if (drumPlayback.load(slot, drumBank.fileFor(slot), drumBank.sample(slot).originalBpm))
    {
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
        return true;
    }
    error = "Falha ao carregar " + file.getFullPathName() + "; esperado WAV ou MP3 válido.";
    return false;
}

bool PadsWorshipProcessor::removeDrumSample(int slot)
{
    juce::String error;
    if (!drumBank.clear(slot, error))
    {
        if (error.isNotEmpty())
            reportLoadError(error);
        return false;
    }
    drumPlayback.clear(slot);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

bool PadsWorshipProcessor::exportDrumKit(const juce::File& zip, juce::String& error) const
{
    return drumBank.exportKit(zip, error);
}

bool PadsWorshipProcessor::importDrumKit(const juce::File& zip, juce::String& error)
{
    setDrumArmed(false);
    if (!drumBank.importKit(zip, error))
        return false;
    loadDrumSounds();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

void PadsWorshipProcessor::loadDrumSounds()
{
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot)
    {
        const auto file = drumBank.fileFor(slot);
        if (file.existsAsFile())
            drumPlayback.load(slot, file, drumBank.sample(slot).originalBpm);
        else
            drumPlayback.clear(slot);
    }
}

void PadsWorshipProcessor::triggerDrum(int slot)
{
    if (!isDrumArmed() || slot < 0 || slot >= DrumSampleBank::slotCount)
        return;
    pendingDrumTriggers[static_cast<size_t>(slot)].fetch_add(1, std::memory_order_relaxed);
}

void PadsWorshipProcessor::clearDrumTriggers()
{
    for (auto& pending : pendingDrumTriggers)
        pending.store(0);
    for (auto& pending : pendingLoopLaunch)
        pending.store(false);
}

bool PadsWorshipProcessor::setDrumLoop(int slot, bool enabled)
{
    juce::String error;
    if (!drumBank.setLoop(slot, enabled, error))
    {
        if (error.isNotEmpty())
            reportLoadError(error);
        return false;
    }
    drumPlayback.stop(slot);
    drumPlayback.setOriginalBpm(slot, drumBank.sample(slot).originalBpm);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

bool PadsWorshipProcessor::setDrumOriginalBpm(int slot, float bpm)
{
    juce::String error;
    if (!drumBank.setOriginalBpm(slot, bpm, error))
    {
        reportLoadError(error);
        return false;
    }
    drumPlayback.setOriginalBpm(slot, bpm);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

void PadsWorshipProcessor::setDrumArmed(bool enabled)
{
    drumCapture.setArmed(enabled);
    if (!enabled)
    {
        clearDrumTriggers();
        drumPlayback.stopAll();
    }
}

bool PadsWorshipProcessor::isDrumArmed() const
{
    return drumCapture.isArmed();
}

bool PadsWorshipProcessor::isDrumPlaying(int slot) const
{
    return drumPlayback.isPlaying(slot);
}

juce::String PadsWorshipProcessor::getStatus() const
{
    std::scoped_lock guard(statusMutex);
    return statusMessage;
}

void PadsWorshipProcessor::reportLoadError(const juce::String& message)
{
    reportStatus(message);
}

void PadsWorshipProcessor::reportStatus(const juce::String& message)
{
    std::scoped_lock guard(statusMutex);
    statusMessage = message;
}

bool PadsWorshipProcessor::isLoadCurrent(int slot, uint64_t version) const
{
    return loadVersions[static_cast<size_t>(slot)].load() == version;
}

void PadsWorshipProcessor::installLoaded(int slot, uint64_t version,
    std::unique_ptr<PlaybackVoice> voice)
{
    if (!isLoadCurrent(slot, version))
        return;
    const auto seconds = parameters.getRawParameterValue("transition")->load();
    layers[static_cast<size_t>(slot)].install(std::move(voice), seconds, getHostRate());
}

int PadsWorshipProcessor::parameterIndex(const juce::String& id) const
{
    return juce::roundToInt(parameters.getRawParameterValue(id)->load());
}

bool PadsWorshipProcessor::parameterEnabled(const juce::String& id) const
{
    return parameters.getRawParameterValue(id)->load() >= 0.5f;
}

void PadsWorshipProcessor::requestLoad(int slot, int family, int tone)
{
    const auto file = catalog.getFile(family, tone);
    if (!file.existsAsFile())
    {
        reportLoadError("MP3 ausente para camada " + juce::String(slot + 1));
        return;
    }
    const auto version = ++loadVersions[static_cast<size_t>(slot)];
    const auto skipIntro = layers[static_cast<size_t>(slot)].isAudible();
    loadPool.addJob(new LoadJob(*this, slot, version, file, skipIntro), true);
}

void PadsWorshipProcessor::timerCallback()
{
    dispatchRemoteCommands();
    if (!prepared.load())
        return;
    refreshNotebookVolume();
    if (reloadNeeded.exchange(false))
    {
        lastTone = -1;
        lastFamilies.fill(-1);
        lastPlay.fill(false);
    }
    const auto tone = parameterIndex("tone");
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto suffix = juce::String(slot + 1);
        const auto family = parameterIndex("family" + suffix);
        if (tone != lastTone || family != lastFamilies[static_cast<size_t>(slot)])
            requestLoad(slot, family, tone);
        lastFamilies[static_cast<size_t>(slot)] = family;
        const auto shouldPlay = parameterEnabled("play" + suffix);
        if (shouldPlay != lastPlay[static_cast<size_t>(slot)])
            shouldPlay ? layers[static_cast<size_t>(slot)].start()
                       : layers[static_cast<size_t>(slot)].stop(getHostRate());
        lastPlay[static_cast<size_t>(slot)] = shouldPlay;
    }
    lastTone = tone;
}

void PadsWorshipProcessor::refreshNotebookVolume()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastVolumePoll < 250)
        return;
    lastVolumePoll = now;
    const auto gain = juce::SystemAudioVolume::isMuted()
        ? 0.0f : juce::SystemAudioVolume::getGain();
    notebookVolume.store(juce::jlimit(0.0f, 1.0f, gain));
}

void PadsWorshipProcessor::stopAll()
{
    clearDrumTriggers();
    drumPlayback.stopAll();
    for (int slot = 0; slot < 4; ++slot)
        parameters.getParameter("play" + juce::String(slot + 1))->setValueNotifyingHost(0.0f);
}

const juce::String PadsWorshipProcessor::getName() const { return "Pads Worship"; }
bool PadsWorshipProcessor::acceptsMidi() const { return false; }
bool PadsWorshipProcessor::producesMidi() const { return false; }
bool PadsWorshipProcessor::isMidiEffect() const { return false; }
double PadsWorshipProcessor::getTailLengthSeconds() const { return 3; }
int PadsWorshipProcessor::getNumPrograms() { return 1; }
int PadsWorshipProcessor::getCurrentProgram() { return 0; }
void PadsWorshipProcessor::setCurrentProgram(int) {}
const juce::String PadsWorshipProcessor::getProgramName(int) { return {}; }
void PadsWorshipProcessor::changeProgramName(int, const juce::String&) {}

void PadsWorshipProcessor::prepareToPlay(double rate, int samplesPerBlock)
{
    hostRate.store(rate);
    blockSize.store(samplesPerBlock);
    notebookGainSmoother.reset(rate, 0.05);
    notebookGainSmoother.setCurrentAndTargetValue(notebookVolume.load());
    drumPlayback.prepare(rate, samplesPerBlock);
    prepared.store(true);
    reloadNeeded.store(true);
}

void PadsWorshipProcessor::releaseResources() { prepared.store(false); }

bool PadsWorshipProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet().isDisabled();
}

void PadsWorshipProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (buffer.getNumChannels() < 2)
        return;
    for (int slot = 0; slot < 4; ++slot)
    {
        const auto gain = gainParameters[static_cast<size_t>(slot)]->load();
        layers[static_cast<size_t>(slot)].render(buffer, buffer.getNumSamples(), gain);
    }
    const auto clock = currentHostClock();
    hostBpm.store(clock.bpm, std::memory_order_relaxed);
    const auto offsets = dispatchDrumTriggers(clock, buffer.getNumSamples());
    drumPlayback.render(buffer, buffer.getNumSamples(), drumGainParameter->load(),
        clock.bpm, offsets);
    notebookGainSmoother.setTargetValue(notebookVolume.load());
    const auto startGain = notebookGainSmoother.getCurrentValue();
    const auto endGain = notebookGainSmoother.skip(buffer.getNumSamples());
    buffer.applyGainRamp(0, buffer.getNumSamples(), startGain, endGain);
}

bool PadsWorshipProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* PadsWorshipProcessor::createEditor()
{
    return new PadsWorshipEditor(*this);
}

void PadsWorshipProcessor::getStateInformation(juce::MemoryBlock& data)
{
    auto state = parameters.copyState();
    state.addChild(drumBank.saveState(), -1, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, data);
}

void PadsWorshipProcessor::setStateInformation(const void* data, int size)
{
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr)
        return;
    setDrumArmed(false);
    auto state = juce::ValueTree::fromXml(*xml);
    const auto kit = state.getChildWithName("DrumKit");
    juce::String error;
    if (!drumBank.restoreProjectState(kit, error))
        reportLoadError(error);
    if (kit.isValid())
        state.removeChild(kit, nullptr);
    parameters.replaceState(state);
    loadDrumSounds();
    stopAll();
    for (auto& layer : layers)
        layer.clear();
    reloadNeeded.store(true);
}

juce::var PadsWorshipProcessor::remoteLayerSnapshot(int slot) const
{
    const auto suffix = juce::String(slot + 1);
    auto* layer = new juce::DynamicObject();
    layer->setProperty("family", parameterIndex("family" + suffix));
    layer->setProperty("gain", parameters.getRawParameterValue("gain" + suffix)->load());
    layer->setProperty("play", parameterEnabled("play" + suffix));
    return juce::var(layer);
}

juce::var PadsWorshipProcessor::remoteDrumSnapshot(int slot) const
{
    const auto sample = getDrumSample(slot);
    auto* drum = new juce::DynamicObject();
    drum->setProperty("label", sample.label);
    drum->setProperty("loop", sample.loop);
    drum->setProperty("playing", isDrumPlaying(slot));
    return juce::var(drum);
}

juce::var PadsWorshipProcessor::remoteSnapshot() const
{
    auto* state = new juce::DynamicObject();
    state->setProperty("tone", parameterIndex("tone"));
    state->setProperty("drumGain", drumGainParameter->load());
    state->setProperty("armed", isDrumArmed());
    state->setProperty("bpm", hostBpm.load(std::memory_order_relaxed));
    juce::Array<juce::var> tones, families, layerStates, drums;
    for (const auto& tone : Catalog::getToneNames()) tones.add(tone);
    for (const auto& family : catalog.getFamilyNames()) families.add(family);
    for (int slot = 0; slot < 4; ++slot) layerStates.add(remoteLayerSnapshot(slot));
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot) drums.add(remoteDrumSnapshot(slot));
    state->setProperty("tones", juce::var(tones));
    state->setProperty("families", juce::var(families));
    state->setProperty("layers", juce::var(layerStates));
    state->setProperty("drums", juce::var(drums));
    return juce::var(state);
}

void PadsWorshipProcessor::enqueueRemoteCommand(const juce::var& command)
{
    const auto* object = command.getDynamicObject();
    if (object == nullptr)
        return;
    if (object->getProperty("cmd").toString() == "drum")
    {
        triggerDrum(static_cast<int>(object->getProperty("slot")));
        return;
    }
    std::scoped_lock guard(remoteMutex);
    if (remoteCommands.size() < 128)
        remoteCommands.push_back(command);
}

void PadsWorshipProcessor::dispatchRemoteCommands()
{
    std::vector<juce::var> commands;
    {
        std::scoped_lock guard(remoteMutex);
        commands.swap(remoteCommands);
    }
    for (const auto& command : commands)
        applyRemoteCommand(command);
}

void PadsWorshipProcessor::setRemoteParameter(const juce::String& id, float value)
{
    if (auto* parameter = parameters.getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void PadsWorshipProcessor::applyRemoteCommand(const juce::var& command)
{
    const auto* object = command.getDynamicObject();
    if (object == nullptr)
        return;
    const auto name = object->getProperty("cmd").toString();
    const auto slot = static_cast<int>(object->getProperty("slot"));
    const auto value = static_cast<float>(object->getProperty("value"));
    if (name == "stop") { stopAll(); return; }
    if (name == "arm") { setDrumArmed(value >= 0.5f); return; }
    if (name == "tone") { setRemoteParameter("tone", juce::jlimit(0.0f, 11.0f, value)); return; }
    if (name == "drumGain") { setRemoteParameter("drumGain", juce::jlimit(0.0f, 1.0f, value)); return; }
    if (slot < 0 || slot >= 4)
        return;
    const auto suffix = juce::String(slot + 1);
    if (name == "family") setRemoteParameter("family" + suffix,
        juce::jlimit(0.0f, static_cast<float>(catalog.getFamilyCount() - 1), value));
    if (name == "gain") setRemoteParameter("gain" + suffix, juce::jlimit(0.0f, 1.0f, value));
    if (name == "play") setRemoteParameter("play" + suffix, value >= 0.5f ? 1.0f : 0.0f);
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new pads::PadsWorshipProcessor();
}
