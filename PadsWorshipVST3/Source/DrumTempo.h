#pragma once
#include <JuceHeader.h>
#include <memory>
#include <vector>

namespace pads
{
class DrumTempo final
{
public:
    DrumTempo();
    ~DrumTempo();
    /** Reports whether pitch-preserving processing is available; e.g. tempo.available(). */
    bool available() const;
    /** Estimates a rhythmic sample's original tempo; e.g. tempo.detectBpm(loopFile). */
    float detectBpm(const juce::File& file) const;
    /** Initializes stereo time stretching for a host rate; e.g. tempo.prepare(44100). */
    void prepare(double sampleRate);
    /** Discards the previous trigger's buffered audio; e.g. tempo.reset(). */
    void reset();
    /** Pulls audio at the host tempo without changing pitch; e.g. tempo.render(source, out, 512, 1.2). */
    void render(juce::AudioTransportSource& source, juce::AudioBuffer<float>& output,
        int samples, double ratio);

private:
    struct Api;
    std::unique_ptr<Api> api;
    void* processor = nullptr;
    juce::AudioBuffer<float> input { 2, 4096 };
    std::vector<float> interleavedInput = std::vector<float>(8192);
    std::vector<float> interleavedOutput = std::vector<float>(32768);
    void feed(juce::AudioTransportSource& source);
};
}
