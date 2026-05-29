#ifndef PERFORMANCE_ENGINE_H
#define PERFORMANCE_ENGINE_H

#include "ButtonDefinitions.h"
#include "PerformanceConfig.h"
#include "MIDIOut.h"
#include "LEDControl.h"

// ====================================================================== //
// ESTADO MUSICAL
// ButtonLogic le botoes; PerformanceEngine decide comportamento musical.
// ====================================================================== //
boolean presetSelectMode = false;
boolean tunerModeActive = false;
boolean effectState[N_EFFECTS] = { false };
boolean singleClickPending[N_BUTTONS] = { false };
boolean singleClickPrimaryFired[N_BUTTONS] = { false };
boolean singleClickPrimaryPreviousState[N_BUTTONS] = { false };
boolean holdEffectActive[N_BUTTONS] = { false };
unsigned long singleClickTime[N_BUTTONS] = { 0 };
unsigned long lastGlobalClickTime = 0;
boolean globalClickStartedWithTuner = false;
boolean globalClickStartedWithPreset = false;
boolean globalClickPrimaryFired = false;

// Prototipos
void initializePerformanceState();
void performanceOnPress(byte foot);
void performanceOnHold(byte foot);
void performanceOnRelease(byte foot);
void performanceLoop();
void updatePerformanceLEDs();
void updatePresetModeLEDs();
void setEffectState(byte effect, bool turnOn);
void toggleEffect(byte effect);
bool isAmpModeEffect(byte effect);
void selectAmpMode(byte selectedEffect);
void toggleFootPrimary(byte foot);
void toggleFootSecondary(byte foot);
void setFootHold(byte foot, bool turnOn);
void cancelPendingClick(byte foot);
void handlePendingSingleClicks();
void handlePendingGlobalClick();
void applyPresetScene(byte sceneIndex);
void panicClean();
void handleTapPress();
void handleTapRelease();
void handleGlobalHold(byte foot);
void handleGlobalRelease(byte foot);
void setPresetMode(bool turnOn);
void togglePresetMode();
void setTunerMode(bool turnOn);
void toggleTunerMode();
bool isPresetSelectableFoot(byte foot);
bool isFootRole(byte foot, byte role);
bool isThreeFunctionFoot(byte foot);
bool isFootActive(byte foot);

void initializePerformanceState() {
  presetSelectMode = false;
  tunerModeActive = false;
  lastGlobalClickTime = 0;
  globalClickStartedWithTuner = false;
  globalClickStartedWithPreset = false;
  globalClickPrimaryFired = false;

  for (byte i = 0; i < N_EFFECTS; i++) {
    effectState[i] = false;
  }

  for (byte i = 0; i < N_BUTTONS; i++) {
    toggleVelocity[i] = 0;
    singleClickPending[i] = false;
    singleClickPrimaryFired[i] = false;
    singleClickPrimaryPreviousState[i] = false;
    holdEffectActive[i] = false;
    singleClickTime[i] = 0;
  }

  updatePerformanceLEDs();
}

void performanceLoop() {
  handlePendingSingleClicks();
  handlePendingGlobalClick();
}

bool isFootRole(byte foot, byte role) {
  return foot < N_BUTTONS && FOOT_CONFIG[foot].role == role;
}

bool isThreeFunctionFoot(byte foot) {
  return isFootRole(foot, ROLE_THREE_FUNCTION);
}

bool isPresetSelectableFoot(byte foot) {
  if (foot >= N_BUTTONS) return false;
  if (foot == FOOT_TAP_TEMPO) return false;
  if (foot == FOOT_GLOBAL) return false;
  return true;
}

bool isFootActive(byte foot) {
  if (foot >= N_BUTTONS) return false;

  byte primary = FOOT_CONFIG[foot].primaryEffect;
  byte secondary = FOOT_CONFIG[foot].secondaryEffect;
  byte hold = FOOT_CONFIG[foot].holdEffect;

  bool primaryOn = primary < N_EFFECTS && effectState[primary];
  bool secondaryOn = secondary < N_EFFECTS && effectState[secondary];
  bool holdOn = hold < N_EFFECTS && effectState[hold];

  return primaryOn || secondaryOn || holdOn;
}

