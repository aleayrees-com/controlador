import test from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
const { parseAbletonBridgePacket } = require('../ableton-bridge-packet.js');

test('parses JSON packets sent by manual bridge tests', () => {
  const packet = Buffer.from(JSON.stringify({
    type: 'ableton_state',
    tempo: 123.5,
    isPlaying: true,
    selectedTrackName: 'Teste Bridge',
    selectedSceneName: 'Cena 1',
  }));

  assert.deepEqual(parseAbletonBridgePacket(packet), {
    type: 'ableton_state',
    tempo: 123.5,
    isPlaying: true,
    selectedTrackName: 'Teste Bridge',
    selectedSceneName: 'Cena 1',
  });
});

test('parses simple Max UDP key-value packets with control-byte padding', () => {
  const packet = Buffer.from('\0ableton_state tempo=124 isPlaying=1 track=Teste%20Bridge scene=Cena%201\0');

  assert.deepEqual(parseAbletonBridgePacket(packet), {
    type: 'ableton_state',
    tempo: 124,
    isPlaying: true,
    selectedTrackName: 'Teste Bridge',
    selectedSceneName: 'Cena 1',
  });
});

test('ignores malformed bridge packets', () => {
  assert.equal(parseAbletonBridgePacket(Buffer.from('hello')), null);
});
