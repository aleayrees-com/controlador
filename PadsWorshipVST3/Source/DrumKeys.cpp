#include "DrumKeys.h"

namespace pads
{
namespace
{
constexpr char keys[] = "1234567890-=";
constexpr int keyCount = 12;
}

juce::String drumKeyForSlot(int slot)
{
    if (slot < 0 || slot >= keyCount)
        return {};
    return juce::String::charToString(keys[slot]);
}

int drumSlotForKey(juce::juce_wchar key)
{
    for (int slot = 0; slot < keyCount; ++slot)
        if (static_cast<juce::juce_wchar>(keys[slot]) == key)
            return slot;
    return -1;
}
}
