#include "DrumSampleBank.h"
#include "DrumTempo.h"
#include "LoopTiming.h"
#include <cmath>

namespace pads
{
DrumSampleBank::DrumSampleBank(juce::File directory) : folder(std::move(directory))
{
    folder.createDirectory();
    loadLocalKit();
}

juce::File DrumSampleBank::localKitFile() const
{
    return folder.getChildFile("DrumKit.xml");
}

void DrumSampleBank::loadLocalKit()
{
    const auto file = localKitFile();
    if (!file.existsAsFile())
        return;
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("DrumKit"))
        return;
    restoreState(juce::ValueTree::fromXml(*xml));
    localKitLoaded = true;
    upgradeLoopTempos();
}

bool DrumSampleBank::saveLocalKit(juce::String& error)
{
    const auto xml = saveState().createXml();
    const auto file = localKitFile();
    if (xml != nullptr && file.replaceWithText(xml->toString()))
    {
        localKitLoaded = true;
        return true;
    }
    error = "Falha ao salvar " + file.getFullPathName() + "; esperado XML gravável.";
    return false;
}

bool DrumSampleBank::updateSample(int slot, DrumSample next, juce::String& error)
{
    const auto previous = sample(slot);
    {
        const juce::ScopedLock guard(sampleLock);
        samples[static_cast<size_t>(slot)] = std::move(next);
    }
    if (saveLocalKit(error))
        return true;
    const juce::ScopedLock guard(sampleLock);
    samples[static_cast<size_t>(slot)] = previous;
    return false;
}

bool DrumSampleBank::validName(const juce::String& fileName)
{
    return fileName.isNotEmpty() && fileName == juce::File(fileName).getFileName()
        && !fileName.contains("..") && !fileName.containsChar('/')
        && !fileName.containsChar('\\');
}

bool DrumSampleBank::assign(int slot, const juce::File& source, juce::String& error)
{
    if (slot < 0 || slot >= slotCount || !source.existsAsFile())
    {
        error = "Amostra inválida: " + source.getFullPathName() + "; esperado arquivo de áudio.";
        return false;
    }
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(source));
    if (reader == nullptr)
    {
        error = "Formato inválido: " + source.getFullPathName() + "; esperado WAV ou MP3.";
        return false;
    }
    const auto name = juce::Uuid().toString() + source.getFileExtension().toLowerCase();
    if (!source.copyFileTo(folder.getChildFile(name)))
    {
        error = "Falha ao importar: " + source.getFullPathName() + "; esperado arquivo legível.";
        return false;
    }
    const auto previous = sample(slot);
    DrumSample selected { name, source.getFileNameWithoutExtension(), previous.loop };
    if (selected.loop)
        selected = withLoopTiming(selected, folder.getChildFile(name));
    return updateSample(slot, selected, error);
}

DrumSample DrumSampleBank::sample(int slot) const
{
    const juce::ScopedLock guard(sampleLock);
    return slot >= 0 && slot < slotCount ? samples[static_cast<size_t>(slot)] : DrumSample {};
}

bool DrumSampleBank::setLoop(int slot, bool enabled, juce::String& error)
{
    if (slot < 0 || slot >= slotCount)
        return false;
    auto selected = sample(slot);
    selected.loop = enabled;
    if (enabled && fileFor(slot).existsAsFile())
        selected = withLoopTiming(selected, fileFor(slot));
    return updateSample(slot, selected, error);
}

bool DrumSampleBank::setOriginalBpm(int slot, float bpm, juce::String& error)
{
    if (slot < 0 || slot >= slotCount || !std::isfinite(bpm) || bpm < 40 || bpm > 240)
    {
        error = "BPM inválido: " + juce::String(bpm) + "; esperado 40 a 240.";
        return false;
    }
    auto selected = sample(slot);
    selected.originalBpm = bpm;
    selected.bpmManual = true;
    selected = withLoopTiming(selected, fileFor(slot));
    return updateSample(slot, selected, error);
}

