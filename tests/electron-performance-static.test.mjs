import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const main = readFileSync('main.js', 'utf8');
const display = readFileSync('StomperAYRES_Foot_Display_TUNER_PREVIEW_v1.html', 'utf8');
const handleTapStart = display.indexOf('function handleTap(value) {');
const handleTapSection = display.slice(
  handleTapStart,
  display.indexOf('function tunerAvailable', handleTapStart),
);
const applyAbletonStart = display.indexOf('function applyAbletonState(payload) {');
const applyAbletonSection = display.slice(
  applyAbletonStart,
  display.indexOf('async function connectMIDI', applyAbletonStart),
);
const bootStart = display.indexOf('function boot() {');
const bootSection = display.slice(
  bootStart,
  display.indexOf('boot();', bootStart),
);

test('electron disables hardware acceleration for the static foot display', () => {
  const disableIndex = main.indexOf('app.disableHardwareAcceleration()');
  const readyIndex = main.indexOf('app.whenReady()');

  assert.ok(disableIndex >= 0, 'main.js should call app.disableHardwareAcceleration()');
  assert.ok(readyIndex >= 0, 'main.js should still use app.whenReady()');
  assert.ok(disableIndex < readyIndex, 'hardware acceleration must be disabled before app.whenReady()');
});

test('display avoids expensive always-on GPU compositing effects', () => {
  assert.match(display, /screenPulse:\s*false/);
  assert.doesNotMatch(display, /backdrop-filter/);
  assert.doesNotMatch(display, /mix-blend-mode/);
  assert.doesNotMatch(display, /mask-image/);
  assert.doesNotMatch(display, /void\s+document\.[a-zA-Z.]+\.offsetWidth/);
});

test('tuner reads audio at a capped visual frame rate instead of full refresh rate', () => {
  assert.match(display, /TUNER_FRAME_INTERVAL_MS\s*=\s*50/);
  assert.match(display, /tuner\.lastFrameAt/);
  assert.match(display, /now\s*-\s*tuner\.lastFrameAt\s*<\s*TUNER_FRAME_INTERVAL_MS/);
});

test('display does not run the BPM pulse timer while idle or stopped', () => {
  assert.match(display, /let abletonIsPlaying\s*=\s*false/);
  assert.match(display, /let lastTempoForPulse\s*=\s*currentBpm/);
  assert.match(display, /function stopTempo\(\)/);
  assert.match(display, /clearInterval\(tempoTimer\)/);
  assert.match(handleTapSection, /pulseScreen\(\)/);
  assert.doesNotMatch(handleTapSection, /startTempo\(/);
  assert.match(applyAbletonSection, /const shouldRestartTempo\s*=/);
  assert.match(applyAbletonSection, /if \(payload\.isPlaying\)[\s\S]*startTempo\(true\)[\s\S]*else[\s\S]*stopTempo\(\)/);
  assert.doesNotMatch(bootSection, /startTempo\(/);
});

test('tap tempo pulse animates the whole tap card only', () => {
  assert.match(display, /tapCard\.animate\(\[/);
  assert.match(display, /background:\s*"rgba\(245,\s*158,\s*11,\s*\.18\)"/);
  assert.match(display, /boxShadow:\s*"0 0 0 2px rgba\(245,\s*158,\s*11,\s*\.55\) inset"/);
  assert.doesNotMatch(display, /document\.body\.animate/);
});
