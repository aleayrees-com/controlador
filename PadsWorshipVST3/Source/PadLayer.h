#pragma once
#include <JuceHeader.h>
#include <memory>
#include <mutex>
#include <vector>

namespace pads
{
class IntroLoopSource final : public juce::PositionableAudioSource
{
public:
    explicit IntroLoopSource(juce::AudioFormatReader* reader);
    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override;
    void setNextReadPosition(juce::int64 position) override;
    juce::int64 getNextReadPosition() const override;
    juce::int64 getTotalLength() const override;
    bool isLooping() const override;

private:
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    juce::int64 totalSamples;
    juce::int64 loopStart;
    juce::int64 virtualPosition = 0;
};

class PlaybackVoice final
{
public:
    PlaybackVoice(juce::File file, juce::TimeSliceThread& readerThread,
        int blockSize, double hostRate, bool skipIntro);
    ~PlaybackVoice();
    void render(juce::AudioBuffer<float>& output, int samples, float layerGain);
    void restart();
    void setGain(float value);
    void rampTo(float value, int frames);
    float getGain() const;
    bool isSilent() const;

private:
    std::unique_ptr<IntroLoopSource> source;
    juce::AudioTransportSource transport;
    juce::AudioBuffer<float> scratch;
    float gain = 0;
    float startGain = 0;
    float targetGain = 0;
    int fadeFrames = 0;
    int fadePosition = 0;
    float advanceGain();
    void renderChunk(juce::AudioBuffer<float>& output, int offset, int samples, float layerGain);
};

class Layer final
{
public:
    void install(std::unique_ptr<PlaybackVoice> voice, double fadeSeconds, double sampleRate);
    void start();
    void stop(double sampleRate);
    void render(juce::AudioBuffer<float>& output, int samples, float volume);
    void clear();
    bool isAudible();

private:
    std::mutex voiceMutex;
    std::vector<std::unique_ptr<PlaybackVoice>> voices;
    bool desiredPlaying = false;
    bool audible = false;
    bool stopping = false;
    void pruneSilent(std::vector<std::unique_ptr<PlaybackVoice>>& retired);
};
}
