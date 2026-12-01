#include "PhoneSetupPanel.h"
#include <array>

namespace pads
{
void PhonePopupLayer::paint(juce::Graphics& graphics)
{
    graphics.fillAll(juce::Colour(0xb9000000));
}

PhoneSetupPanel::PhoneSetupPanel(PhoneSetupClient& source) : client(source)
{
    configureLabels();
    configureButtons();
    const std::array<juce::Component*, 9> components {
        &title, &connection, &pin, &help, &link, &start, &copy, &revoke, &close
    };
    for (auto* component : components)
        addAndMakeVisible(component);
}

void PhoneSetupPanel::configureLabels()
{
    title.setText("CONTROLE PELO CELULAR", juce::dontSendNotification);
    title.setFont(juce::FontOptions(19.0f, juce::Font::bold));
    for (auto* label : { &title, &connection, &pin, &help })
        label->setColour(juce::Label::textColourId, juce::Colours::white);
    help.setText(juce::String::fromUTF8(
        "Escaneie o QR para conectar sem PIN. Sem câmera, copie o link e use o PIN."),
        juce::dontSendNotification);
    help.setColour(juce::Label::textColourId, juce::Colour(0xffaeb8d0));
    link.setMultiLine(true);
    link.setReadOnly(true);
    link.setScrollbarsShown(false);
    link.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff222b40));
    link.setColour(juce::TextEditor::textColourId, juce::Colour(0xff79d7ff));
}

void PhoneSetupPanel::configureButtons()
{
    start.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff235f70));
    copy.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff38275d));
    revoke.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff672d51));
    close.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff3b4659));
    start.onClick = [this] { client.launchCompanion(); };
    copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard(lastLink); };
    revoke.onClick = [this] { requestRevoke(); };
    close.onClick = [this] { if (onClose) onClose(); };
}

void PhoneSetupPanel::requestRevoke()
{
    if (!confirmRevoke)
    {
        confirmRevoke = true;
        revoke.setButtonText("CONFIRMAR DESVINCULAR");
        return;
    }
    client.revokePhone();
    confirmRevoke = false;
    revoke.setButtonText("ESQUECER CELULAR");
}

void PhoneSetupPanel::refresh()
{
    const auto state = client.snapshot();
    connection.setText(state.available ? (state.paired ? "Celular autorizado" : "Aguardando celular")
        : "Controle indisponível. Abra o aplicativo ou clique em INICIAR.", juce::dontSendNotification);
    pin.setText(state.available ? "PIN alternativo: " + state.pin : "PIN indisponível",
        juce::dontSendNotification);
    start.setVisible(!state.available);
    revoke.setVisible(state.available && state.paired);
    copy.setEnabled(!state.link.isEmpty());
    if (lastLink != state.link)
    {
        lastLink = state.link;
        link.setText(lastLink.replace("/d/", "/\nd/"), false);
    }
    if (qrRows != state.qrRows)
    {
        qrRows = state.qrRows;
        repaint();
    }
}

void PhoneSetupPanel::paint(juce::Graphics& graphics)
{
    graphics.setColour(juce::Colour(0xff171d2a));
    graphics.fillRoundedRectangle(getLocalBounds().toFloat(), 14.0f);
    graphics.setColour(juce::Colour(0xff3a4d68));
    graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), 14.0f, 1.0f);
    drawQr(graphics);
}

void PhoneSetupPanel::drawQr(juce::Graphics& graphics) const
{
    constexpr int square = 242;
    graphics.setColour(juce::Colours::white);
    graphics.fillRoundedRectangle(16.0f, 14.0f, square, square, 8.0f);
    const auto rows = qrRows.size();
    if (rows == 0 || rows > square)
        return;
    const auto cell = juce::jmax(1, square / rows);
    const auto offset = 16 + (square - rows * cell) / 2;
    graphics.setColour(juce::Colour(0xff111827));
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < rows && x < qrRows[y].length(); ++x)
            if (qrRows[y][x] == '1')
                graphics.fillRect(offset + x * cell, 14 + (square - rows * cell) / 2
                    + y * cell, cell, cell);
}

void PhoneSetupPanel::resized()
{
    title.setBounds(280, 18, getWidth() - 420, 28);
    close.setBounds(getWidth() - 116, 18, 90, 30);
    connection.setBounds(280, 50, getWidth() - 306, 24);
    help.setBounds(280, 78, getWidth() - 306, 28);
    link.setBounds(280, 110, getWidth() - 302, 56);
    pin.setBounds(280, 172, 340, 28);
    start.setBounds(280, 216, 180, 38);
    copy.setBounds(470, 216, 150, 38);
    revoke.setBounds(630, 216, 190, 38);
}
}