void performanceOnPress(byte foot) {
  if (foot >= N_BUTTONS) return;

  byte role = FOOT_CONFIG[foot].role;

  // 1) Foot 4 e absoluto: Tap Tempo em qualquer modo.
  if (role == ROLE_TAP_TEMPO_LOCKED) {
    handleTapPress();
    return;
  }

  // 2) Foot 8 continua global mesmo no modo preset.
  if (role == ROLE_PRESET_GLOBAL) {
    setLedState(FOOT_GLOBAL, HIGH);
    return;
  }

  // 3) Em preset mode, os foots selecionaveis nao disparam efeitos.
  if (presetSelectMode && isPresetSelectableFoot(foot)) {
    setLedState(FOOT_CONFIG[foot].led, HIGH);
    return;
  }

  // Feedback visual enquanto o foot esta pressionado.
  if (role == ROLE_THREE_FUNCTION) {
    setLedState(FOOT_CONFIG[foot].led, HIGH);
  }
}

void performanceOnHold(byte foot) {
  if (foot >= N_BUTTONS) return;

  byte role = FOOT_CONFIG[foot].role;

  if (role == ROLE_TAP_TEMPO_LOCKED) {
    return;
  }

  if (role == ROLE_PRESET_GLOBAL) {
    handleGlobalHold(foot);
    return;
  }

  if (presetSelectMode && isPresetSelectableFoot(foot)) {
    return;
  }

  if (role == ROLE_THREE_FUNCTION) {
    if (!longPressDetected[foot] && ((millis() - buttonPressStartTime[foot]) >= DUAL_HOLD_MS)) {
      // Hold vira terceira funcao momentary. Cancela qualquer clique simples pendente.
      longPressDetected[foot] = true;
      cancelPendingClick(foot);
      setFootHold(foot, true);
      updatePerformanceLEDs();
    }
  }
}

void performanceOnRelease(byte foot) {
  if (foot >= N_BUTTONS) return;

  byte role = FOOT_CONFIG[foot].role;

  if (role == ROLE_TAP_TEMPO_LOCKED) {
    handleTapRelease();
    return;
  }

  if (role == ROLE_PRESET_GLOBAL) {
    handleGlobalRelease(foot);
    return;
  }

  if (presetSelectMode && isPresetSelectableFoot(foot)) {
    applyPresetScene(foot);
    return;
  }

  if (role == ROLE_THREE_FUNCTION) {
    if (holdEffectActive[foot]) {
      setFootHold(foot, false);
      updatePerformanceLEDs();
      return;
    }

    // Se o hold foi detectado, mas por algum motivo nao havia hold ativo,
    // nao deixa virar clique simples ao soltar.
    if (longPressDetected[foot]) {
      updatePerformanceLEDs();
      return;
    }

    unsigned long now = millis();

    if (singleClickPending[foot] && ((now - singleClickTime[foot]) <= DOUBLE_CLICK_WINDOW_MS)) {
      // Se o clique simples ja entrou, desfaz antes de converter para duplo.
      if (singleClickPrimaryFired[foot]) {
        setEffectState(FOOT_CONFIG[foot].primaryEffect, singleClickPrimaryPreviousState[foot]);
      }

      cancelPendingClick(foot);
      toggleFootSecondary(foot);
    } else {
      singleClickPending[foot] = true;
      singleClickPrimaryFired[foot] = false;
      singleClickPrimaryPreviousState[foot] = false;
      singleClickTime[foot] = now;
    }

    updatePerformanceLEDs();
  }
}

void handlePendingSingleClicks() {
  for (byte foot = 0; foot < N_BUTTONS; foot++) {
    if (!singleClickPending[foot]) {
      continue;
    }

    // Enquanto o foot ainda esta pressionado, segura a decisao.
    if (buttonCState[foot] > 0) {
      continue;
    }

    unsigned long elapsed = millis() - singleClickTime[foot];

    if (!singleClickPrimaryFired[foot] && elapsed >= SINGLE_CLICK_CONFIRM_MS) {
      singleClickPrimaryPreviousState[foot] = effectState[FOOT_CONFIG[foot].primaryEffect];
      toggleFootPrimary(foot);
      singleClickPrimaryFired[foot] = true;
      updatePerformanceLEDs();
    }

    if (elapsed > DOUBLE_CLICK_WINDOW_MS) {
      cancelPendingClick(foot);
    }
  }
}

void handlePendingGlobalClick() {
  if (lastGlobalClickTime == 0) {
    return;
  }

  if (buttonCState[FOOT_GLOBAL] > 0) {
    return;
  }

  unsigned long elapsed = millis() - lastGlobalClickTime;

  if (!globalClickPrimaryFired && elapsed >= GLOBAL_SINGLE_CLICK_CONFIRM_MS) {
    setTunerMode(!globalClickStartedWithTuner);
    globalClickPrimaryFired = true;
  }

  if (elapsed > GLOBAL_DOUBLE_CLICK_WINDOW_MS) {
    lastGlobalClickTime = 0;
    globalClickStartedWithTuner = false;
    globalClickStartedWithPreset = false;
    globalClickPrimaryFired = false;
  }
}

