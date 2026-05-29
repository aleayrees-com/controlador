import test from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
const {
  detectPitch,
  frequencyToNote,
  getTunerState,
} = require('../tuner-core.js');

function sineBuffer(frequency, sampleRate = 48000, length = 8192) {
  const buffer = new Float32Array(length);
  for (let i = 0; i < buffer.length; i += 1) {
    buffer[i] = Math.sin((Math.PI * 2 * frequency * i) / sampleRate) * 0.82;
  }
  return buffer;
}

function harmonicInstrumentBuffer(frequency, options = {}) {
  const sampleRate = options.sampleRate || 48000;
  const length = options.length || 32768;
  const fundamentalGain = options.fundamentalGain ?? 0.28;
  const harmonics = options.harmonics || [
    [2, 0.88],
    [3, 0.36],
    [4, 0.18],
  ];
  const noiseGain = options.noiseGain ?? 0.012;
  const decay = options.decay ?? 0.22;
  const buffer = new Float32Array(length);

  for (let i = 0; i < buffer.length; i += 1) {
    const t = i / sampleRate;
    const envelope = 1 - (decay * (i / buffer.length));
    let sample = Math.sin((Math.PI * 2 * frequency * t) + 0.08) * fundamentalGain;
    for (const [multiple, gain] of harmonics) {
      sample += Math.sin((Math.PI * 2 * frequency * multiple * t) + (multiple * 0.17)) * gain;
    }
    const deterministicNoise = Math.sin(i * 12.9898) * Math.sin(i * 78.233) * noiseGain;
    buffer[i] = (sample + deterministicNoise) * envelope * 0.55;
  }

  return buffer;
}

test('frequencyToNote maps concert A to A4 with zero cents', () => {
  const note = frequencyToNote(440);

  assert.equal(note.name, 'A');
  assert.equal(note.octave, 4);
  assert.equal(note.label, 'A4');
  assert.equal(note.cents, 0);
  assert.equal(note.inTune, true);
});

test('frequencyToNote maps low E guitar string to E2', () => {
  const note = frequencyToNote(82.4069);

  assert.equal(note.name, 'E');
  assert.equal(note.octave, 2);
  assert.equal(note.label, 'E2');
  assert.ok(Math.abs(note.cents) <= 1);
});

test('frequencyToNote reports sharp cents for a high A4', () => {
  const note = frequencyToNote(445);

  assert.equal(note.label, 'A4');
  assert.ok(note.cents > 0);
  assert.ok(note.cents >= 19 && note.cents <= 20);
  assert.equal(note.direction, 'sharp');
});

test('detectPitch returns null for silence', () => {
  const result = detectPitch(new Float32Array(4096), 48000);

  assert.equal(result, null);
});

test('detectPitch detects A4 from a clean guitar-like monophonic signal', () => {
  const result = detectPitch(sineBuffer(440), 48000);

  assert.ok(result);
  assert.ok(Math.abs(result.frequency - 440) < 1.5);
  assert.ok(result.clarity > 0.7);
});

test('getTunerState combines pitch detection with nearest note data', () => {
  const state = getTunerState(sineBuffer(110), 48000);

  assert.equal(state.active, true);
  assert.equal(state.note.label, 'A2');
  assert.ok(Math.abs(state.frequency - 110) < 1.5);
});

test('detectPitch locks onto low B0 bass instead of the octave harmonic', () => {
  const result = detectPitch(harmonicInstrumentBuffer(30.8677, {
    fundamentalGain: 0.18,
    harmonics: [
      [2, 0.95],
      [3, 0.34],
      [4, 0.2],
    ],
  }), 48000);

  assert.ok(result);
  assert.ok(Math.abs(result.frequency - 30.8677) < 0.8);
  assert.ok(result.confidence >= 0.55);
});

test('getTunerState supports bass and guitar range down to B0 by default', () => {
  const state = getTunerState(harmonicInstrumentBuffer(41.2034, {
    fundamentalGain: 0.2,
    harmonics: [
      [2, 0.9],
      [3, 0.42],
      [5, 0.16],
    ],
  }), 48000);

  assert.equal(state.active, true);
  assert.equal(state.note.label, 'E1');
  assert.ok(Math.abs(state.frequency - 41.2034) < 0.9);
  assert.ok(state.confidence >= 0.55);
});

test('detectPitch avoids octave jumps on harmonic-rich guitar E2', () => {
  const result = detectPitch(harmonicInstrumentBuffer(82.4069, {
    fundamentalGain: 0.16,
    harmonics: [
      [2, 1.0],
      [3, 0.4],
      [4, 0.25],
      [6, 0.12],
    ],
  }), 48000);

  assert.ok(result);
  assert.ok(Math.abs(result.frequency - 82.4069) < 1.2);
  assert.ok(result.confidence >= 0.55);
});