DrumSample DrumSampleBank::withLoopTiming(DrumSample selected,
    const juce::File& file) const
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0)
        return selected;
    const auto seconds = reader->lengthInSamples / reader->sampleRate;
    auto timing = inspectLoopTiming(selected.label, seconds,
        selected.bpmManual ? selected.originalBpm : 0);
    if (timing.namedTempo && !selected.bpmManual && timing.completeBars)
        selected.originalBpm = timing.bpm;
    else if (!timing.namedTempo && selected.originalBpm <= 0)
        selected.originalBpm = estimateBpm(file);
    timing = inspectLoopTiming(selected.label, seconds, selected.originalBpm);
    selected.beatsPerBar = timing.beatsPerBar;
    selected.cycleBars = timing.completeBars ? timing.bars : 0;
    selected.needsTimingReview = timing.namedTempo && !timing.completeBars;
    if (selected.needsTimingReview && !selected.bpmManual)
        selected.originalBpm = 0;
    return selected;
}

float DrumSampleBank::estimateBpm(const juce::File& file) const
{
    DrumTempo tempo;
    const auto detected = tempo.detectBpm(file);
    if (detected >= 40 && detected <= 240)
        return detected;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0)
        return 0;
    const auto seconds = reader->lengthInSamples / reader->sampleRate;
    if (seconds <= 0)
        return 0;
    float closest = 0;
    for (int beats = 1; beats <= 32; beats *= 2)
    {
        const auto bpm = static_cast<float>(beats * 60.0 / seconds);
        if (bpm >= 40 && bpm <= 240
            && (closest == 0 || std::abs(bpm - 120) < std::abs(closest - 120)))
            closest = bpm;
    }
    return closest;
}

void DrumSampleBank::upgradeLoopTempos()
{
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto selected = sample(slot);
        if (selected.loop && fileFor(slot).existsAsFile())
        {
            juce::String error;
            updateSample(slot, withLoopTiming(selected, fileFor(slot)), error);
        }
    }
}

bool DrumSampleBank::clear(int slot, juce::String& error)
{
    if (slot < 0 || slot >= slotCount)
        return false;
    return updateSample(slot, {}, error);
}

juce::File DrumSampleBank::fileFor(int slot) const
{
    const auto selected = sample(slot);
    return validName(selected.fileName) ? folder.getChildFile(selected.fileName) : juce::File();
}

juce::ValueTree DrumSampleBank::saveState() const
{
    juce::ValueTree state("DrumKit");
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto selected = sample(slot);
        juce::ValueTree child("Sample");
        child.setProperty("slot", slot, nullptr);
        child.setProperty("file", selected.fileName, nullptr);
        child.setProperty("label", selected.label, nullptr);
        child.setProperty("loop", selected.loop, nullptr);
        child.setProperty("originalBpm", selected.originalBpm, nullptr);
        child.setProperty("beatsPerBar", selected.beatsPerBar, nullptr);
        child.setProperty("cycleBars", selected.cycleBars, nullptr);
        child.setProperty("needsTimingReview", selected.needsTimingReview, nullptr);
        child.setProperty("bpmManual", selected.bpmManual, nullptr);
        state.addChild(child, -1, nullptr);
    }
    return state;
}

void DrumSampleBank::restoreState(const juce::ValueTree& saved)
{
    const juce::ScopedLock guard(sampleLock);
    samples.fill({});
    for (const auto child : saved)
    {
        const int slot = child.getProperty("slot", -1);
        const auto fileName = child.getProperty("file").toString();
        if (slot < 0 || slot >= slotCount)
            continue;
        auto& selected = samples[static_cast<size_t>(slot)];
        selected.loop = static_cast<bool>(child.getProperty("loop", false));
        selected.originalBpm = static_cast<float>(child.getProperty("originalBpm", 0.0f));
        selected.beatsPerBar = static_cast<int>(child.getProperty("beatsPerBar", 4));
        selected.cycleBars = static_cast<int>(child.getProperty("cycleBars", 0));
        selected.needsTimingReview = static_cast<bool>(child.getProperty("needsTimingReview", false));
        selected.bpmManual = static_cast<bool>(child.getProperty("bpmManual", false));
        if (!validName(fileName) || !folder.getChildFile(fileName).existsAsFile())
            continue;
        selected.fileName = fileName;
        selected.label = child.getProperty("label").toString();
    }
}

bool DrumSampleBank::restoreProjectState(const juce::ValueTree& saved,
    juce::String& error)
{
    if (localKitLoaded || !saved.isValid())
        return true;
    restoreState(saved);
    if (!saveLocalKit(error))
        return false;
    upgradeLoopTempos();
    return true;
}

