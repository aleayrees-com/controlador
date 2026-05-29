#pragma once

#include <cstdint>

namespace stomper::ui {

int targetFrameRateHz();
double tapPulseDurationMs();
double tapPulseLevel(double ageMs);
float actionCcColumnWidth();
std::uint32_t actionColourForCc(int cc);
bool shouldShowTunerTypeSelector(bool tunerEnabled);
int polyMatrixRows();
int polyMatrixCenterRow();
int polyMatrixRowForCents(int cents);
bool shouldShowPolyFocus(bool fallbackMono, int activeStringCount, double stableMs);
bool shouldKeepPolyFallbackCandidate(bool hasCandidate, double missingMs);
bool shouldHoldPolyFocus(bool hasHeldFocus, double ageMs);
bool shouldShowAudioLevel(float peak);
bool shouldAnalyzeTunerInput(float rawPeak);

} // namespace stomper::ui
