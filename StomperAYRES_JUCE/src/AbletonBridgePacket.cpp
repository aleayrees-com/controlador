#include "AbletonBridgePacket.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <map>
#include <regex>
#include <sstream>

namespace stomper {
namespace {

std::string cleanPacketText(std::string_view message) {
  std::string cleaned;
  cleaned.reserve(message.size());
  for (const auto ch : message) {
    const auto value = static_cast<unsigned char>(ch);
    cleaned.push_back(value >= 0x20 && value <= 0x7e ? static_cast<char>(value) : ' ');
  }

  const auto start = cleaned.find_first_not_of(" \t\r\n");
  if (start == std::string::npos) {
    return {};
  }
  const auto end = cleaned.find_last_not_of(" \t\r\n");
  return cleaned.substr(start, end - start + 1);
}

int hexValue(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

std::string decodeValue(std::string value) {
  std::string decoded;
  decoded.reserve(value.size());
  for (std::size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '%' && i + 2 < value.size()) {
      const int hi = hexValue(value[i + 1]);
      const int lo = hexValue(value[i + 2]);
      if (hi >= 0 && lo >= 0) {
        decoded.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    decoded.push_back(value[i] == '+' ? ' ' : value[i]);
  }
  return decoded;
}

bool parseBoolean(const std::string& value) {
  return value == "1" || value == "true" || value == "play";
}

std::optional<double> parseDouble(const std::string& value) {
  double parsed = 0.0;
  const auto* begin = value.data();
  const auto* end = value.data() + value.size();
  const auto [ptr, ec] = std::from_chars(begin, end, parsed);
  if (ec != std::errc{} || ptr != end) {
    return std::nullopt;
  }
  return parsed;
}

std::string jsonStringValue(const std::string& text, const std::string& key) {
  const std::regex pattern("\"" + key + "\"\\s*:\\s*\"([^\"]*)\"");
  std::smatch match;
  return std::regex_search(text, match, pattern) ? match[1].str() : "";
}

std::optional<double> jsonNumberValue(const std::string& text, const std::string& key) {
  const std::regex pattern("\"" + key + "\"\\s*:\\s*(-?[0-9]+(?:\\.[0-9]+)?)");
  std::smatch match;
  if (!std::regex_search(text, match, pattern)) {
    return std::nullopt;
  }
  return parseDouble(match[1].str());
}

bool jsonBoolValue(const std::string& text, const std::string& key) {
  const std::regex pattern("\"" + key + "\"\\s*:\\s*(true|false|1|0)");
  std::smatch match;
  return std::regex_search(text, match, pattern) && (match[1].str() == "true" || match[1].str() == "1");
}

std::optional<AbletonState> parseJsonPacket(const std::string& text) {
  const auto firstBrace = text.find('{');
  const auto lastBrace = text.rfind('}');
  if (firstBrace == std::string::npos || lastBrace <= firstBrace) {
    return std::nullopt;
  }

  const auto json = text.substr(firstBrace, lastBrace - firstBrace + 1);
  if (json.find("\"type\"") == std::string::npos || json.find("ableton_state") == std::string::npos) {
    return std::nullopt;
  }

  const auto tempo = jsonNumberValue(json, "tempo");
  if (!tempo) {
    return std::nullopt;
  }

  AbletonState state;
  state.tempo = *tempo;
  state.isPlaying = jsonBoolValue(json, "isPlaying");
  state.selectedTrackName = jsonStringValue(json, "selectedTrackName");
  state.selectedSceneName = jsonStringValue(json, "selectedSceneName");
  return state;
}

std::optional<AbletonTunerState> parseJsonTunerPacket(const std::string& text) {
  const auto firstBrace = text.find('{');
  const auto lastBrace = text.rfind('}');
  if (firstBrace == std::string::npos || lastBrace <= firstBrace) {
    return std::nullopt;
  }

  const auto json = text.substr(firstBrace, lastBrace - firstBrace + 1);
  if (json.find("\"type\"") == std::string::npos || json.find("ableton_tuner") == std::string::npos) {
    return std::nullopt;
  }

  AbletonTunerState state;
  state.active = jsonBoolValue(json, "active");
  state.frequency = jsonNumberValue(json, "frequency").value_or(0.0);
  state.level = jsonNumberValue(json, "level").value_or(0.0);
  state.confidence = jsonNumberValue(json, "confidence").value_or(state.active ? 1.0 : 0.0);
  state.sourceName = jsonStringValue(json, "sourceName");
  if (state.sourceName.empty()) {
    state.sourceName = jsonStringValue(json, "source");
  }
  return state;
}

std::optional<AbletonDevicesState> parseJsonDevicesPacket(const std::string& text) {
  const auto firstBrace = text.find('{');
  const auto lastBrace = text.rfind('}');
  if (firstBrace == std::string::npos || lastBrace <= firstBrace) {
    return std::nullopt;
  }

  const auto json = text.substr(firstBrace, lastBrace - firstBrace + 1);
  if (json.find("\"type\"") == std::string::npos || json.find("ableton_devices") == std::string::npos) {
    return std::nullopt;
  }

  AbletonDevicesState state;
  state.selectedTrackName = jsonStringValue(json, "selectedTrackName");
  if (state.selectedTrackName.empty()) {
    state.selectedTrackName = jsonStringValue(json, "track");
  }
  state.fx = jsonBoolValue(json, "fx");
  state.ampClean = jsonBoolValue(json, "ampClean");
  state.ampLead = jsonBoolValue(json, "ampLead");
  state.delayB = jsonBoolValue(json, "delayB");
  state.reverb1 = jsonBoolValue(json, "reverb1");
  state.reverb2 = jsonBoolValue(json, "reverb2");
  return state;
}

std::optional<AbletonState> parseKeyValuePacket(const std::string& text) {
  std::istringstream stream(text);
  std::string token;
  stream >> token;
  if (token != "ableton_state") {
    return std::nullopt;
  }

  std::map<std::string, std::string> values;
  while (stream >> token) {
    const auto separator = token.find('=');
    if (separator == std::string::npos || separator == 0) {
      continue;
    }
    values[token.substr(0, separator)] = token.substr(separator + 1);
  }

  const auto tempoIt = values.find("tempo");
  if (tempoIt == values.end()) {
    return std::nullopt;
  }
  const auto tempo = parseDouble(tempoIt->second);
  if (!tempo) {
    return std::nullopt;
  }

  AbletonState state;
  state.tempo = *tempo;
  state.isPlaying = parseBoolean(values["isPlaying"]);
  state.selectedTrackName = decodeValue(values["track"]);
  state.selectedSceneName = decodeValue(values["scene"]);
  return state;
}

std::optional<AbletonDevicesState> parseKeyValueDevicesPacket(const std::string& text) {
  std::istringstream stream(text);
  std::string token;
  stream >> token;
  if (token != "ableton_devices") {
    return std::nullopt;
  }

  std::map<std::string, std::string> values;
  while (stream >> token) {
    const auto separator = token.find('=');
    if (separator == std::string::npos || separator == 0) {
      continue;
    }
    values[token.substr(0, separator)] = token.substr(separator + 1);
  }

  AbletonDevicesState state;
  state.selectedTrackName = decodeValue(values["track"]);
  state.fx = parseBoolean(values["fx"]);
  state.ampClean = parseBoolean(values["ampClean"]);
  state.ampLead = parseBoolean(values["ampLead"]);
  state.delayB = parseBoolean(values["delayB"]);
  state.reverb1 = parseBoolean(values["reverb1"]);
  state.reverb2 = parseBoolean(values["reverb2"]);
  return state;
}

std::optional<AbletonTunerState> parseKeyValueTunerPacket(const std::string& text) {
  std::istringstream stream(text);
  std::string token;
  stream >> token;
  if (token != "ableton_tuner") {
    return std::nullopt;
  }

  std::map<std::string, std::string> values;
  while (stream >> token) {
    const auto separator = token.find('=');
    if (separator == std::string::npos || separator == 0) {
      continue;
    }
    values[token.substr(0, separator)] = token.substr(separator + 1);
  }

  AbletonTunerState state;
  state.active = parseBoolean(values["active"]);
  if (const auto frequency = parseDouble(values["frequency"])) {
    state.frequency = *frequency;
  }
  if (const auto level = parseDouble(values["level"])) {
    state.level = *level;
  }
  if (const auto confidence = parseDouble(values["confidence"])) {
    state.confidence = *confidence;
  } else {
    state.confidence = state.active ? 1.0 : 0.0;
  }
  state.sourceName = decodeValue(values["source"]);
  return state;
}

} // namespace

std::optional<AbletonState> parseAbletonBridgePacket(std::string_view message) {
  const auto text = cleanPacketText(message);
  if (text.empty()) {
    return std::nullopt;
  }
  if (const auto json = parseJsonPacket(text)) {
    return json;
  }
  return parseKeyValuePacket(text);
}

std::optional<AbletonTunerState> parseAbletonTunerPacket(std::string_view message) {
  const auto text = cleanPacketText(message);
  if (text.empty()) {
    return std::nullopt;
  }
  if (const auto json = parseJsonTunerPacket(text)) {
    return json;
  }
  return parseKeyValueTunerPacket(text);
}

std::optional<AbletonDevicesState> parseAbletonDevicesPacket(std::string_view message) {
  const auto text = cleanPacketText(message);
  if (text.empty()) {
    return std::nullopt;
  }
  if (const auto json = parseJsonDevicesPacket(text)) {
    return json;
  }
  return parseKeyValueDevicesPacket(text);
}

bool isUsableAbletonTunerPacket(const AbletonTunerState& state) {
  return state.active
      && std::isfinite(state.frequency)
      && state.frequency >= 20.0
      && state.frequency <= 1800.0;
}

void applyAbletonTunerPriority(AbletonTunerPriorityState& priority,
                               const AbletonTunerState& state,
                               double nowMs) {
  priority.lastPacketHasUsablePitch = isUsableAbletonTunerPacket(state);
  if (priority.lastPacketHasUsablePitch) {
    priority.lastValidPitchMs = nowMs;
  }
}

bool hasAbletonTunerPriority(const AbletonTunerPriorityState& priority,
                             double nowMs,
                             double holdMs) {
  if (!priority.lastPacketHasUsablePitch
      || !std::isfinite(priority.lastValidPitchMs)
      || !std::isfinite(nowMs)
      || !std::isfinite(holdMs)
      || holdMs < 0.0) {
    return false;
  }

  const double ageMs = nowMs - priority.lastValidPitchMs;
  return ageMs >= 0.0 && ageMs <= holdMs;
}

} // namespace stomper
