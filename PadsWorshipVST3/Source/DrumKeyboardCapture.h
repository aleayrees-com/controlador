#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cstdint>
#include <functional>

namespace pads
{
class DrumKeySource
{
public:
    virtual ~DrumKeySource() = default;
    virtual bool hostForeground() const = 0;
    virtual uint16_t pressedSlots() const = 0;
    virtual bool shortcutHeld() const = 0;
};

class WindowsDrumKeySource final : public DrumKeySource
{
public:
    /** Limits capture to REAPER windows; e.g. hostForeground(). */
    bool hostForeground() const override;
    /** Reads the twelve keys and numeric keypad aliases; e.g. pressedSlots(). */
    uint16_t pressedSlots() const override;
    /** Leaves host shortcuts alone; e.g. shortcutHeld(). */
    bool shortcutHeld() const override;

private:
    mutable std::atomic<uint32_t> cachedForegroundProcess { 0 };
    mutable std::atomic<bool> cachedReaperProcess { false };
};

class DrumKeyEdges final
{
public:
    /** Returns newly pressed blocks only; e.g. takeNewPresses(1, true). */
    uint16_t takeNewPresses(uint16_t downMask, bool enabled);

private:
    uint16_t previousMask = 0;
};

class DrumKeyboardCapture final : private juce::Thread
{
public:
    DrumKeyboardCapture(DrumKeySource& source, std::function<void(int)> trigger,
        bool startPolling = true);
    ~DrumKeyboardCapture() override;
    /** Arms capture while the REAPER process is foreground; e.g. setArmed(true). */
    void setArmed(bool enabled);
    /** Reads the live safety lock; e.g. isArmed(). */
    bool isArmed() const;
    /** Samples one keyboard state; e.g. pollOnce() in a deterministic host check. */
    void pollOnce();

private:
    DrumKeySource& source;
    std::function<void(int)> trigger;
    std::atomic<bool> armed { false };
    DrumKeyEdges edges;
    bool wasActive = false;
    void run() override;
};
}
