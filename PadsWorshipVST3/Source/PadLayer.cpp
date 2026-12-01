#include "PadLayer.h"
#include <algorithm>
#include <stdexcept>

namespace pads
{
IntroLoopSource::IntroLoopSource(juce::AudioFormatReader* reader)
    : source(std::make_unique<juce::AudioFormatReaderSource>(reader, true)),
      totalSamples(reader->lengthInSamples),
      loopStart(std::min<juce::int64>(static_cast<juce::int64>(reader->sampleRate * 10),
          std::max<juce::int64>(0, totalSamples - 1)))
{
}

void IntroLoopSource::prepareToPlay(int blockSize, double rate)
{
    source->prepareToPlay(blockSize, rate);
}

void IntroLoopSource::releaseResources() { source->releaseResources(); }

void IntroLoopSource::getNextAudioBlock(const juce::AudioSourceChannelInfo& info)
{
    int written = 0;
    while (written < info.numSamples)
    {
        if (source->getNextReadPosition() >= totalSamples)
            source->setNextReadPosition(loopStart);
        const auto available = totalSamples - source->getNextReadPosition();
        const auto count = static_cast<int>(std::min<juce::int64>(info.numSamples - written, available));
        if (count <= 0)
            break;
        source->getNextAudioBlock({ info.buffer, info.startSample + written, count });
        written += count;
        virtualPosition += count;
    }
    if (written < info.numSamples)
        info.buffer->clear(info.startSample + written, info.numSamples - written);
}

void IntroLoopSource::setNextReadPosition(juce::int64 position)
{
    virtualPosition = std::max<juce::int64>(0, position);
    // JUCE read-ahead requests absolute positions after EOF; map them into the loop tail.
    const auto cycle = std::max<juce::int64>(1, totalSamples - loopStart);
    const auto mapped = virtualPosition < totalSamples ? virtualPosition
        : loopStart + (virtualPosition - totalSamples) % cycle;
    source->setNextReadPosition(mapped);
}

juce::int64 IntroLoopSource::getNextReadPosition() const { return virtualPosition; }
juce::int64 IntroLoopSource::getTotalLength() const { return totalSamples; }
bool IntroLoopSource::isLooping() const { return true; }

PlaybackVoice::PlaybackVoice(juce::File file, juce::TimeSliceThread& readerThread,
    int blockSize, double hostRate, bool skipIntro)
    : scratch(2, std::max(16384, blockSize))
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto* reader = formats.createReaderFor(file);
    if (reader == nullptr)
        throw std::runtime_error("MP3 indisponivel: " + file.getFullPathName().toStdString());
    const auto sourceRate = reader->sampleRate;
    source = std::make_unique<IntroLoopSource>(reader);
    transport.setSource(source.get(), std::max(16384, static_cast<int>(hostRate * 4)),
        &readerThread, sourceRate, 2);
    transport.prepareToPlay(blockSize, hostRate);
    transport.setPosition(skipIntro ? 10.0 : 0.0);
    transport.start();
    juce::Thread::sleep(80); // O primeiro bloco deve estar no buffer antes do crossfade.
}

PlaybackVoice::~PlaybackVoice()
{
    transport.stop();
    transport.setSource(nullptr);
    transport.releaseResources();
}

void PlaybackVoice::restart()
{
    transport.setPosition(0);
    transport.start();
}

void PlaybackVoice::setGain(float value)
{
    gain = value;
    startGain = value;
    targetGain = value;
    fadeFrames = 0;
    fadePosition = 0;
}

void PlaybackVoice::rampTo(float value, int frames)
{
    startGain = gain;
    targetGain = value;
    fadeFrames = std::max(1, frames);
    fadePosition = 0;
}

float PlaybackVoice::advanceGain()
{
    if (fadePosition >= fadeFrames)
        return gain;
    gain = startGain + (targetGain - startGain) *
        static_cast<float>(++fadePosition) / static_cast<float>(fadeFrames);
    return gain;
}

