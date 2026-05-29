import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const display = readFileSync('StomperAYRES_Foot_Display_TUNER_PREVIEW_v1.html', 'utf8');

test('display maps confirmed global preset MIDI to CC53 channel 1', () => {
  assert.match(display, /id:\s*"global"[\s\S]*secondary:\s*\{\s*label:\s*"Preset Mode",\s*cc:\s*53,\s*channel:\s*1\s*\}/);
});

test('display maps tuner MIDI to CC66 channel 1', () => {
  assert.match(display, /tuner:\s*\{\s*label:\s*"Tuner \/ Mute",\s*foot:\s*8,\s*cc:\s*66,\s*channel:\s*1\s*\}/);
  assert.match(display, /id:\s*"global"[\s\S]*primary:\s*\{\s*label:\s*"Tuner \/ Mute",\s*cc:\s*66,\s*channel:\s*1\s*\}/);
  assert.match(display, /states\.global\.primary\s*=\s*tuner\.enabled/);
});

test('display offers Fine, Coarse, and Strobe tuner layouts', () => {
  assert.match(display, /id="tunerTypeSelect"/);
  assert.match(display, /<option value="fine">Fine<\/option>/);
  assert.match(display, /<option value="coarse">Coarse<\/option>/);
  assert.match(display, /<option value="strobe">Strobe<\/option>/);
  assert.match(display, /class="tuner-coarse-bars"/);
  assert.match(display, /class="tuner-strobe-strip"/);
  assert.match(display, /function setTunerType\(type\)/);
});

test('display persists tuner layout preference and renders each mode differently', () => {
  assert.match(display, /TUNER_TYPE_KEY\s*=\s*"stomperAYRESFootDisplay\.tunerType\.v1"/);
  assert.match(display, /const TUNER_TYPES\s*=\s*\["fine",\s*"coarse",\s*"strobe"\]/);
  assert.match(display, /type:\s*"fine"/);
  assert.match(display, /localStorage\.getItem\(TUNER_TYPE_KEY\)/);
  assert.match(display, /localStorage\.setItem\(TUNER_TYPE_KEY,\s*tuner\.type\)/);
  assert.match(display, /document\.body\.dataset\.tunerType\s*=\s*tuner\.type/);
  assert.match(display, /els\.tunerTypeSelect\.addEventListener\("change",\s*\(\)\s*=>\s*setTunerType\(els\.tunerTypeSelect\.value\)\)/);
  assert.match(display, /updateCoarseMeter\(cents,\s*absCents\)/);
  assert.match(display, /updateStrobeMeter\(state\.note\.cents,\s*absCents\)/);
});

test('display keeps the last tuner note visible through short signal gaps', () => {
  assert.match(display, /const TUNER_HOLD_MS\s*=\s*1200/);
  assert.match(display, /lastStableState:\s*null/);
  assert.match(display, /lastStableAt:\s*0/);
  assert.match(display, /function getDisplayTunerState\(state,\s*now\s*=\s*performance\.now\(\)\)/);
  assert.match(display, /\(now\s*-\s*tuner\.lastStableAt\)\s*<=\s*TUNER_HOLD_MS/);
  assert.match(display, /held:\s*true/);
});

test('display uses a softer tuner input gate for guitar interface signal', () => {
  assert.match(display, /const TUNER_RMS_THRESHOLD\s*=\s*0\.006/);
  assert.match(display, /const TUNER_CLARITY_THRESHOLD\s*=\s*0\.42/);
  assert.match(display, /rmsThreshold:\s*TUNER_RMS_THRESHOLD/);
  assert.match(display, /clarityThreshold:\s*TUNER_CLARITY_THRESHOLD/);
});

test('display uses pro guitar and bass tuner range with confidence readout', () => {
  assert.match(display, /const TUNER_MIN_FREQUENCY\s*=\s*25/);
  assert.match(display, /const TUNER_MAX_FREQUENCY\s*=\s*1400/);
  assert.match(display, /minFrequency:\s*TUNER_MIN_FREQUENCY/);
  assert.match(display, /maxFrequency:\s*TUNER_MAX_FREQUENCY/);
  assert.match(display, /const confidence\s*=\s*state\.confidence\s*\?\?\s*state\.clarity/);
  assert.match(display, /confianca\s*\$\{\(confidence\s*\*\s*100\)\.toFixed\(0\)\}%/);
});

test('display hides hold actions while keeping hold MIDI mapping internal', () => {
  assert.match(display, /hold:\s*\{\s*label:\s*"Amp Hold",\s*cc:\s*60,\s*channel:\s*1\s*\}/);
  assert.match(display, /states\[effect\.id\]\s*=\s*\{\s*primary:\s*false,\s*secondary:\s*false,\s*hold:\s*false,\s*lastValue:\s*0\s*\}/);
  assert.match(display, /if \(effect\.hold && effect\.hold\.cc === cc && effect\.hold\.channel === channel\) return \{ effect,\s*slot:\s*"hold" \}/);
  assert.match(display, /id:\s*"amp_drive"[\s\S]*showHold:\s*false/);
  assert.match(display, /id:\s*"gain_boost"[\s\S]*showHold:\s*false/);
  assert.match(display, /const showHold\s*=\s*effect\.hold && effect\.showHold !== false/);
  assert.match(display, /const thirdRow\s*=\s*showHold/);
  assert.match(display, /\$\{thirdRow\}/);
  assert.match(display, /on-hold/);
  assert.match(display, /hold-on/);
  assert.match(display, /label:\s*"FX Hold"/);
  assert.match(display, /label:\s*"Feedback Hold"/);
  assert.match(display, /label:\s*"Freeze Hold"/);
  assert.match(display, /label:\s*"POG Hold"/);
  assert.match(display, /label:\s*"Panic \/ Clean"/);
});

test('display names the Nolly amp roles without exposing the hidden hold row', () => {
  assert.match(display, /primary:\s*\{\s*label:\s*"Clean base",\s*cc:\s*46,\s*channel:\s*1\s*\}/);
  assert.match(display, /secondary:\s*\{\s*label:\s*"OD1",\s*cc:\s*56,\s*channel:\s*1\s*\}/);
  assert.match(display, /primary:\s*\{\s*label:\s*"Rhythm amp",\s*cc:\s*47,\s*channel:\s*1\s*\}/);
  assert.match(display, /secondary:\s*\{\s*label:\s*"Lead amp",\s*cc:\s*57,\s*channel:\s*1\s*\}/);
  assert.doesNotMatch(display, /label:\s*"Drive base"/);
  assert.doesNotMatch(display, /label:\s*"Amp channel"/);
  assert.doesNotMatch(display, /label:\s*"Gain boost"/);
  assert.doesNotMatch(display, /label:\s*"Gain extra"/);
});
