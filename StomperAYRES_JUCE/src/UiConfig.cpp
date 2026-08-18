#include "UiConfig.h"

#include <algorithm>
#include <cmath>

namespace stomper::ui {
namespace {

constexpr double pi = 3.14159265358979323846;
constexpr int polyRows = 7;
constexpr int polyCenter = polyRows / 2;
constexpr int polyDeadbandCents = 5;
constexpr int polyCentsPerRow = 10;
constexpr double polyFocusDelay = 320.0;
constexpr double polyFallbackCandidateGapMs = 800.0;
constexpr double polyFocusHoldMs = 2000.0;
constexpr double polyMatrixHoldMsValue = 720.0;
constexpr double tunerVisualCentsResponseMs = 112.0;
constexpr double polyVisualCentsResponseMs = 142.0;
constexpr double polyVisualActivityResponseMs = 96.0;
constexpr double abletonTempoClockHoldMsValue = 6000.0;
constexpr double abletonTunerHoldMsValue = 650.0;
constexpr float audioLevelDisplayPeak = 0.02f;
constexpr float tunerStartPeak = 0.0006f;
constexpr float tunerContinuePeak = 0.0003f;

float visualLerp(float current, float target, double elapsedMs, double responseMs) {
  if (!std::isfinite(current)) {
    return target;
  }
  if (!std::isfinite(target) || !std::isfinite(elapsedMs) || elapsedMs <= 0.0) {
    return current;
  }

  const double safeElapsed = std::clamp(elapsedMs, 0.0, 120.0);
  const float amount = static_cast<float>(1.0 - std::exp(-safeElapsed / responseMs));
  return current + ((target - current) * std::clamp(amount, 0.0f, 1.0f));
}

} // namespace

int targetFrameRateHz() {
  return 144;
}

double tapPulseDurationMs() {
  return 560.0;
}

double tapPulseLevel(double ageMs) {
  if (ageMs < 0.0 || ageMs > tapPulseDurationMs()) {
    return 0.0;
  }

  const double progress = std::clamp(ageMs / tapPulseDurationMs(), 0.0, 1.0);
  const double swell = std::sin(progress * pi);
  const double tail = 1.0 - (0.34 * progress);
  return std::clamp(swell * tail, 0.0, 1.0);
}

double abletonTempoClockHoldMs() {
  return abletonTempoClockHoldMsValue;
}

double abletonTunerHoldMs() {
  return abletonTunerHoldMsValue;
}

bool shouldRunTapPulseClock(bool manualPulseRunning, double lastAbletonTempoMs, double nowMs) {
  (void)manualPulseRunning;
  if (!std::isfinite(lastAbletonTempoMs) || !std::isfinite(nowMs)) {
    return false;
  }
  const double ageMs = nowMs - lastAbletonTempoMs;
  return ageMs >= 0.0 && ageMs <= abletonTempoClockHoldMs();
}

bool shouldPulseTapActionRow(double lastTapCcMs, double nowMs) {
  (void)lastTapCcMs;
  (void)nowMs;
  return false;
}

float actionCcColumnWidth() {
  return 122.0f;
}

std::uint32_t actionColourForCc(int cc) {
  switch (cc) {
    case 46: return 0xff38bdf8;
    case 47: return 0xff60a5fa;
    case 48: return 0xff2dd4bf;
    case 49: return 0xfff59e0b;
    case 50: return 0xff818cf8;
    case 51: return 0xff22d3ee;
    case 52: return 0xff84cc16;
    case 53: return 0xffa78bfa;
    case 54: return 0xff67e8f9;
    case 55: return 0xff34d399;
    case 56: return 0xfffb923c;
    case 57: return 0xffff6b35;
    case 58: return 0xffc084fc;
    case 59: return 0xffbef264;
    case 62: return 0xff14b8a6;
    case 63: return 0xfff472b6;
    case 64: return 0xff7dd3fc;
    case 65: return 0xff4ade80;
    case 66: return 0xffff2e3a;
    case 0: return 0xfffacc15;
    default: return 0xffe11d2e;
  }
}

std::string topBarSubtitleText(std::string_view fallbackSubtitle, std::string_view abletonContext) {
  if (!abletonContext.empty()) {
    return std::string(abletonContext);
  }

  return std::string(fallbackSubtitle);
}

bool shouldShowTunerTypeSelector(bool tunerEnabled) {
  return tunerEnabled;
}

int polyMatrixRows() {
  return polyRows;
}

int polyMatrixCenterRow() {
  return polyCenter;
}

int polyMatrixRowForCents(int cents) {
  const int absoluteCents = std::abs(cents);
  if (absoluteCents <= polyDeadbandCents) {
    return polyCenter;
  }

  const int rowDistance = 1 + ((absoluteCents - polyDeadbandCents - 1) / polyCentsPerRow);
  const int direction = cents > 0 ? -1 : 1;
  return std::clamp(polyCenter + (direction * rowDistance), 0, polyRows - 1);
}

float polyMatrixRowPositionForCents(float cents) {
  if (!std::isfinite(cents)) {
    return static_cast<float>(polyCenter);
  }

  const float absoluteCents = std::abs(cents);
  if (absoluteCents <= static_cast<float>(polyDeadbandCents)) {
    return static_cast<float>(polyCenter);
  }

  const float rowDistance = (absoluteCents - static_cast<float>(polyDeadbandCents)) / static_cast<float>(polyCentsPerRow);
  const float direction = cents > 0.0f ? -1.0f : 1.0f;
  return std::clamp(static_cast<float>(polyCenter) + (direction * rowDistance), 0.0f, static_cast<float>(polyRows - 1));
}

float smoothTunerVisualCents(float currentCents, float targetCents, double elapsedMs) {
  return visualLerp(currentCents, targetCents, elapsedMs, tunerVisualCentsResponseMs);
}

float smoothPolyVisualCents(float currentCents, float targetCents, double elapsedMs) {
  return visualLerp(currentCents, targetCents, elapsedMs, polyVisualCentsResponseMs);
}

float smoothPolyVisualActivity(float currentActivity, bool targetActive, double elapsedMs) {
  const float targetActivity = targetActive ? 1.0f : 0.0f;
  const float activity = visualLerp(currentActivity, targetActivity, elapsedMs, polyVisualActivityResponseMs);
  return std::clamp(activity, 0.0f, 1.0f);
}

bool shouldShowPolyFocus(bool fallbackMono, int activeStringCount, double stableMs) {
  return fallbackMono && activeStringCount > 0 && stableMs >= polyFocusDelay;
}

bool shouldKeepPolyFallbackCandidate(bool hasCandidate, double missingMs) {
  return hasCandidate && missingMs >= 0.0 && missingMs <= polyFallbackCandidateGapMs;
}

bool shouldHoldPolyFocus(bool hasHeldFocus, double ageMs) {
  return hasHeldFocus && ageMs >= 0.0 && ageMs <= polyFocusHoldMs;
}

bool shouldShowAudioLevel(float peak) {
  return std::isfinite(peak) && peak >= audioLevelDisplayPeak;
}

bool shouldAnalyzeTunerInput(float rawPeak) {
  return std::isfinite(rawPeak) && rawPeak >= tunerStartPeak;
}

bool shouldAnalyzeTunerInput(float rawPeak, bool hasRecentTunerSignal) {
  return std::isfinite(rawPeak) && rawPeak >= (hasRecentTunerSignal ? tunerContinuePeak : tunerStartPeak);
}

TunerInputStatus tunerInputStatus(bool deviceRunning,
                                  int selectedChannel,
                                  bool bufferFilled,
                                  float rawPeak,
                                  bool hasStablePitch) {
  if (!deviceRunning) {
    return TunerInputStatus::OpenFailed;
  }
  if (selectedChannel < 0 || !bufferFilled || !shouldAnalyzeTunerInput(rawPeak)) {
    return TunerInputStatus::OpenQuiet;
  }
  if (hasStablePitch) {
    return TunerInputStatus::NoteDetected;
  }
  return TunerInputStatus::AudioNoStablePitch;
}

std::string_view tunerInputStatusCode(TunerInputStatus status) {
  switch (status) {
    case TunerInputStatus::OpenFailed: return "open-failed";
    case TunerInputStatus::OpenQuiet: return "open-quiet";
    case TunerInputStatus::AudioNoStablePitch: return "audio-no-pitch";
    case TunerInputStatus::NoteDetected: return "note-detected";
  }
  return "open-failed";
}

double polyMatrixHoldMs() {
  return polyMatrixHoldMsValue;
}

} // namespace stomper::ui
