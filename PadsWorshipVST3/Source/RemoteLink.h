#pragma once
#include <JuceHeader.h>

namespace pads
{
class PadsWorshipProcessor;

/** Keeps network work off REAPER's audio thread; e.g. RemoteLink link(processor). */
class RemoteLink final : private juce::Thread
{
public:
    explicit RemoteLink(PadsWorshipProcessor& processor);
    ~RemoteLink() override;

private:
    PadsWorshipProcessor& processor;
    void run() override;
    void exchange(juce::StreamingSocket& socket);
    bool sendSnapshot(juce::StreamingSocket& socket);
    bool readCommands(juce::StreamingSocket& socket, juce::String& pending);
};
}