float PlaybackVoice::getGain() const { return gain; }
bool PlaybackVoice::isSilent() const { return targetGain == 0 && gain <= 0; }

void PlaybackVoice::render(juce::AudioBuffer<float>& output, int samples, float layerGain)
{
    for (int offset = 0; offset < samples; offset += scratch.getNumSamples())
        renderChunk(output, offset, std::min(samples - offset, scratch.getNumSamples()), layerGain);
}

void PlaybackVoice::renderChunk(juce::AudioBuffer<float>& output,
    int offset, int samples, float layerGain)
{
    scratch.clear();
    transport.getNextAudioBlock({ &scratch, 0, samples });
    auto* leftOut = output.getWritePointer(0) + offset;
    auto* rightOut = output.getWritePointer(1) + offset;
    const auto* leftIn = scratch.getReadPointer(0);
    const auto* rightIn = scratch.getReadPointer(1);
    for (int frame = 0; frame < samples; ++frame)
    {
        const auto amplitude = advanceGain() * layerGain;
        leftOut[frame] += leftIn[frame] * amplitude;
        rightOut[frame] += rightIn[frame] * amplitude;
    }
}

void Layer::pruneSilent(std::vector<std::unique_ptr<PlaybackVoice>>& retired)
{
    for (auto current = voices.begin(); current != voices.end();)
    {
        if (!(*current)->isSilent())
        {
            ++current;
            continue;
        }
        retired.push_back(std::move(*current));
        current = voices.erase(current);
    }
    while (voices.size() >= 6)
    {
        const auto quietest = std::min_element(voices.begin(), voices.end(),
            [](const auto& a, const auto& b) { return a->getGain() < b->getGain(); });
        retired.push_back(std::move(*quietest));
        voices.erase(quietest);
    }
}

void Layer::install(std::unique_ptr<PlaybackVoice> voice, double seconds, double rate)
{
    std::vector<std::unique_ptr<PlaybackVoice>> retired;
    {
        std::scoped_lock guard(voiceMutex);
        pruneSilent(retired);
        if (desiredPlaying && audible && !stopping)
        {
            const auto frames = std::max(1, static_cast<int>(seconds * rate));
            for (auto& existing : voices)
                existing->rampTo(0, frames);
            voice->setGain(0);
            voice->rampTo(1, frames);
        }
        else if (desiredPlaying && !stopping)
        {
            voice->setGain(1);
            audible = true;
        }
        else
            voice->setGain(0);
        voices.push_back(std::move(voice));
    }
}

void Layer::start()
{
    std::scoped_lock guard(voiceMutex);
    const auto resumingFade = stopping && audible;
    desiredPlaying = true;
    stopping = false;
    if (voices.empty())
        return;
    auto* latest = voices.back().get();
    if (!resumingFade)
        latest->restart();
    for (auto& voice : voices)
        voice->rampTo(voice.get() == latest ? 1.0f : 0.0f, 4800);
    audible = true;
}

void Layer::stop(double sampleRate)
{
    std::scoped_lock guard(voiceMutex);
    desiredPlaying = false;
    if (!audible)
        return;
    stopping = true;
    for (auto& voice : voices)
        voice->rampTo(0, static_cast<int>(sampleRate * 3));
}

void Layer::render(juce::AudioBuffer<float>& output, int samples, float volume)
{
    std::scoped_lock guard(voiceMutex);
    if (!audible)
        return;
    for (auto& voice : voices)
        voice->render(output, samples, volume);
    if (stopping && std::all_of(voices.begin(), voices.end(),
        [](const auto& voice) { return voice->isSilent(); }))
    {
        audible = false;
        stopping = false;
    }
}

void Layer::clear()
{
    std::vector<std::unique_ptr<PlaybackVoice>> retired;
    {
        std::scoped_lock guard(voiceMutex);
        voices.swap(retired);
        desiredPlaying = false;
        audible = false;
        stopping = false;
    }
}

bool Layer::isAudible()
{
    std::scoped_lock guard(voiceMutex);
    return audible;
}
}
