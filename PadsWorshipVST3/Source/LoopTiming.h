#pragma once
#include <JuceHeader.h>

namespace pads
{
struct LoopTiming
{
    float bpm = 0.0f;
    int beatsPerBar = 4;
    int bars = 0;
    bool namedTempo = false;
    bool completeBars = false;
};

struct HostLoopClock
{
    double bpm = 0;
    double ppq = 0;
    double lastBarPpq = 0;
    int beatsPerBar = 0;
    bool playing = false;
};

/** Reads the tempo and meter named by a loop; e.g. inspectLoopTiming("SHAKER 110BPM", 4.364). */
LoopTiming inspectLoopTiming(const juce::String& name, double seconds, float manualBpm = 0);
/** Locates the next host bar in an audio block; e.g. samplesToNextBar(7.5, 4, 120, 44100, 512, 4). */
int samplesToNextBar(double ppq, double lastBarPpq, double bpm, double sampleRate,
    int blockSamples, int beatsPerBar);
}
