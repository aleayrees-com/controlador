#include <JuceHeader.h>

#include "MainComponent.h"

#if JUCE_WINDOWS
#include <dwmapi.h>
#include <windows.h>
#endif

namespace {

#if JUCE_WINDOWS
void applyDarkTitleBar(juce::DocumentWindow& window) {
  auto* peer = window.getPeer();
  if (peer == nullptr) {
    return;
  }

  auto* hwnd = static_cast<HWND>(peer->getNativeHandle());
  if (hwnd == nullptr) {
    return;
  }

  constexpr DWORD darkModeAttribute = 20;
  constexpr DWORD legacyDarkModeAttribute = 19;
  constexpr DWORD captionColourAttribute = 35;
  constexpr DWORD textColourAttribute = 36;

  const BOOL darkModeEnabled = TRUE;
  const COLORREF captionColour = RGB(5, 5, 5);
  const COLORREF textColour = RGB(245, 245, 245);

  DwmSetWindowAttribute(hwnd, darkModeAttribute, &darkModeEnabled, sizeof(darkModeEnabled));
  DwmSetWindowAttribute(hwnd, legacyDarkModeAttribute, &darkModeEnabled, sizeof(darkModeEnabled));
  DwmSetWindowAttribute(hwnd, captionColourAttribute, &captionColour, sizeof(captionColour));
  DwmSetWindowAttribute(hwnd, textColourAttribute, &textColour, sizeof(textColour));
}
#endif

class StomperApplication final : public juce::JUCEApplication {
public:
  const juce::String getApplicationName() override { return "StomperAYRES Foot Display"; }
  const juce::String getApplicationVersion() override { return "0.1.0"; }
  bool moreThanOneInstanceAllowed() override { return true; }

  void initialise(const juce::String&) override {
    mainWindow = std::make_unique<MainWindow>(getApplicationName());
  }

  void shutdown() override {
    mainWindow = nullptr;
  }

  void systemRequestedQuit() override {
    quit();
  }

  void anotherInstanceStarted(const juce::String&) override {}

private:
  class MainWindow final : public juce::DocumentWindow {
  public:
    explicit MainWindow(juce::String name)
      : DocumentWindow(std::move(name),
                       juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId),
                       DocumentWindow::allButtons) {
      setUsingNativeTitleBar(true);
      setContentOwned(new stomper::MainComponent(), true);
      setResizable(true, true);
      centreWithSize(1536, 864);
      setVisible(true);
#if JUCE_WINDOWS
      applyDarkTitleBar(*this);
#endif
    }

    void closeButtonPressed() override {
      juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

  private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
  };

  std::unique_ptr<MainWindow> mainWindow;
};

} // namespace

START_JUCE_APPLICATION(StomperApplication)
