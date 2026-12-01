#include "RemoteLink.h"
#include "PluginProcessor.h"

namespace pads
{
RemoteLink::RemoteLink(PadsWorshipProcessor& owner)
    : Thread("Pads remote bridge"), processor(owner)
{
    startThread();
}

RemoteLink::~RemoteLink()
{
    signalThreadShouldExit();
    stopThread(2000);
}

void RemoteLink::run()
{
    while (!threadShouldExit())
    {
        juce::StreamingSocket socket;
        if (socket.connect("127.0.0.1", 8766, 250))
            exchange(socket);
        socket.close();
        wait(500);
    }
}

void RemoteLink::exchange(juce::StreamingSocket& socket)
{
    juce::String pending;
    auto lastSnapshot = uint32_t {};
    while (!threadShouldExit() && socket.isConnected())
    {
        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastSnapshot >= 150)
        {
            if (!sendSnapshot(socket))
                return;
            lastSnapshot = now;
        }
        if (!readCommands(socket, pending))
            return;
    }
}

bool RemoteLink::sendSnapshot(juce::StreamingSocket& socket)
{
    const auto line = juce::JSON::toString(processor.remoteSnapshot(), true) + "\n";
    if (socket.waitUntilReady(false, 100) <= 0)
        return false;
    const auto bytes = static_cast<int>(line.getNumBytesAsUTF8());
    return socket.write(line.toRawUTF8(), bytes) == bytes;
}

bool RemoteLink::readCommands(juce::StreamingSocket& socket, juce::String& pending)
{
    const auto ready = socket.waitUntilReady(true, 30);
    if (ready < 0)
        return false;
    if (ready == 0)
        return true;
    char bytes[1024] {};
    const auto count = socket.read(bytes, sizeof(bytes), false);
    if (count <= 0)
        return false;
    pending += juce::String::fromUTF8(bytes, count);
    if (pending.getNumBytesAsUTF8() > 4096)
        return false;
    while (pending.containsChar('\n'))
    {
        const auto line = pending.upToFirstOccurrenceOf("\n", false, false);
        pending = pending.fromFirstOccurrenceOf("\n", false, false);
        processor.enqueueRemoteCommand(juce::JSON::parse(line));
    }
    return true;
}
}
