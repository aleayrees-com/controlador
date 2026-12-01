#include "DrumPlayback.h"

namespace pads
{
bool DrumVoice::loadShortSample(juce::AudioFormatReader& reader,
    juce::AudioBuffer<float>& decoded)
{
    // One-shots stay decoded so the audio callback never waits for disk read-ahead.
    if (reader.lengthInSamples <= 0 || reader.sampleRate <= 0
        || reader.lengthInSamples > reader.sampleRate * 15.0
        || reader.lengthInSamples > 4000000)
        return false;
    decoded.setSize(2, static_cast<int>(reader.lengthInSamples));
    if (!reader.read(&decoded, 0, decoded.getNumSamples(), 0, true, true))
        return false;
    return true;
}

bool DrumVoice::load(const juce::File& file, juce::TimeSliceThread& thread,
    double sampleRate, int blockSize, float bpm)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr)
        return false;
    juce::AudioBuffer<float> decoded;
    const auto inMemory = loadShortSample(*reader, decoded);
    const juce::ScopedLock guard(voiceLock);
    transport.setSource(nullptr);
    source.reset();
    sampleMemory.setSize(0, 0);
    const auto rate = reader->sampleRate;
    if (inMemory)
    {
        sampleMemory = std::move(decoded);
        source = std::make_unique<juce::MemoryAudioSource>(sampleMemory, false);
    }
    else
        source = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
    transport.setSource(source.get(), inMemory ? 0 : 32768,
        inMemory ? nullptr : &thread, rate, 2);
    transport.prepareToPlay(blockSize, sampleRate);
    tempo.prepare(sampleRate);
    originalBpm = bpm;
    sourceRate = rate;
    hostRate = sampleRate;
    oneShotPositions.fill(std::nullopt);
    silenced = false;
    loopActive = false;
    oneShotMode = false;
    return true;
}

void DrumVoice::startOneShot()
{
    for (auto& position : oneShotPositions)
        if (!position.has_value())
        {
            position = 0.0;
            return;
        }
    oneShotPositions[nextOneShot] = 0.0;
    nextOneShot = (nextOneShot + 1) % oneShotPositions.size();
}

DrumTriggerResult DrumVoice::trigger(bool loopEnabled)
{
    const juce::ScopedLock guard(voiceLock);
    if (source == nullptr)
        return DrumTriggerResult::unavailable;
    if (loopEnabled && loopActive && !silenced)
    {
        silenced = true;
        loopActive = false;
        return DrumTriggerResult::stopped;
    }
    if (!loopEnabled && sampleMemory.getNumSamples() > 0)
    {
        oneShotMode = true;
        loopActive = false;
        silenced = false;
        startOneShot();
        return DrumTriggerResult::started;
    }
    oneShotPositions.fill(std::nullopt);
    oneShotMode = false;
    source->setLooping(loopEnabled);
    tempo.reset();
    silenced = false;
    loopActive = loopEnabled;
    transport.setPosition(0.0);
    transport.start();
    return DrumTriggerResult::started;
}

void DrumVoice::mixOneShotFrame(juce::AudioBuffer<float>& output, int frame,
    double position, float gain) const
{
    const auto length = sampleMemory.getNumSamples();
    const auto index = static_cast<int>(position);
    const auto next = std::min(index + 1, length - 1);
    const auto blend = static_cast<float>(position - index);
    for (int channel = 0; channel < 2; ++channel)
    {
        const auto first = sampleMemory.getSample(channel, index);
        const auto last = sampleMemory.getSample(channel, next);
        output.addSample(channel, frame, (first + (last - first) * blend) * gain);
    }
}

void DrumVoice::renderOneShots(juce::AudioBuffer<float>& output, int samples,
    float gain, int startOffset)
{
    const auto length = sampleMemory.getNumSamples();
    const auto step = sourceRate / hostRate;
    for (auto& position : oneShotPositions)
    {
        if (!position.has_value())
            continue;
        for (int frame = startOffset; frame < samples && *position < length; ++frame)
        {
            mixOneShotFrame(output, frame, *position, gain);
            *position += step;
        }
        if (*position >= length)
            position.reset();
    }
}

void DrumVoice::renderChunk(juce::AudioBuffer<float>& output,
    int offset, int samples, float gain, double hostBpm)
{
    scratch.clear(0, samples);
    if (loopActive && originalBpm > 0 && hostBpm > 0 && tempo.available())
        tempo.render(transport, scratch, samples, hostBpm / originalBpm);
    else
        transport.getNextAudioBlock({ &scratch, 0, samples });
    for (int channel = 0; channel < 2; ++channel)
        output.addFrom(channel, offset, scratch, channel, 0, samples, gain);
}

