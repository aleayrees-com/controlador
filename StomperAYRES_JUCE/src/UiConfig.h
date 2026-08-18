#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace stomper::ui {

enum class TunerInputStatus {
  OpenFailed,
  OpenQuiet,
  AudioNoStablePitch,
  NoteDetected,
};

int targetFrameRateHz();
double tapPulseDurationMs();
double tapPulseLevel(double ageMs);
double abletonTempoClockHoldMs();
double abletonTunerHoldMs();
bool shouldRunTapPulseClock(bool manualPulseRunning, double lastAbletonTempoMs, double nowMs);
bool shouldPulseTapActionRow(double lastTapCcMs, double nowMs);
float actionCcColumnWidth();
std::uint32_t actionColourForCc(int cc);
std::string topBarSubtitleText(std::string_view fallbackSubtitle, std::string_view abletonContext);
bool shouldShowTunerTypeSelector(bool tunerEnabled);
int polyMatrixRows();
int polyMatrixCenterRow();
int polyMatrixRowForCents(int cents);
float polyMatrixRowPositionForCents(float cents);
float smoothTunerVisualCents(float currentCents, float targetCents, double elapsedMs);
float smoothPolyVisualCents(float currentCents, float targetCents, double elapsedMs);
float smoothPolyVisualActivity(float currentActivity, bool targetActive, double elapsedMs);
bool shouldShowPolyFocus(bool fallbackMono, int activeStringCount, double stableMs);
bool shouldKeepPolyFallbackCandidate(bool hasCandidate, double missingMs);
bool shouldHoldPolyFocus(bool hasHeldFocus, double ageMs);
bool shouldShowAudioLevel(float peak);
bool shouldAnalyzeTunerInput(float rawPeak);
bool shouldAnalyzeTunerInput(float rawPeak, bool hasRecentTunerSignal);
TunerInputStatus tunerInputStatus(bool deviceRunning,
                                  int selectedChannel,
                                  bool bufferFilled,
                                  float rawPeak,
                                  bool hasStablePitch);
std::string_view tunerInputStatusCode(TunerInputStatus status);
double polyMatrixHoldMs();

} // namespace stomper::ui