void cancelPendingClick(byte foot) {
  if (foot >= N_BUTTONS) return;

  singleClickPending[foot] = false;
  singleClickPrimaryFired[foot] = false;
  singleClickPrimaryPreviousState[foot] = false;
  singleClickTime[foot] = 0;
}

// ====================================================================== //
// FOOT 4 - TAP TEMPO IMUTAVEL
// ====================================================================== //
void handleTapPress() {
  sendMidiTarget(TAP_TEMPO_TARGET, true);
  setLedState(FOOT_TAP_TEMPO, HIGH);
}

void handleTapRelease() {
  setLedState(FOOT_TAP_TEMPO, LOW);
}

// ====================================================================== //
// FOOT 8 - GLOBAL
// Clique curto = Tuner/Mute Ableton via CC66 CH1.
// Duplo clique = entra/sai do Preset Mode.
// Hold = Panic/Clean.
// ====================================================================== //
void handleGlobalHold(byte foot) {
  if (longPressDetected[foot]) {
    return;
  }

  if ((millis() - buttonPressStartTime[foot]) >= GLOBAL_HOLD_MS) {
    longPressDetected[foot] = true;
    lastGlobalClickTime = 0;
    globalClickStartedWithTuner = false;
    globalClickStartedWithPreset = false;
    globalClickPrimaryFired = false;
    panicClean();
  }
}

void handleGlobalRelease(byte foot) {
  if (longPressDetected[foot]) {
    updatePerformanceLEDs();
    return;
  }

  unsigned long now = millis();

  if (lastGlobalClickTime > 0 && ((now - lastGlobalClickTime) <= GLOBAL_DOUBLE_CLICK_WINDOW_MS)) {
    if (globalClickPrimaryFired) {
      setTunerMode(false);
      setPresetMode(globalClickStartedWithPreset);
    }

    lastGlobalClickTime = 0;
    togglePresetMode();
    globalClickStartedWithTuner = false;
    globalClickStartedWithPreset = false;
    globalClickPrimaryFired = false;
    updatePerformanceLEDs();
    return;
  }

  lastGlobalClickTime = now;
  globalClickStartedWithTuner = tunerModeActive;
  globalClickStartedWithPreset = presetSelectMode;
  globalClickPrimaryFired = false;
}

void setPresetMode(bool turnOn) {
  if (presetSelectMode == turnOn) {
    return;
  }

  presetSelectMode = turnOn;

  if (presetSelectMode && tunerModeActive) {
    setTunerMode(false);
  }

  sendMidiTarget(GLOBAL_PRESET_TARGET, presetSelectMode);

  if (presetSelectMode) {
    updatePresetModeLEDs();
  } else {
    updatePerformanceLEDs();
  }
}

void togglePresetMode() {
  setPresetMode(!presetSelectMode);
}

void setTunerMode(bool turnOn) {
  if (tunerModeActive == turnOn) {
    if (!turnOn) {
      sendMidiTarget(TUNER_MODE_TARGET, false);
    }
    return;
  }

  if (turnOn && presetSelectMode) {
    setPresetMode(false);
  }

  sendMidiTarget(TUNER_MODE_TARGET, turnOn);
  tunerModeActive = turnOn;
}

void toggleTunerMode() {
  setTunerMode(!tunerModeActive);
  updatePerformanceLEDs();
}

// ====================================================================== //
// ESTADO / MIDI DE EFEITOS
// ====================================================================== //
bool isAmpModeEffect(byte effect) {
  return effect == EFFECT_AMP_DRIVE || effect == EFFECT_GAIN_DRIVE || effect == EFFECT_GAIN_EXTRA;
}

void selectAmpMode(byte selectedEffect) {
  if (!isAmpModeEffect(selectedEffect)) return;

  sendMidiTarget(EFFECT_TARGETS[EFFECT_AMP_DRIVE], selectedEffect == EFFECT_AMP_DRIVE);
  effectState[EFFECT_AMP_DRIVE] = selectedEffect == EFFECT_AMP_DRIVE;

  sendMidiTarget(EFFECT_TARGETS[EFFECT_GAIN_DRIVE], selectedEffect == EFFECT_GAIN_DRIVE);
  effectState[EFFECT_GAIN_DRIVE] = selectedEffect == EFFECT_GAIN_DRIVE;

  sendMidiTarget(EFFECT_TARGETS[EFFECT_GAIN_EXTRA], selectedEffect == EFFECT_GAIN_EXTRA);
  effectState[EFFECT_GAIN_EXTRA] = selectedEffect == EFFECT_GAIN_EXTRA;

  setEffectState(EFFECT_AMP_CHANGE, false);
}

