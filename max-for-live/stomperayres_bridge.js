autowatch = 1;
outlets = 1;

var song = null;
var view = null;

function ensureApis() {
  try {
    if (!song) song = new LiveAPI('live_set');
    if (!view) view = new LiveAPI('live_set view');
    return Boolean(song && view);
  } catch (_error) {
    song = null;
    view = null;
    return false;
  }
}

function firstValue(value, fallback) {
  if (value === null || value === undefined) return fallback;
  if (value instanceof Array) return value.length ? value[0] : fallback;
  return value;
}

function numberProperty(api, propertyName, fallback) {
  if (!ensureApis()) return fallback;
  try {
    var value = Number(firstValue(api.get(propertyName), fallback));
    return isFinite(value) ? value : fallback;
  } catch (_error) {
    return fallback;
  }
}

function stringProperty(api, propertyName, fallback) {
  if (!ensureApis()) return fallback || '';
  try {
    var value = firstValue(api.get(propertyName), fallback || '');
    return value === null || value === undefined ? (fallback || '') : String(value);
  } catch (_error) {
    return fallback || '';
  }
}

function objectIdFromProperty(api, propertyName) {
  if (!ensureApis()) return 0;
  try {
    var value = api.get(propertyName);
    if (value instanceof Array && value.length >= 2 && value[0] === 'id') return Number(value[1]);
    return 0;
  } catch (_error) {
    return 0;
  }
}

function getNamedObjectProperty(api, objectPropertyName, targetPropertyName) {
  var objectId = objectIdFromProperty(api, objectPropertyName);
  if (!objectId) return '';

  var target = new LiveAPI('id ' + objectId);
  return stringProperty(target, targetPropertyName, '');
}

function encodeBridgeValue(value) {
  return String(value || '')
    .replace(/%/g, '%25')
    .replace(/\s+/g, '%20');
}

function sendPayload(payload) {
  outlet(
    0,
    'ableton_state',
    'tempo=' + payload.tempo,
    'isPlaying=' + (payload.isPlaying ? 1 : 0),
    'track=' + encodeBridgeValue(payload.selectedTrackName),
    'scene=' + encodeBridgeValue(payload.selectedSceneName)
  );
}

function test() {
  sendPayload({
    type: 'ableton_state',
    tempo: 124,
    isPlaying: true,
    currentSongTime: 0,
    signatureNumerator: 4,
    signatureDenominator: 4,
    selectedTrackName: 'Teste Bridge',
    selectedSceneName: 'Cena 1',
  });
}

function bang() {
  if (!ensureApis()) return;

  var tempo = numberProperty(song, 'tempo', null);
  if (!tempo || tempo < 20) return;

  var payload = {
    type: 'ableton_state',
    tempo: tempo,
    isPlaying: numberProperty(song, 'is_playing') > 0,
    currentSongTime: numberProperty(song, 'current_song_time'),
    signatureNumerator: numberProperty(song, 'signature_numerator', 4),
    signatureDenominator: numberProperty(song, 'signature_denominator', 4),
    selectedTrackName: getNamedObjectProperty(view, 'selected_track', 'name'),
    selectedSceneName: getNamedObjectProperty(view, 'selected_scene', 'name'),
  };

  sendPayload(payload);
}

function loadbang() {
  // Max for Live initializes LiveAPI after loadbang; live.thisdevice starts polling.
}
