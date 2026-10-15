#include "LoopTiming.h"
#include <cmath>
#include <regex>

namespace pads
{
LoopTiming inspectLoopTiming(const juce::String& name, double seconds, float manualBpm)
{
    LoopTiming timing;
    const auto title = name.toStdString();
    timing.beatsPerBar = name.containsIgnoreCase("6POR8")
        || name.containsIgnoreCase("6/8") ? 3 : 4;
    const std::regex token(R"((\d{2,3})\s*BPM)", std::regex::icase);
    for (auto match = std::sregex_iterator(title.begin(), title.end(), token);
         match != std::sregex_iterator(); ++match)
    {
        timing.bpm = static_cast<float>(std::stof((*match)[1].str()));
        timing.namedTempo = true;
    }
    if (manualBpm > 0)
        timing.bpm = manualBpm;
    if (timing.bpm < 40 || timing.bpm > 240 || seconds <= 0)
        return timing;
    const auto measuredBars = seconds * timing.bpm / (60.0 * timing.beatsPerBar);
    timing.bars = static_cast<int>(std::lround(measuredBars));
    const auto errorBeats = std::abs(measuredBars - timing.bars) * timing.beatsPerBar;
    timing.completeBars = timing.bars > 0 && errorBeats <= 0.12;
    return timing;
}

int samplesToNextBar(double ppq, double lastBarPpq, double bpm, double sampleRate,
    int blockSamples, int beatsPerBar)
{
    if (!std::isfinite(ppq) || !std::isfinite(lastBarPpq)
        || bpm <= 0 || sampleRate <= 0
        || blockSamples <= 0 || beatsPerBar <= 0)
        return -1;
    const auto phase = std::fmod(std::fmod(ppq - lastBarPpq, beatsPerBar) + beatsPerBar,
        static_cast<double>(beatsPerBar));
    const auto beats = phase < 1.0e-7 ? 0.0 : beatsPerBar - phase;
    const auto samples = static_cast<int>(std::lround(beats * 60.0 * sampleRate / bpm));
    return samples < blockSamples ? samples : -1;
}
}