void DrumVoice::render(juce::AudioBuffer<float>& output, int samples,
    float gain, double hostBpm, int startOffset)
{
    const juce::ScopedLock guard(voiceLock);
    if (source == nullptr || silenced)
        return;
    if (oneShotMode)
    {
        renderOneShots(output, samples, gain, startOffset);
        return;
    }
    if (!transport.isPlaying())
        return;
    for (int offset = startOffset; offset < samples; offset += scratch.getNumSamples())
        renderChunk(output, offset, std::min(samples - offset, scratch.getNumSamples()), gain,
            hostBpm);
}

void DrumVoice::setOriginalBpm(float bpm)
{
    const juce::ScopedLock guard(voiceLock);
    originalBpm = bpm;
}

bool DrumVoice::isPlaying() const
{
    const juce::ScopedLock guard(voiceLock);
    if (source == nullptr || silenced)
        return false;
    if (oneShotMode)
        return std::any_of(oneShotPositions.begin(), oneShotPositions.end(),
            [](const auto& position) { return position.has_value(); });
    return transport.isPlaying() && !transport.hasStreamFinished();
}

void DrumVoice::stop()
{
    const juce::ScopedLock guard(voiceLock);
    // Transport::stop waits for an audio callback; muting here keeps the UI responsive.
    silenced = true;
    loopActive = false;
    oneShotPositions.fill(std::nullopt);
}

void DrumVoice::clear()
{
    const juce::ScopedLock guard(voiceLock);
    transport.setSource(nullptr);
    source.reset();
    sampleMemory.setSize(0, 0);
    silenced = false;
    loopActive = false;
    oneShotMode = false;
    oneShotPositions.fill(std::nullopt);
}

void DrumVoice::prepare(double sampleRate, int blockSize)
{
    const juce::ScopedLock guard(voiceLock);
    if (source != nullptr)
        transport.prepareToPlay(blockSize, sampleRate);
    hostRate = sampleRate;
    tempo.prepare(sampleRate);
}

DrumPlayback::DrumPlayback()
{
    readerThread.startThread();
}

DrumPlayback::~DrumPlayback()
{
    for (auto& voice : voices)
        voice.clear();
    readerThread.stopThread(5000);
}

void DrumPlayback::prepare(double sampleRate, int blockSize)
{
    hostRate = sampleRate;
    hostBlock = blockSize;
    for (auto& voice : voices)
        voice.prepare(sampleRate, blockSize);
}

bool DrumPlayback::load(int slot, const juce::File& file, float originalBpm)
{
    if (slot < 0 || slot >= DrumSampleBank::slotCount)
        return false;
    return voices[static_cast<size_t>(slot)].load(file, readerThread, hostRate,
        hostBlock, originalBpm);
}

void DrumPlayback::setOriginalBpm(int slot, float bpm)
{
    if (slot >= 0 && slot < DrumSampleBank::slotCount)
        voices[static_cast<size_t>(slot)].setOriginalBpm(bpm);
}

DrumTriggerResult DrumPlayback::trigger(int slot, bool loopEnabled)
{
    if (slot < 0 || slot >= DrumSampleBank::slotCount)
        return DrumTriggerResult::unavailable;
    const auto index = static_cast<size_t>(slot);
    const auto result = voices[index].trigger(loopEnabled);
    if (result != DrumTriggerResult::unavailable)
        triggeredAt[index].store(result == DrumTriggerResult::started
            ? juce::Time::getMillisecondCounter() : 0);
    return result;
}

void DrumPlayback::render(juce::AudioBuffer<float>& output, int samples,
    float gain, double hostBpm,
    const std::array<int, DrumSampleBank::slotCount>& startOffsets)
{
    for (size_t slot = 0; slot < voices.size(); ++slot)
        voices[slot].render(output, samples, gain, hostBpm, startOffsets[slot]);
}

bool DrumPlayback::isPlaying(int slot) const
{
    if (slot < 0 || slot >= DrumSampleBank::slotCount)
        return false;
    const auto index = static_cast<size_t>(slot);
    const auto elapsed = juce::Time::getMillisecondCounter() - triggeredAt[index].load();
    return elapsed < 250 || voices[index].isPlaying();
}

void DrumPlayback::stopAll()
{
    for (auto& voice : voices)
        voice.stop();
    for (auto& triggerTime : triggeredAt)
        triggerTime.store(0);
}

void DrumPlayback::stop(int slot)
{
    if (slot < 0 || slot >= DrumSampleBank::slotCount)
        return;
    voices[static_cast<size_t>(slot)].stop();
    triggeredAt[static_cast<size_t>(slot)].store(0);
}

void DrumPlayback::clear(int slot)
{
    if (slot >= 0 && slot < DrumSampleBank::slotCount)
        voices[static_cast<size_t>(slot)].clear();
}
}
