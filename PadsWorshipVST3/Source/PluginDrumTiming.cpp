#include "PluginProcessor.h"

namespace pads
{
bool PadsWorshipProcessor::canAlignLoop(const DrumSample& sample,
    const HostLoopClock& clock) const
{
    return sample.loop && sample.cycleBars > 0 && clock.playing
        && clock.beatsPerBar == sample.beatsPerBar && clock.bpm > 0;
}

void PadsWorshipProcessor::queueLoopLaunch(int slot, uint32_t presses)
{
    auto& pending = pendingLoopLaunch[static_cast<size_t>(slot)];
    for (uint32_t press = 0; press < presses; ++press)
    {
        if (pending.exchange(false))
            continue;
        if (drumPlayback.isPlaying(slot))
            drumPlayback.stop(slot);
        else
            pending.store(true);
    }
}

void PadsWorshipProcessor::launchPendingLoops(const HostLoopClock& clock,
    int blockSamples, std::array<int, DrumSampleBank::slotCount>& offsets)
{
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot)
    {
        auto& pending = pendingLoopLaunch[static_cast<size_t>(slot)];
        if (!pending.load())
            continue;
        const auto sample = drumBank.sample(slot);
        const auto aligned = canAlignLoop(sample, clock);
        const auto offset = aligned ? samplesToNextBar(clock.ppq, clock.lastBarPpq,
            clock.bpm, getHostRate(), blockSamples, clock.beatsPerBar) : 0;
        if (offset < 0)
            continue;
        pending.store(false);
        offsets[static_cast<size_t>(slot)] = offset;
        drumPlayback.trigger(slot, true);
    }
}

std::array<int, DrumSampleBank::slotCount> PadsWorshipProcessor::dispatchDrumTriggers(
    const HostLoopClock& clock, int blockSamples)
{
    std::array<int, DrumSampleBank::slotCount> offsets {};
    for (int slot = 0; slot < DrumSampleBank::slotCount; ++slot)
    {
        const auto count = pendingDrumTriggers[static_cast<size_t>(slot)].exchange(0);
        if (!isDrumArmed() || count == 0)
            continue;
        const auto sample = drumBank.sample(slot);
        if (canAlignLoop(sample, clock))
        {
            queueLoopLaunch(slot, count);
            continue;
        }
        for (uint32_t press = 0; press < count; ++press)
            drumPlayback.trigger(slot, sample.loop);
    }
    launchPendingLoops(clock, blockSamples, offsets);
    return offsets;
}

HostLoopClock PadsWorshipProcessor::currentHostClock() const
{
    if (auto* playhead = getPlayHead())
        if (const auto position = playhead->getPosition())
        {
            HostLoopClock clock;
            clock.bpm = position->getBpm().orFallback(0.0);
            clock.ppq = position->getPpqPosition().orFallback(0.0);
            clock.lastBarPpq = position->getPpqPositionOfLastBarStart().orFallback(0.0);
            if (const auto meter = position->getTimeSignature())
                clock.beatsPerBar = meter->numerator * 4 / meter->denominator;
            clock.playing = position->getIsPlaying()
                && position->getPpqPosition().hasValue()
                && position->getPpqPositionOfLastBarStart().hasValue();
            return clock;
        }
    return {};
}

}
