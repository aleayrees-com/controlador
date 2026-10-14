#include "PluginProcessor.h"
#include "PluginEditor.h"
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
      parameters(*this, nullptr, "PadsState", createLayout(catalog))
{
    readerThread.startThread();
    for (int slot = 0; slot < 4; ++slot)
        gainParameters[static_cast<size_t>(slot)] =
            parameters.getRawParameterValue("gain" + juce::String(slot + 1));
    statusMessage = catalog.getFamilyCount() > 0
        ? juce::String(catalog.getFamilyCount()) + " tipos de pad carregados"
        : juce::String::fromUTF8("Biblioteca Pads não encontrada no pacote VST3");
    startTimerHz(20);
}

PadsWorshipProcessor::~PadsWorshipProcessor()
{
    stopTimer();
    loadPool.removeAllJobs(true, 5000);
    for (auto& layer : layers)
        layer.clear();
    readerThread.stopThread(5000);
}

const Catalog& PadsWorshipProcessor::getCatalog() const { return catalog; }
juce::TimeSliceThread& PadsWorshipProcessor::getReaderThread() { return readerThread; }
int PadsWorshipProcessor::getBlockSize() const { return blockSize.load(); }
double PadsWorshipProcessor::getHostRate() const { return hostRate.load(); }

juce::String PadsWorshipProcessor::getStatus() const
{
    std::scoped_lock guard(statusMutex);
    return statusMessage;
}

void PadsWorshipProcessor::reportLoadError(const juce::String& message)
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
    if (!prepared.load())
        return;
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

void PadsWorshipProcessor::stopAll()
{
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
}

bool PadsWorshipProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* PadsWorshipProcessor::createEditor()
{
    return new PadsWorshipEditor(*this);
}

void PadsWorshipProcessor::getStateInformation(juce::MemoryBlock& data)
{
    if (const auto xml = parameters.copyState().createXml())
        copyXmlToBinary(*xml, data);
}

void PadsWorshipProcessor::setStateInformation(const void* data, int size)
{
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr)
        return;
    parameters.replaceState(juce::ValueTree::fromXml(*xml));
    stopAll();
    for (auto& layer : layers)
        layer.clear();
    reloadNeeded.store(true);
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new pads::PadsWorshipProcessor();
}
