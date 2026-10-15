#pragma once

namespace pads
{
class DrumAssignmentState final
{
public:
    /** Remembers the playing lock before editing; e.g. state.begin(true). */
    void begin(bool armed) { restoreArmed = armed; }
    /** Reports whether drums should resume after editing; e.g. state.shouldRestore(). */
    bool shouldRestore() const { return restoreArmed; }

private:
    bool restoreArmed = false;
};
}
