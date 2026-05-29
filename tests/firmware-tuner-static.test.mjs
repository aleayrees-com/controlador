import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const firmwareDir = 'OpenMIDIStomper_Ale_Performance_v2_3_3Actions/_openMIDIStomper_v2';
const config = readFileSync(`${firmwareDir}/PerformanceConfig.h`, 'utf8');
const engine = readFileSync(`${firmwareDir}/PerformanceEngine.h`, 'utf8');
const globalReleaseStart = engine.indexOf('void handleGlobalRelease(byte foot) {');
const globalReleaseSection = engine.slice(
  globalReleaseStart,
  engine.indexOf('void setPresetMode', globalReleaseStart),
);
const releaseStart = engine.indexOf('void performanceOnRelease(byte foot) {');
const releaseSection = engine.slice(
  releaseStart,
  engine.indexOf('void handlePendingSingleClicks', releaseStart),
);
const pendingSingleStart = engine.indexOf('void handlePendingSingleClicks() {');
const pendingSingleSection = engine.slice(
  pendingSingleStart,
  engine.indexOf('void handlePendingGlobalClick', pendingSingleStart),
);
const cancelPendingStart = engine.indexOf('void cancelPendingClick(byte foot) {');
const cancelPendingSection = engine.slice(
  cancelPendingStart,
  engine.indexOf('// ====================================================================== //\r\n// FOOT 4', cancelPendingStart),
);
const pendingGlobalStart = engine.indexOf('void handlePendingGlobalClick() {');
const pendingGlobalSection = engine.slice(
  pendingGlobalStart,
  engine.indexOf('void cancelPendingClick', pendingGlobalStart),
);
const globalPressStart = engine.indexOf('void performanceOnPress(byte foot) {');
const globalPressSection = engine.slice(
  globalPressStart,
  engine.indexOf('void performanceOnHold', globalPressStart),
);
const togglePresetStart = engine.indexOf('void togglePresetMode() {');
const togglePresetSection = engine.slice(
  togglePresetStart,
  engine.indexOf('void setTunerMode', togglePresetStart),
);
const setPresetStart = engine.indexOf('void setPresetMode(bool turnOn) {');
const setPresetSection = engine.slice(
  setPresetStart,
  engine.indexOf('void togglePresetMode', setPresetStart),
);
const tapPressStart = engine.indexOf('void handleTapPress() {');
const tapPressSection = engine.slice(
  tapPressStart,
  engine.indexOf('void handleTapRelease', tapPressStart),
);
const tapReleaseStart = engine.indexOf('void handleTapRelease() {');
const tapReleaseSection = engine.slice(
  tapReleaseStart,
  engine.indexOf('// ====================================================================== //\r\n// FOOT 8', tapReleaseStart),
);
const setEffectStateStart = engine.indexOf('void setEffectState(byte effect, bool turnOn) {');
const setEffectStateSection = engine.slice(
  setEffectStateStart,
  engine.indexOf('void toggleEffect', setEffectStateStart),
);
const toggleEffectStart = engine.indexOf('void toggleEffect(byte effect) {');
const toggleEffectSection = engine.slice(
  toggleEffectStart,
  engine.indexOf('void toggleFootPrimary', toggleEffectStart),
);

test('firmware declares a dedicated tuner mute MIDI target on CC66 channel 1', () => {
  assert.match(config, /TUNER_MODE_TARGET\s*=\s*\{\s*CC,\s*0,\s*66,\s*127,\s*0\s*\}/);
});

test('global foot declares a visible MIDI target for confirmed preset toggles', () => {
  assert.match(config, /GLOBAL_PRESET_TARGET\s*=\s*\{\s*CC,\s*0,\s*53,\s*127,\s*0\s*\}/);
});

