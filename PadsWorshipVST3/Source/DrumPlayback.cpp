#include "DrumPlayback.h"

namespace pads
{
bool DrumVoice::load(const juce::File& file, juce::TimeSliceThread& thread,
    double sampleRate, int blockSize, float bpm)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto* reader = formats.createReaderFor(file);
    if (reader == nullptr)
        return false;
    const juce::ScopedLock guard(voiceLock);
    transport.setSource(nullptr);
    source = std::make_unique<juce::AudioFormatReaderSource>(reader, true);
    transport.setSource(source.get(), 32768, &thread, reader->sampleRate, 2);
    transport.prepareToPlay(blockSize, sampleRate);
    tempo.prepare(sampleRate);
    originalBpm = bpm;
    silenced = false;
    loopActive = false;
    return true;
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
    source->setLooping(loopEnabled);
    tempo.reset();
    silenced = false;
    loopActive = loopEnabled;
    transport.setPosition(0.0);
    transport.start();
    return DrumTriggerResult::started;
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
    float gain, double hostBpm)
{
    const juce::ScopedLock guard(voiceLock);
    if (source == nullptr || silenced || !transport.isPlaying())
        return;
    for (int offset = 0; offset < samples; offset += scratch.getNumSamples())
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
    return source != nullptr && !silenced && transport.isPlaying()
        && !transport.hasStreamFinished();
}

void DrumVoice::stop()
{
    const juce::ScopedLock guard(voiceLock);
    // Transport::stop waits for an audio callback; muting here keeps the UI responsive.
    silenced = true;
    loopActive = false;
}

void DrumVoice::clear()
{
    const juce::ScopedLock guard(voiceLock);
    transport.setSource(nullptr);
    source.reset();
    silenced = false;
    loopActive = false;
}

void DrumVoice::prepare(double sampleRate, int blockSize)
{
    const juce::ScopedLock guard(voiceLock);
    if (source != nullptr)
        transport.prepareToPlay(blockSize, sampleRate);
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
    float gain, double hostBpm)
{
    for (auto& voice : voices)
        voice.render(output, samples, gain, hostBpm);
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
