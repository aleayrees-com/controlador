#include "NoteInput.h"
#include <array>

namespace pads
{
std::optional<int> toneIndexForNote(const juce::String& text)
{
    const auto note = text.trim().toLowerCase();
    if (note.length() < 1 || note.length() > 2)
        return std::nullopt;
    if (note[0] < 'a' || note[0] > 'g')
        return std::nullopt;
    constexpr std::array<int, 7> naturalSemitones { 9, 11, 0, 2, 4, 5, 7 };
    const auto semitone = naturalSemitones[static_cast<size_t>(note[0] - 'a')];
    if (note.length() == 2 && note[1] != '#' && note[1] != 'b')
        return std::nullopt;
    const auto accidental = note.length() == 1 ? 0 : (note[1] == '#' ? 1 : -1);
    return (semitone + accidental + 12) % 12;
}
}
