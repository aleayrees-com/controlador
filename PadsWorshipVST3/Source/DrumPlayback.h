#pragma once
#include <JuceHeader.h>
#include "DrumSampleBank.h"
#include "DrumTempo.h"
#include <array>
#include <optional>

namespace pads
{
enum class DrumTriggerResult { unavailable, started, stopped };

class DrumVoice final
{
public:
    /** Opens a one-shot sound without decoding it on the audio thread; e.g. load(kick, thread, 44100, 512). */
    bool load(const juce::File& file, juce::TimeSliceThread& thread,
        double sampleRate, int blockSize, float originalBpm);
    /** Plays once or toggles a loop; e.g. trigger(true). */
    DrumTriggerResult trigger(bool loopEnabled);
    /** Adds this voice to a stereo output; e.g. render(buffer, 512). */
    void render(juce::AudioBuffer<float>& output, int samples, float gain,
        double hostBpm, int startOffset = 0);
    /** Sets the recorded loop tempo after a manual correction; e.g. setOriginalBpm(108). */
    void setOriginalBpm(float bpm);
    /** Reports whether a sample is sounding; e.g. isPlaying(). */
    bool isPlaying() const;
    /** Stops a one-shot voice; e.g. stop(). */
    void stop();
    /** Releases the loaded file; e.g. clear(). */
    void clear();
    /** Updates the transport for a host sample-rate change; e.g. prepare(48000, 512). */
    void prepare(double sampleRate, int blockSize);

private:
    mutable juce::CriticalSection voiceLock;
    juce::AudioBuffer<float> sampleMemory;
    std::unique_ptr<juce::PositionableAudioSource> source;
    juce::AudioTransportSource transport;
    juce::AudioBuffer<float> scratch { 2, 16384 };
    std::array<std::optional<double>, 32> oneShotPositions {};
    DrumTempo tempo;
    float originalBpm = 0.0f;
    double sourceRate = 44100.0;
    double hostRate = 44100.0;
    size_t nextOneShot = 0;
    bool silenced = false;
    bool loopActive = false;
    bool oneShotMode = false;
    void renderChunk(juce::AudioBuffer<float>& output, int offset,
        int samples, float gain, double hostBpm);
    void startOneShot();
    void mixOneShotFrame(juce::AudioBuffer<float>& output, int frame,
        double position, float gain) const;
    void renderOneShots(juce::AudioBuffer<float>& output, int samples,
        float gain, int startOffset);
    static bool loadShortSample(juce::AudioFormatReader& reader,
        juce::AudioBuffer<float>& decoded);
};

class DrumPlayback final
{
public:
    DrumPlayback();
    ~DrumPlayback();
    /** Prepares every one-shot voice for the host; e.g. prepare(44100, 512). */
    void prepare(double sampleRate, int blockSize);
    /** Loads one selected sample; e.g. load(0, kick). */
    bool load(int slot, const juce::File& file, float originalBpm = 0.0f);
    /** Updates one loaded loop's reference tempo; e.g. setOriginalBpm(5, 108). */
    void setOriginalBpm(int slot, float bpm);
    /** Starts a one-shot or toggles a loop; e.g. trigger(0, true). */
    DrumTriggerResult trigger(int slot, bool loopEnabled);
    /** Mixes the drums with the continuous pads; e.g. render(buffer, 512). */
    void render(juce::AudioBuffer<float>& output, int samples, float gain,
        double hostBpm = 0.0,
        const std::array<int, DrumSampleBank::slotCount>& startOffsets = {});
    /** Indicates the visual lit state; e.g. isPlaying(0). */
    bool isPlaying(int slot) const;
    /** Stops every drum when the global stop control is pressed; e.g. stopAll(). */
    void stopAll();
    /** Stops one block after its repeat mode changes; e.g. stop(0). */
    void stop(int slot);
    /** Clears a removed assignment; e.g. clear(0). */
    void clear(int slot);

private:
    juce::TimeSliceThread readerThread { "Drum sample buffer" };
    std::array<DrumVoice, DrumSampleBank::slotCount> voices;
    double hostRate = 44100;
    int hostBlock = 512;
    std::array<std::atomic<uint32_t>, DrumSampleBank::slotCount> triggeredAt {};
};
}
