import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';

function readIfExists(path) {
  return existsSync(path) ? readFileSync(path, 'utf8') : '';
}

const main = readIfExists('main.js');
const preload = readIfExists('preload.js');
const display = readIfExists('StomperAYRES_Foot_Display_TUNER_PREVIEW_v1.html');
const maxJs = readIfExists('max-for-live/stomperayres_bridge.js');
const maxpat = readIfExists('max-for-live/StomperAYRES_Ableton_Bridge.maxpat');
const packageJson = readIfExists('package.json');

test('electron listens for local Ableton bridge UDP messages', () => {
  assert.match(main, /const dgram = require\('node:dgram'\)/);
  assert.match(main, /parseAbletonBridgePacket/);
  assert.match(main, /const ABLETON_BRIDGE_PORT = 49152/);
  assert.match(main, /server\.bind\(ABLETON_BRIDGE_PORT,\s*'127\.0\.0\.1'\)/);
  assert.match(main, /webContents\.send\('ableton-state',\s*payload\)/);
});

test('preload exposes a safe Ableton bridge listener to the display', () => {
  assert.match(preload, /contextBridge\.exposeInMainWorld\('stomperBridge'/);
  assert.match(preload, /onAbletonState\(callback\)/);
  assert.match(preload, /ipcRenderer\.on\('ableton-state'/);
});

test('display renders Ableton bridge status and applies incoming tempo state', () => {
  assert.match(display, /id="abletonStatus"/);
  assert.match(display, /id="abletonDot"/);
  assert.match(display, /function applyAbletonState\(payload\)/);
  assert.match(display, /currentBpm\s*=\s*clampBpm\(payload\.tempo\)/);
  assert.match(display, /els\.subStatus\.textContent\s*=\s*`Ableton: \$\{trackName\}/);
  assert.match(display, /window\.stomperBridge\?\.onAbletonState\(applyAbletonState\)/);
});

test('Max for Live bridge polls LiveAPI and sends JSON over UDP', () => {
  assert.match(maxJs, /new LiveAPI\('live_set'\)/);
  assert.match(maxJs, /new LiveAPI\('live_set view'\)/);
  assert.match(maxJs, /var tempo = numberProperty\(song,\s*'tempo',\s*null\)/);
  assert.match(maxJs, /tempo:\s*tempo/);
  assert.match(maxJs, /selectedTrackName:\s*getNamedObjectProperty\(view,\s*'selected_track',\s*'name'\)/);
  assert.match(maxJs, /outlet\(\s*0,\s*'ableton_state'/);
  assert.match(maxpat, /udpsend 127\.0\.0\.1 49152/);
  assert.match(packageJson, /"preload\.js"/);
  assert.match(packageJson, /"ableton-bridge-packet\.js"/);
  assert.match(packageJson, /"max-for-live\/\*\*\/\*"/);
});

test('Max for Live bridge opens auto-enabled and has a display test trigger', () => {
  assert.match(maxJs, /function test\(\)/);
  assert.match(maxpat, /"text": "live\.thisdevice"/);
  assert.match(maxpat, /"text": "deferlow"/);
  assert.match(maxpat, /"text": "delay 250"/);
  assert.match(maxpat, /"text": "1"/);
  assert.match(maxpat, /"text": "test"/);
  assert.match(maxpat, /ableton_state tempo=124 isPlaying=1 track=Teste%20Bridge scene=Cena%201/);
  assert.match(maxpat, /AUTO ON/);
  assert.match(maxpat, /TEST DISPLAY/);
});

test('Max bridge ignores LiveAPI reads until the Live device context is ready', () => {
  assert.match(maxJs, /function ensureApis\(\) \{/);
  assert.match(maxJs, /catch \(_error\) \{/);
  assert.match(maxJs, /return false;/);
  assert.match(maxJs, /if \(!ensureApis\(\)\) return;/);
  assert.doesNotMatch(maxJs, /function loadbang\(\) \{\s*ensureApis\(\);\s*bang\(\);\s*\}/);
});
