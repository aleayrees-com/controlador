function cleanPacketText(message) {
  return message
    .toString('utf8')
    .replace(/[^\x20-\x7e]+/g, ' ')
    .trim();
}

function decodeValue(value) {
  if (!value) return '';
  try {
    return decodeURIComponent(value);
  } catch (_error) {
    return value;
  }
}

function parseBoolean(value) {
  return value === true || value === '1' || value === 'true' || value === 'play';
}

function parseKeyValuePacket(text) {
  const tokens = text.split(/\s+/);
  if (tokens[0] !== 'ableton_state') return null;

  const values = new Map();
  for (const token of tokens.slice(1)) {
    const separatorIndex = token.indexOf('=');
    if (separatorIndex <= 0) continue;
    values.set(token.slice(0, separatorIndex), token.slice(separatorIndex + 1));
  }

  const tempo = Number(values.get('tempo'));
  if (!Number.isFinite(tempo)) return null;

  return {
    type: 'ableton_state',
    tempo,
    isPlaying: parseBoolean(values.get('isPlaying')),
    selectedTrackName: decodeValue(values.get('track')),
    selectedSceneName: decodeValue(values.get('scene')),
  };
}

function parseJsonPacket(text) {
  const firstBrace = text.indexOf('{');
  const lastBrace = text.lastIndexOf('}');
  if (firstBrace < 0 || lastBrace <= firstBrace) return null;

  try {
    const payload = JSON.parse(text.slice(firstBrace, lastBrace + 1));
    return payload?.type === 'ableton_state' ? payload : null;
  } catch (_error) {
    return null;
  }
}

function parseAbletonBridgePacket(message) {
  const text = cleanPacketText(message);
  if (!text) return null;
  return parseJsonPacket(text) || parseKeyValuePacket(text);
}

module.exports = {
  parseAbletonBridgePacket,
};