bool DrumSampleBank::exportKit(const juce::File& zip, juce::String& error) const
{
    const auto xml = saveState().createXml()->toString();
    juce::ZipFile::Builder builder;
    builder.addEntry(new juce::MemoryInputStream(xml.toRawUTF8(),
        static_cast<size_t>(xml.getNumBytesAsUTF8()), true), 9, "kit.xml", juce::Time::getCurrentTime());
    for (int slot = 0; slot < slotCount; ++slot)
    {
        const auto selected = sample(slot);
        if (validName(selected.fileName))
            builder.addFile(fileFor(slot), 5, "samples/" + selected.fileName);
    }
    zip.deleteFile();
    auto stream = zip.createOutputStream();
    if (stream != nullptr && builder.writeToStream(*stream, nullptr))
        return true;
    error = "Falha ao exportar " + zip.getFullPathName() + "; esperado ZIP gravável.";
    return false;
}

bool DrumSampleBank::extractSample(juce::ZipFile& archive,
    const juce::String& fileName, juce::String& error) const
{
    const auto index = archive.getIndexOfFileName("samples/" + fileName);
    if (index < 0)
    {
        error = "Amostra ausente no kit: " + fileName + "; esperado samples/" + fileName;
        return false;
    }
    auto input = std::unique_ptr<juce::InputStream>(archive.createStreamForEntry(index));
    auto output = folder.getChildFile(fileName).createOutputStream();
    const auto expected = archive.getEntry(index)->uncompressedSize;
    if (input != nullptr && output != nullptr
        && output->writeFromInputStream(*input, -1) == expected)
        return true;
    error = "Falha ao extrair " + fileName + "; esperado arquivo gravável.";
    return false;
}

juce::ValueTree DrumSampleBank::readManifest(juce::ZipFile& archive,
    const juce::File& zip, juce::String& error) const
{
    const auto manifestIndex = archive.getIndexOfFileName("kit.xml");
    if (manifestIndex < 0)
    {
        error = "Kit inválido: " + zip.getFullPathName() + "; esperado kit.xml.";
        return {};
    }
    auto stream = std::unique_ptr<juce::InputStream>(archive.createStreamForEntry(manifestIndex));
    auto xml = stream != nullptr ? juce::XmlDocument::parse(stream->readEntireStreamAsString()) : nullptr;
    if (xml == nullptr || !xml->hasTagName("DrumKit"))
    {
        error = "Kit inválido: " + zip.getFullPathName() + "; esperado DrumKit XML.";
        return {};
    }
    return juce::ValueTree::fromXml(*xml);
}

bool DrumSampleBank::validateManifest(const juce::ValueTree& state,
    const juce::ZipFile& archive, juce::String& error) const
{
    if (state.getNumChildren() > slotCount)
    {
        error = "Kit inválido: " + juce::String(state.getNumChildren())
            + " sons; esperado no máximo 12.";
        return false;
    }
    std::array<bool, slotCount> seen {};
    for (const auto child : state)
    {
        const int slot = child.getProperty("slot", -1);
        const auto fileName = child.getProperty("file").toString();
        const auto hasFile = fileName.isNotEmpty();
        if (!child.hasType("Sample") || slot < 0 || slot >= slotCount
            || seen[static_cast<size_t>(slot)]
            || (hasFile && (!validName(fileName)
                || archive.getIndexOfFileName("samples/" + fileName) < 0)))
        {
            error = "Kit inválido: " + fileName + "; esperado slot 0-11 e samples/arquivo.";
            return false;
        }
        seen[static_cast<size_t>(slot)] = true;
    }
    return true;
}

bool DrumSampleBank::importKit(const juce::File& zip, juce::String& error)
{
    juce::ZipFile archive(zip);
    const auto state = readManifest(archive, zip, error);
    if (!state.isValid() || !validateManifest(state, archive, error))
        return false;
    for (const auto child : state)
    {
        const auto fileName = child.getProperty("file").toString();
        if (fileName.isNotEmpty() && !extractSample(archive, fileName, error))
            return false;
    }
    const auto previous = saveState();
    restoreState(state);
    if (saveLocalKit(error))
        return true;
    restoreState(previous);
    return false;
}
}