void setEffectState(byte effect, bool turnOn) {
  if (effect >= N_EFFECTS) return;

  if (isAmpModeEffect(effect) && turnOn) {
    selectAmpMode(effect);
    return;
  }

  if (effect == EFFECT_AMP_CHANGE && turnOn) {
    selectAmpMode(EFFECT_AMP_DRIVE);
  }

  if (effectState[effect] == turnOn) {
    return;
  }

  sendMidiTarget(EFFECT_TARGETS[effect], turnOn);
  effectState[effect] = turnOn;
}

void toggleEffect(byte effect) {
  if (effect >= N_EFFECTS) return;
  if (isAmpModeEffect(effect)) {
    selectAmpMode(effect);
    return;
  }

  setEffectState(effect, !effectState[effect]);
}

void toggleFootPrimary(byte foot) {
  if (foot >= N_BUTTONS) return;
  toggleEffect(FOOT_CONFIG[foot].primaryEffect);
}

void toggleFootSecondary(byte foot) {
  if (foot >= N_BUTTONS) return;
  toggleEffect(FOOT_CONFIG[foot].secondaryEffect);
}

void setFootHold(byte foot, bool turnOn) {
  if (foot >= N_BUTTONS) return;

  byte holdEffect = FOOT_CONFIG[foot].holdEffect;
  if (holdEffect >= N_EFFECTS) return;

  setEffectState(holdEffect, turnOn);
  holdEffectActive[foot] = turnOn;
}

// ====================================================================== //
// PRESETS COMO CENAS
// ====================================================================== //
void applyPresetScene(byte sceneIndex) {
  if (sceneIndex >= N_BANKS) return;
  if (!isPresetSelectableFoot(sceneIndex)) return;

  // Cancela qualquer clique pendente para nao disparar efeito apos escolher preset.
  for (byte foot = 0; foot < N_BUTTONS; foot++) {
    cancelPendingClick(foot);
    if (holdEffectActive[foot]) {
      setFootHold(foot, false);
    }
  }

  lastGlobalClickTime = 0;
  globalClickStartedWithTuner = false;
  globalClickStartedWithPreset = false;
  globalClickPrimaryFired = false;

  currentBank = sceneIndex;
  presetSelectMode = false;

  for (byte effect = 0; effect < N_EFFECTS; effect++) {
    byte desired = PRESET_SCENES[sceneIndex][effect];

    if (desired == SCENE_IGNORE) {
      continue;
    }

    setEffectState(effect, desired == SCENE_ON);
  }

  updatePerformanceLEDs();
}

void panicClean() {
  presetSelectMode = false;
  setTunerMode(false);
  lastGlobalClickTime = 0;
  globalClickStartedWithTuner = false;
  globalClickStartedWithPreset = false;
  globalClickPrimaryFired = false;

  for (byte foot = 0; foot < N_BUTTONS; foot++) {
    cancelPendingClick(foot);
    if (holdEffectActive[foot]) {
      holdEffectActive[foot] = false;
    }
  }

  for (byte effect = 0; effect < N_EFFECTS; effect++) {
    setEffectState(effect, false);
  }

  for (byte i = 0; i < N_BUTTONS; i++) {
    toggleVelocity[i] = 0;
  }

  clearAllLEDs();
}

// ====================================================================== //
// LEDS
// ====================================================================== //
void updatePerformanceLEDs() {
  clearAllLEDs();

  for (byte foot = 0; foot < N_BUTTONS; foot++) {
    byte role = FOOT_CONFIG[foot].role;

    if (role == ROLE_THREE_FUNCTION) {
      setLedState(FOOT_CONFIG[foot].led, isFootActive(foot));
    }
  }

  setLedState(FOOT_GLOBAL, presetSelectMode || tunerModeActive);

  if (buttonCState[FOOT_TAP_TEMPO] > 0) {
    setLedState(FOOT_TAP_TEMPO, HIGH);
  }
}

void updatePresetModeLEDs() {
  clearAllLEDs();

  // Global aceso = esta no modo preset.
  setLedState(FOOT_GLOBAL, HIGH);

  // Mostra o preset atual sem tomar o Foot 4, que segue Tap Tempo.
  if (currentBank >= 0 && currentBank < N_LEDS && isPresetSelectableFoot((byte)currentBank)) {
    setLedState(currentBank, HIGH);
  }

  if (buttonCState[FOOT_TAP_TEMPO] > 0) {
    setLedState(FOOT_TAP_TEMPO, HIGH);
  }
}

#endif
