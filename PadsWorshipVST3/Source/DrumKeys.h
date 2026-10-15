#pragma once
#include <JuceHeader.h>

namespace pads
{
/** Returns the fixed key for a drum block; e.g. drumKeyForSlot(10) is "-". */
juce::String drumKeyForSlot(int slot);
/** Finds the block for a computer key; e.g. drumSlotForKey('1') is 0. */
int drumSlotForKey(juce::juce_wchar key);
}
