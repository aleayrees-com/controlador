#pragma once
#include <JuceHeader.h>
#include "PhoneSetupClient.h"
#include <functional>

namespace pads
{
/** Dims the mixer behind the pairing popup; e.g. PhonePopupLayer layer. */
class PhonePopupLayer final : public juce::Component
{
public:
    void paint(juce::Graphics& graphics) override;
};

/** Shows one-time QR pairing inside the VST; e.g. PhoneSetupPanel panel(client). */
class PhoneSetupPanel final : public juce::Component
{
public:
    explicit PhoneSetupPanel(PhoneSetupClient& client);
    std::function<void()> onClose;
    void paint(juce::Graphics& graphics) override;
    void resized() override;
    void refresh();

private:
    PhoneSetupClient& client;
    juce::Label title;
    juce::Label connection;
    juce::Label pin;
    juce::Label help;
    juce::TextEditor link;
    juce::TextButton start { "INICIAR CONTROLE" };
    juce::TextButton copy { "COPIAR LINK" };
    juce::TextButton revoke { "ESQUECER CELULAR" };
    juce::TextButton close { "FECHAR" };
    juce::StringArray qrRows;
    juce::String lastLink;
    bool confirmRevoke = false;
    void configureLabels();
    void configureButtons();
    void drawQr(juce::Graphics& graphics) const;
    void requestRevoke();
};
}
