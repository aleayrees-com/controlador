#pragma once
#include <JuceHeader.h>
#include <mutex>

namespace pads
{
struct PhoneSetupState
{
    bool available = false;
    bool paired = false;
    juce::String link;
    juce::String localLink;
    juce::String pin;
    int expiresIn = 0;
    juce::StringArray qrRows;
};

/** Reads the companion's loopback-only setup data; e.g. PhoneSetupClient client. */
class PhoneSetupClient final : private juce::Thread
{
public:
    PhoneSetupClient();
    ~PhoneSetupClient() override;
    void start();
    PhoneSetupState snapshot() const;
    bool launchCompanion() const;
    bool revokePhone() const;

private:
    mutable std::mutex mutex;
    PhoneSetupState state;
    void run() override;
    PhoneSetupState fetchSnapshot() const;
};
}