test('tap tempo sends one MIDI tap on press and no MIDI on release', () => {
  assert.match(tapPressSection, /sendMidiTarget\(TAP_TEMPO_TARGET,\s*true\)/);
  assert.match(tapPressSection, /setLedState\(FOOT_TAP_TEMPO,\s*HIGH\)/);
  assert.doesNotMatch(tapReleaseSection, /sendMidiTarget\(TAP_TEMPO_TARGET/);
  assert.match(tapReleaseSection, /setLedState\(FOOT_TAP_TEMPO,\s*LOW\)/);
});

test('all double click gestures use the same 650ms window', () => {
  assert.match(config, /SINGLE_CLICK_CONFIRM_MS\s+325/);
  assert.match(config, /DOUBLE_CLICK_WINDOW_MS\s+650/);
  assert.match(config, /GLOBAL_SINGLE_CLICK_CONFIRM_MS\s+325/);
  assert.match(config, /GLOBAL_DOUBLE_CLICK_WINDOW_MS\s+650/);
  assert.match(engine, /\(now - lastGlobalClickTime\)\s*<=\s*GLOBAL_DOUBLE_CLICK_WINDOW_MS/);
});

test('three-function foot confirms primary at 325ms but keeps double click open until 650ms', () => {
  assert.match(engine, /singleClickPrimaryFired\[N_BUTTONS\]\s*=\s*\{\s*false\s*\}/);
  assert.match(engine, /singleClickPrimaryPreviousState\[N_BUTTONS\]\s*=\s*\{\s*false\s*\}/);
  assert.match(pendingSingleSection, /elapsed\s*>=\s*SINGLE_CLICK_CONFIRM_MS/);
  assert.match(pendingSingleSection, /singleClickPrimaryPreviousState\[foot\]\s*=\s*effectState\[FOOT_CONFIG\[foot\]\.primaryEffect\]/);
  assert.match(pendingSingleSection, /!singleClickPrimaryFired\[foot\][\s\S]*toggleFootPrimary\(foot\)[\s\S]*singleClickPrimaryFired\[foot\]\s*=\s*true/);
  assert.match(pendingSingleSection, /elapsed\s*>\s*DOUBLE_CLICK_WINDOW_MS[\s\S]*cancelPendingClick\(foot\)/);
  assert.match(releaseSection, /singleClickPrimaryFired\[foot\][\s\S]*setEffectState\(FOOT_CONFIG\[foot\]\.primaryEffect,\s*singleClickPrimaryPreviousState\[foot\]\)[\s\S]*cancelPendingClick\(foot\)[\s\S]*toggleFootSecondary\(foot\)/);
  assert.match(cancelPendingSection, /singleClickPrimaryFired\[foot\]\s*=\s*false/);
  assert.match(cancelPendingSection, /singleClickPrimaryPreviousState\[foot\]\s*=\s*false/);
});

test('global foot confirms tuner at 325ms but can still convert late double click to preset by 650ms', () => {
  assert.match(engine, /void handlePendingGlobalClick\(\)/);
  assert.match(engine, /void performanceLoop\(\)\s*\{[\s\S]*handlePendingSingleClicks\(\);[\s\S]*handlePendingGlobalClick\(\);[\s\S]*\}/);
  assert.match(engine, /boolean globalClickPrimaryFired\s*=\s*false/);
  assert.match(engine, /boolean globalClickStartedWithPreset\s*=\s*false/);
  assert.match(pendingGlobalSection, /elapsed\s*>=\s*GLOBAL_SINGLE_CLICK_CONFIRM_MS/);
  assert.match(pendingGlobalSection, /!globalClickPrimaryFired[\s\S]*setTunerMode\(!globalClickStartedWithTuner\)[\s\S]*globalClickPrimaryFired\s*=\s*true/);
  assert.match(pendingGlobalSection, /elapsed\s*>\s*GLOBAL_DOUBLE_CLICK_WINDOW_MS[\s\S]*lastGlobalClickTime\s*=\s*0/);
  assert.match(globalReleaseSection, /globalClickPrimaryFired[\s\S]*setTunerMode\(false\)[\s\S]*setPresetMode\(globalClickStartedWithPreset\)[\s\S]*togglePresetMode\(\)/);
  assert.doesNotMatch(globalReleaseSection, /presetSelectMode\s*=\s*false/);
  assert.match(setPresetSection, /sendMidiTarget\(GLOBAL_PRESET_TARGET,\s*presetSelectMode\)/);
  assert.match(togglePresetSection, /setPresetMode\(!presetSelectMode\)/);
  assert.doesNotMatch(globalPressSection, /sendMidiTarget\(GLOBAL_PRESET_TARGET/);
  assert.doesNotMatch(globalReleaseSection, /sendMidiTarget\(GLOBAL_PRESET_TARGET/);
});

test('global foot uses confirmed single click for tuner and double click for preset', () => {
  assert.match(engine, /lastGlobalClickTime/);
  assert.match(engine, /globalClickStartedWithTuner/);
  assert.match(pendingGlobalSection, /setTunerMode\(!globalClickStartedWithTuner\)/);
  assert.match(globalReleaseSection, /togglePresetMode\(\)/);
});

test('panic clean forces tuner mute off', () => {
  assert.match(engine, /void panicClean\(\)[\s\S]*setTunerMode\(false\)/);
});

test('amp mode foots are exclusive and OD1 forces clean amp first', () => {
  assert.match(config, /EFFECT_AMP_DRIVE,[\s\S]*EFFECT_AMP_CHANGE,[\s\S]*EFFECT_GAIN_DRIVE,[\s\S]*EFFECT_GAIN_EXTRA/);
  assert.match(config, /\{\s*CC,\s*0,\s*46,\s*127,\s*0\s*\}\s*,\s*\/\/ EFFECT_AMP_DRIVE/);
  assert.match(config, /\{\s*CC,\s*0,\s*56,\s*127,\s*0\s*\}\s*,\s*\/\/ EFFECT_AMP_CHANGE/);
  assert.match(config, /\{\s*CC,\s*0,\s*47,\s*127,\s*0\s*\}\s*,\s*\/\/ EFFECT_GAIN_DRIVE/);
  assert.match(config, /\{\s*CC,\s*0,\s*57,\s*127,\s*0\s*\}\s*,\s*\/\/ EFFECT_GAIN_EXTRA/);
  assert.match(engine, /bool isAmpModeEffect\(byte effect\)/);
  assert.match(engine, /void selectAmpMode\(byte selectedEffect\)/);
  assert.match(toggleEffectSection, /isAmpModeEffect\(effect\)[\s\S]*selectAmpMode\(effect\)[\s\S]*return/);
  assert.match(setEffectStateSection, /isAmpModeEffect\(effect\)\s*&&\s*turnOn[\s\S]*selectAmpMode\(effect\)[\s\S]*return/);
  assert.match(setEffectStateSection, /effect\s*==\s*EFFECT_AMP_CHANGE\s*&&\s*turnOn[\s\S]*selectAmpMode\(EFFECT_AMP_DRIVE\)/);
});
