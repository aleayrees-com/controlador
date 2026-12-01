#include "PhoneSetupClient.h"
#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace pads
{
namespace
{
juce::File bundledCompanion()
{
#if JUCE_WINDOWS
    HMODULE module = nullptr;
    const auto address = reinterpret_cast<LPCSTR>(&bundledCompanion);
    const auto flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (!GetModuleHandleExA(flags, address, &module))
        return {};
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(module, path, MAX_PATH))
        return {};
    return juce::File(juce::String(path)).getParentDirectory().getParentDirectory()
        .getChildFile("Resources").getChildFile("Remote").getChildFile("Pads Worship Remote.exe");
#else
    return {};
#endif
}
}

PhoneSetupClient::PhoneSetupClient() : Thread("Pads phone setup") {}
PhoneSetupClient::~PhoneSetupClient()
{
    signalThreadShouldExit();
    stopThread(1500);
}

void PhoneSetupClient::start()
{
    if (!isThreadRunning())
        startThread();
}

PhoneSetupState PhoneSetupClient::snapshot() const
{
    std::scoped_lock guard(mutex);
    return state;
}

void PhoneSetupClient::run()
{
    while (!threadShouldExit())
    {
        auto next = fetchSnapshot();
        {
            std::scoped_lock guard(mutex);
            state = std::move(next);
        }
        wait(1000);
    }
}

PhoneSetupState PhoneSetupClient::fetchSnapshot() const
{
    PhoneSetupState result;
    int status = 0;
    const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
        .withConnectionTimeoutMs(500).withStatusCode(&status).withNumRedirectsToFollow(0);
    auto stream = juce::URL("http://127.0.0.1:8765/setup").createInputStream(options);
    if (stream == nullptr || status != 200)
        return result;
    const auto value = juce::JSON::parse(stream->readEntireStreamAsString());
    auto* object = value.getDynamicObject();
    if (object == nullptr)
        return result;
    result.available = true;
    result.paired = static_cast<bool>(object->getProperty("paired"));
    result.link = object->getProperty("link").toString();
    result.localLink = object->getProperty("local_link").toString();
    result.pin = object->getProperty("pin").toString();
    result.expiresIn = static_cast<int>(object->getProperty("expires_in"));
    const auto qr = object->getProperty("qr");
    if (auto* rows = qr.getArray())
        for (const auto& row : *rows)
            if (rows->size() <= 185 && row.toString().length() <= 185)
                result.qrRows.add(row.toString());
    return result;
}

bool PhoneSetupClient::launchCompanion() const
{
    const auto bundled = bundledCompanion();
    if (bundled.existsAsFile())
        return bundled.startAsProcess("--background");
    const auto root = juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA", "");
    if (root.isEmpty())
        return false;
    const auto executable = juce::File(root).getChildFile("Programs")
        .getChildFile("Pads Worship Remote").getChildFile("Pads Worship Remote.exe");
    return executable.existsAsFile() && executable.startAsProcess("--background");
}

bool PhoneSetupClient::revokePhone() const
{
    int status = 0;
    const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
        .withConnectionTimeoutMs(500).withStatusCode(&status).withNumRedirectsToFollow(0);
    auto stream = juce::URL("http://127.0.0.1:8765/revoke")
        .withPOSTData("{}").createInputStream(options);
    return stream != nullptr && status == 200;
}
}
