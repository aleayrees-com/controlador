#pragma once
#include <JuceHeader.h>
#include <optional>

namespace pads
{
/** Resolves a typed musical note to the global tone index; e.g. toneIndexForNote("Bb") is 10. */
std::optional<int> toneIndexForNote(const juce::String& text);
}
