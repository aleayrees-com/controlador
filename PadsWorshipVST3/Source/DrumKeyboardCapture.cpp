#include "DrumKeyboardCapture.h"
#if JUCE_WINDOWS
#include <Windows.h>
#endif
#include <array>

namespace pads
{
uint16_t DrumKeyEdges::takeNewPresses(uint16_t downMask, bool enabled)
{
    const auto newPresses = static_cast<uint16_t>(downMask & ~previousMask);
    previousMask = downMask;
    return enabled ? newPresses : 0;
}

#if JUCE_WINDOWS
namespace
{
bool down(int virtualKey)
{
    return (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
}

bool reaperProcess(DWORD processId)
{
    const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (process == nullptr)
        return false;
    std::array<wchar_t, 1024> path {};
    DWORD length = static_cast<DWORD>(path.size());
    const auto found = QueryFullProcessImageNameW(process, 0, path.data(), &length) != FALSE;
    CloseHandle(process);
    if (!found)
        return false;
    const auto name = juce::File(juce::String(path.data())).getFileName();
    return name.equalsIgnoreCase("reaper.exe")
        || name.equalsIgnoreCase("reaper_host32.exe")
        || name.equalsIgnoreCase("reaper_host64.exe");
}

int virtualKeyFor(juce::juce_wchar character, int fallback)
{
    const auto foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    const auto key = VkKeyScanExW(static_cast<wchar_t>(character),
        GetKeyboardLayout(foregroundThread));
    return key == -1 ? fallback : LOBYTE(key);
}
}
#endif

bool WindowsDrumKeySource::hostForeground() const
{
#if JUCE_WINDOWS
    const auto window = GetForegroundWindow();
    if (window == nullptr)
        return false;
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId == cachedForegroundProcess.load())
        return cachedReaperProcess.load();
    const auto isReaper = reaperProcess(processId);
    cachedReaperProcess.store(isReaper);
    cachedForegroundProcess.store(processId);
    return isReaper;
#else
    return false;
#endif
}

uint16_t WindowsDrumKeySource::pressedSlots() const
{
#if JUCE_WINDOWS
    const std::array<int, 12> primary { '1', '2', '3', '4', '5', '6',
        '7', '8', '9', '0', virtualKeyFor('-', VK_OEM_MINUS),
        virtualKeyFor('=', VK_OEM_PLUS) };
    const std::array<int, 12> alternate { VK_NUMPAD1, VK_NUMPAD2,
        VK_NUMPAD3, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD7,
        VK_NUMPAD8, VK_NUMPAD9, VK_NUMPAD0, VK_SUBTRACT, VK_ADD };
    uint16_t mask = 0;
    for (int slot = 0; slot < 12; ++slot)
        if (down(primary[static_cast<size_t>(slot)])
            || down(alternate[static_cast<size_t>(slot)]))
            mask |= static_cast<uint16_t>(1u << slot);
    return mask;
#else
    return 0;
#endif
}

bool WindowsDrumKeySource::shortcutHeld() const
{
#if JUCE_WINDOWS
    return down(VK_CONTROL) || down(VK_MENU) || down(VK_LWIN) || down(VK_RWIN);
#else
    return false;
#endif
}

DrumKeyboardCapture::DrumKeyboardCapture(DrumKeySource& keySource,
    std::function<void(int)> onTrigger, bool startPolling)
    : Thread("Pads Worship drum keys"), source(keySource),
      trigger(std::move(onTrigger))
{
    if (startPolling)
        startThread();
}

DrumKeyboardCapture::~DrumKeyboardCapture()
{
    armed.store(false);
    stopThread(1000);
}

void DrumKeyboardCapture::setArmed(bool enabled)
{
    armed.store(enabled);
}

bool DrumKeyboardCapture::isArmed() const
{
    return armed.load();
}

void DrumKeyboardCapture::run()
{
    while (!threadShouldExit())
    {
        pollOnce();
        juce::Thread::sleep(isArmed() ? 2 : 15);
    }
}

void DrumKeyboardCapture::pollOnce()
{
    const auto downMask = source.pressedSlots();
    const auto active = isArmed() && source.hostForeground()
        && !source.shortcutHeld();
    const auto presses = edges.takeNewPresses(downMask, active && wasActive);
    for (int slot = 0; slot < 12; ++slot)
        if ((presses & (1u << slot)) != 0)
            trigger(slot);
    wasActive = active;
}
}
