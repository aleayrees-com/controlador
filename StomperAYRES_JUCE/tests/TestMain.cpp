#include "AbletonBridgePacket.h"
#include "AppConfig.h"
#include "TapTempo.h"
#include "TunerCore.h"
#include "UiConfig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef STOMPER_TEST_FIXTURE_DIR
#define STOMPER_TEST_FIXTURE_DIR ""
#endif

namespace {

struct WavFixture {
  int sampleRate = 0;
  int channels = 0;
  int bitsPerSample = 0;
  std::vector<std::vector<float>> samplesByChannel;
};

void require(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

std::uint16_t readLe16(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return static_cast<std::uint16_t>(bytes[offset] | (bytes[offset + 1] << 8));
}

std::uint32_t readLe32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return static_cast<std::uint32_t>(bytes[offset])
    | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8)
    | (static_cast<std::uint32_t>(bytes[offset + 2]) << 16)
    | (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

std::string chunkId(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return std::string(reinterpret_cast<const char*>(bytes.data() + offset), 4);
}

std::int32_t readSigned24(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  std::int32_t value = static_cast<std::int32_t>(bytes[offset])
    | (static_cast<std::int32_t>(bytes[offset + 1]) << 8)
    | (static_cast<std::int32_t>(bytes[offset + 2]) << 16);
  if ((value & 0x00800000) != 0) {
    value |= static_cast<std::int32_t>(0xff000000);
  }
  return value;
}

float decodePcmSample(const std::vector<std::uint8_t>& bytes, std::size_t offset, int bitsPerSample) {
  if (bitsPerSample == 16) {
    const auto value = static_cast<std::int16_t>(readLe16(bytes, offset));
    return static_cast<float>(value) / 32768.0f;
  }
  if (bitsPerSample == 24) {
    return static_cast<float>(readSigned24(bytes, offset)) / 8388608.0f;
  }
  if (bitsPerSample == 32) {
    const auto value = static_cast<std::int32_t>(readLe32(bytes, offset));
    return static_cast<float>(value) / 2147483648.0f;
  }
  return 0.0f;
}

WavFixture readWavFixture(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  require(input.good(), "real tuner capture fixture should be available at " + path.string());

  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
  require(bytes.size() > 44, "real tuner capture fixture should contain a complete WAV header");
  require(chunkId(bytes, 0) == "RIFF" && chunkId(bytes, 8) == "WAVE", "real tuner capture fixture should be a RIFF/WAVE file");

  std::size_t fmtOffset = 0;
  std::size_t fmtSize = 0;
  std::size_t dataOffset = 0;
  std::size_t dataSize = 0;
  for (std::size_t offset = 12; offset + 8 <= bytes.size();) {
    const auto id = chunkId(bytes, offset);
    const auto size = static_cast<std::size_t>(readLe32(bytes, offset + 4));
    const auto payloadOffset = offset + 8;
    if (payloadOffset + size > bytes.size()) {
      break;
    }
    if (id == "fmt ") {
      fmtOffset = payloadOffset;
      fmtSize = size;
    } else if (id == "data") {
      dataOffset = payloadOffset;
      dataSize = size;
      break;
    }
    offset = payloadOffset + size + (size % 2);
  }

  require(fmtOffset > 0 && fmtSize >= 16, "real tuner capture fixture should contain a PCM fmt chunk");
  require(dataOffset > 0 && dataSize > 0, "real tuner capture fixture should contain audio data");

  const int audioFormat = static_cast<int>(readLe16(bytes, fmtOffset));
  WavFixture fixture;
  fixture.channels = static_cast<int>(readLe16(bytes, fmtOffset + 2));
  fixture.sampleRate = static_cast<int>(readLe32(bytes, fmtOffset + 4));
  const int blockAlign = static_cast<int>(readLe16(bytes, fmtOffset + 12));
  fixture.bitsPerSample = static_cast<int>(readLe16(bytes, fmtOffset + 14));
  require(audioFormat == 1, "real tuner capture fixture should use PCM integer samples");
  require(fixture.channels > 0 && fixture.channels <= 8, "real tuner capture fixture should have a sane channel count");
  require(fixture.bitsPerSample == 16 || fixture.bitsPerSample == 24 || fixture.bitsPerSample == 32, "real tuner capture fixture should use 16/24/32-bit PCM");
  require(blockAlign == fixture.channels * (fixture.bitsPerSample / 8), "real tuner capture fixture should have the expected block alignment");

  const int frameCount = static_cast<int>(dataSize / static_cast<std::size_t>(blockAlign));
  fixture.samplesByChannel.assign(static_cast<std::size_t>(fixture.channels), std::vector<float>(static_cast<std::size_t>(frameCount)));
  const int bytesPerSample = fixture.bitsPerSample / 8;
  for (int frame = 0; frame < frameCount; ++frame) {
    const std::size_t frameOffset = dataOffset + static_cast<std::size_t>(frame * blockAlign);
    for (int channel = 0; channel < fixture.channels; ++channel) {
      const std::size_t sampleOffset = frameOffset + static_cast<std::size_t>(channel * bytesPerSample);
      fixture.samplesByChannel[static_cast<std::size_t>(channel)][static_cast<std::size_t>(frame)] = decodePcmSample(bytes, sampleOffset, fixture.bitsPerSample);
    }
  }
  return fixture;
}

float peakInWindow(const std::vector<float>& samples, int start, int windowSize) {
  float peak = 0.0f;
  for (int i = 0; i < windowSize; ++i) {
    peak = std::max(peak, std::abs(samples[static_cast<std::size_t>(start + i)]));
  }
  return peak;
}

std::string noteSetSummary(const std::set<std::string>& labels) {
  std::ostringstream summary;
  bool first = true;
  for (const auto& label : labels) {
    if (!first) {
      summary << ',';
    }
    summary << label;
    first = false;
  }
  return summary.str();
}

std::vector<float> sine(double frequency, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  for (int i = 0; i < samples; ++i) {
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(0.55 * std::sin((2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i)) / sampleRate));
  }
  return buffer;
}

std::vector<float> chord(const std::vector<double>& frequencies, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  const double gain = 0.42 / static_cast<double>(std::max<std::size_t>(1, frequencies.size()));
  for (int i = 0; i < samples; ++i) {
    double sample = 0.0;
    for (double frequency : frequencies) {
      const double phase = (2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i)) / sampleRate;
      sample += gain * std::sin(phase);
      sample += gain * 0.24 * std::sin(phase * 2.0);
      sample += gain * 0.12 * std::sin(phase * 3.0);
    }
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> weightedChord(const std::vector<std::pair<double, double>>& frequencies, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  double totalWeight = 0.0;
  for (const auto& [_, weight] : frequencies) {
    totalWeight += weight;
  }
  const double gain = 0.42 / std::max(1.0, totalWeight);
  for (int i = 0; i < samples; ++i) {
    double sample = 0.0;
    for (const auto& [frequency, weight] : frequencies) {
      const double phase = (2.0 * 3.14159265358979323846 * frequency * static_cast<double>(i)) / sampleRate;
      sample += gain * weight * std::sin(phase);
      sample += gain * weight * 0.24 * std::sin(phase * 2.0);
      sample += gain * weight * 0.12 * std::sin(phase * 3.0);
    }
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> harmonicString(double frequency, double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  constexpr double weights[] = {1.0, 0.58, 0.42, 0.36, 0.22, 0.16};
  for (int i = 0; i < samples; ++i) {
    double sample = 0.0;
    for (std::size_t harmonic = 0; harmonic < std::size(weights); ++harmonic) {
      const double multiplier = static_cast<double>(harmonic + 1);
      const double phase = (2.0 * 3.14159265358979323846 * frequency * multiplier * static_cast<double>(i)) / sampleRate;
      sample += weights[harmonic] * std::sin(phase);
    }
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(0.42 * sample / 2.74);
  }
  return buffer;
}

std::vector<float> deterministicNoise(int samples, float amplitude) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  std::uint32_t seed = 0x12345678;
  for (int i = 0; i < samples; ++i) {
    seed = (1664525u * seed) + 1013904223u;
    const float unit = static_cast<float>((seed >> 8) & 0x00ffffffu) / static_cast<float>(0x00ffffffu);
    buffer[static_cast<std::size_t>(i)] = (unit * 2.0f - 1.0f) * amplitude;
  }
  return buffer;
}

std::vector<float> lowStringWithOvertoneBleed(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.02f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.12 * (std::sin(ePhase) + 0.45 * std::sin(ePhase * 2.0) + 0.25 * std::sin(ePhase * 3.0))
      + 0.04 * (std::sin(aPhase) + std::sin(dPhase))
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> stageLowStringWithStrongBleed(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.018f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.19 * std::sin(ePhase)
      + 0.11 * std::sin(ePhase * 2.0)
      + 0.09 * std::sin(ePhase * 3.0)
      + 0.045 * std::sin(aPhase)
      + 0.035 * std::sin(dPhase)
      + 0.04 * std::sin(bPhase)
      + 0.05 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> stageAStringWithStrongBleed(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.018f);
  for (int i = 0; i < samples; ++i) {
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.19 * std::sin(aPhase)
      + 0.12 * std::sin(aPhase * 2.0)
      + 0.08 * std::sin(aPhase * 3.0)
      + 0.035 * std::sin(ePhase)
      + 0.045 * std::sin(dPhase)
      + 0.035 * std::sin(gPhase)
      + 0.045 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> resonantLowEString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(ePhase)
      + 0.11 * std::sin(ePhase * 2.0)
      + 0.08 * std::sin(ePhase * 3.0)
      + 0.070 * std::sin(aPhase)
      + 0.055 * std::sin(dPhase)
      + 0.042 * std::sin(gPhase)
      + 0.065 * std::sin(bPhase)
      + 0.080 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> resonantAString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(aPhase)
      + 0.12 * std::sin(aPhase * 2.0)
      + 0.08 * std::sin(aPhase * 3.0)
      + 0.055 * std::sin(ePhase)
      + 0.070 * std::sin(dPhase)
      + 0.050 * std::sin(gPhase)
      + 0.040 * std::sin(bPhase)
      + 0.075 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> wideResonantLowEString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(ePhase)
      + 0.12 * std::sin(ePhase * 2.0)
      + 0.09 * std::sin(ePhase * 3.0)
      + 0.095 * std::sin(aPhase)
      + 0.080 * std::sin(dPhase)
      + 0.060 * std::sin(gPhase)
      + 0.090 * std::sin(bPhase)
      + 0.105 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

std::vector<float> wideResonantAString(double sampleRate, int samples) {
  std::vector<float> buffer(static_cast<std::size_t>(samples));
  auto noise = deterministicNoise(samples, 0.016f);
  for (int i = 0; i < samples; ++i) {
    const double aPhase = (2.0 * 3.14159265358979323846 * 110.0 * static_cast<double>(i)) / sampleRate;
    const double ePhase = (2.0 * 3.14159265358979323846 * 82.4069 * static_cast<double>(i)) / sampleRate;
    const double dPhase = (2.0 * 3.14159265358979323846 * 146.832 * static_cast<double>(i)) / sampleRate;
    const double gPhase = (2.0 * 3.14159265358979323846 * 195.998 * static_cast<double>(i)) / sampleRate;
    const double bPhase = (2.0 * 3.14159265358979323846 * 246.942 * static_cast<double>(i)) / sampleRate;
    const double highEPhase = (2.0 * 3.14159265358979323846 * 329.628 * static_cast<double>(i)) / sampleRate;
    const double sample = 0.20 * std::sin(aPhase)
      + 0.13 * std::sin(aPhase * 2.0)
      + 0.09 * std::sin(aPhase * 3.0)
      + 0.080 * std::sin(ePhase)
      + 0.095 * std::sin(dPhase)
      + 0.070 * std::sin(gPhase)
      + 0.055 * std::sin(bPhase)
      + 0.105 * std::sin(highEPhase)
      + static_cast<double>(noise[static_cast<std::size_t>(i)]);
    buffer[static_cast<std::size_t>(i)] = static_cast<float>(sample);
  }
  return buffer;
}

double shifted(double frequency, double cents) {
  return frequency * std::pow(2.0, cents / 1200.0);
}

void testFootMap() {
  const auto& order = stomper::displayOrder();
  require(order.size() == 8, "display order should contain eight foots");
  require(order[0] == 5 && order[3] == 8 && order[4] == 1 && order[7] == 4, "display order should be 5 6 7 8 / 1 2 3 4");

  const auto overdrive1 = stomper::findAction(46, 1);
  require(overdrive1 && overdrive1->footNumber == 1 && overdrive1->action.label == "Overdrive 1", "CC46 CH1 should be Overdrive 1 on foot 1");

  const auto ampChannel = stomper::findAction(56, 1);
  require(ampChannel && ampChannel->footNumber == 1 && ampChannel->action.label == "Amp Channel", "CC56 CH1 should remain the foot 1 double-click amp channel");

  const auto tap = stomper::findAction(49, 2);
  require(tap && tap->footNumber == 4 && tap->action.label == "Tap", "CC49 CH2 should be Tap on foot 4");

  const auto hiddenHold = stomper::findAction(60, 1);
  require(hiddenHold && hiddenHold->footNumber == 1 && !hiddenHold->action.visible, "Foot 1 hold should exist internally but stay hidden");

  const auto visibleHold = stomper::findAction(63, 1);
  require(visibleHold && visibleHold->footNumber == 5 && visibleHold->action.visible, "Other hold actions should remain visible");
}

void testDeviceSelectionRules() {
  require(stomper::tunerInputChannelCount() == 2, "tuner should open stereo inputs for Line 1/2 interfaces");
  require(stomper::tunerPreferredInputChannelIndex() == 1, "tuner should ignore noisy physical input 1 and analyze physical input 2");
  require(stomper::isStomperMidiDeviceName("StomperAYRES"), "exact StomperAYRES MIDI name should be accepted");
  require(stomper::isStomperMidiDeviceName("Stomper AYRES MIDI In"), "spaced Stomper AYRES MIDI name should be accepted");
  require(stomper::isStomperMidiDeviceName("Arduino Micro"), "Arduino MIDI aliases should be accepted for the controller");
  require(stomper::isStomperMidiDeviceName("USB MIDI"), "generic USB MIDI aliases should be accepted for the controller");
  require(!stomper::isStomperMidiDeviceName("Fast Track Pro MIDI In"), "Fast Track MIDI must not be accepted as the controller");
  require(!stomper::isStomperMidiDeviceName("M-Audio Fast Track Pro"), "M-Audio device names must not pass the Stomper filter");

  const auto noController = stomper::chooseStomperMidiDeviceName({"Fast Track Pro MIDI In", "M-Audio Fast Track Pro"});
  require(!noController, "MIDI selection should not fall back to the first non-Stomper device");

  const auto controller = stomper::chooseStomperMidiDeviceName({"Fast Track Pro MIDI In", "Stomper AYRES"});
  require(controller && *controller == "Stomper AYRES", "MIDI selection should pick only the Stomper controller");

  const auto controllerAlias = stomper::chooseStomperMidiDeviceName({"Fast Track Pro MIDI In", "Arduino Micro"});
  require(controllerAlias && *controllerAlias == "Arduino Micro", "MIDI selection should accept Arduino aliases after vetoing Fast Track");

  const auto audioInput = stomper::chooseTunerAudioInputName({"Microphone Array (Realtek(R) Audio)",
                                                             "S/PDIF (2- M-Audio Fast Track Pro)",
                                                             "Line 1/2 (2- M-Audio Fast Track Pro)"});
  require(audioInput && *audioInput == "Line 1/2 (2- M-Audio Fast Track Pro)", "tuner audio should prefer Fast Track line input over other inputs");
  require(stomper::tunerPreferredSampleRateHz() == 48000.0, "tuner should prefer Ableton-compatible 48kHz capture");
  require(stomper::tunerAnalysisSampleRateHz(48000.0) == 48000.0, "tuner analysis should trust the actual device rate when it runs at 48kHz");
  require(stomper::tunerAnalysisSampleRateHz(44100.0) == 44100.0, "tuner analysis should keep native 44.1kHz unchanged");
  const auto capturedE2At48k = sine(82.4069, 48000.0, 8192);
  const auto e2AtReportedRate = stomper::getTunerState(capturedE2At48k.data(), static_cast<int>(capturedE2At48k.size()), stomper::tunerAnalysisSampleRateHz(48000.0));
  require(e2AtReportedRate.active && e2AtReportedRate.note && e2AtReportedRate.note->label == "E2", "48k capture should not be analysed as 44.1k and shifted down toward D");
}

void testAudioInputSelection() {
  const float silent[] = {0.0f, 0.0f, 0.0f};
  const float active[] = {0.40f, -0.20f, 0.60f};
  const float* stereo[] = {silent, active};
  require(stomper::dominantInputChannelIndex(stereo, 2, 3) == 1, "tuner should analyze the loudest input channel instead of averaging Line 1/2");
  require(stomper::selectTunerInputChannelIndex(stereo, 2, 3, 1) == 1, "fixed Fast Track input selection should use physical input 2");

  const float noisyInput1[] = {0.40f, -0.20f, 0.60f};
  const float quietInput2[] = {0.0f, 0.0f, 0.0f};
  const float* noisyStereo[] = {noisyInput1, quietInput2};
  require(stomper::selectTunerInputChannelIndex(noisyStereo, 2, 3, 1) == 1, "fixed Fast Track input selection should mute noisy physical input 1");

  const float* secondOnly[] = {nullptr, active};
  require(stomper::dominantInputChannelIndex(secondOnly, 2, 3) == 1, "null input channels should be skipped without muting the remaining signal");
  require(stomper::selectTunerInputChannelIndex(secondOnly, 2, 3, 1) == 1, "fixed Fast Track input selection should still accept input 2 when input 1 is unavailable");
  require(stomper::selectTunerInputChannelIndex(stereo, 1, 3, 1) == -1, "fixed Fast Track input selection should not fall back to noisy input 1");
  require(stomper::dominantInputChannelIndex(nullptr, 0, 3) == -1, "empty input should not select a channel");
  require(stomper::tunerAnalysisGainForPeak(0.01f) > 10.0f, "quiet tuner input should receive automatic analysis gain");
  require(stomper::tunerAnalysisGainForPeak(0.30f) == 1.0f, "healthy tuner input should not be boosted");
  require(stomper::tunerAnalysisGainForPeak(0.0f) == 1.0f, "silence should not produce runaway gain");
}

void testPedalState() {
  stomper::PedalboardState state;
  require(state.applyControlChange(52, 1, 127), "known CC should apply");
  require(state.stateForFoot(7).primary, "CC52 should turn POG primary on");
  state.applyControlChange(52, 1, 0);
  require(!state.stateForFoot(7).primary, "CC52 zero should turn POG primary off");
  require(!state.applyControlChange(12, 1, 127), "unknown CC should be ignored");
}

void testTapTempo() {
  stomper::TapTempo tap;
  require(tap.handleControlValue(127, 1000), "tap press should be accepted");
  require(tap.isRunning(), "tap should keep tempo pulse running after first press");
  require(!tap.handleControlValue(0, 1050), "tap release should be ignored");
  tap.handleControlValue(127, 1500);
  require(std::abs(tap.bpm() - 120.0) < 0.01, "500ms interval should become 120 BPM");
  tap.handleControlValue(127, 2000);
  tap.handleControlValue(127, 2500);
  require(std::abs(tap.bpm() - 120.0) < 0.01, "consistent taps should remain at 120 BPM");
}

void testAbletonParser() {
  const auto kv = stomper::parseAbletonBridgePacket("ableton_state tempo=124 isPlaying=1 track=Teste%20Bridge scene=Cena%201");
  require(kv.has_value(), "key-value Ableton packet should parse");
  require(std::abs(kv->tempo - 124.0) < 0.01, "Ableton tempo should parse");
  require(kv->isPlaying, "Ableton isPlaying should parse");
  require(kv->selectedTrackName == "Teste Bridge", "Ableton track should decode percent encoding");
  require(kv->selectedSceneName == "Cena 1", "Ableton scene should decode percent encoding");

  const auto json = stomper::parseAbletonBridgePacket(R"({"type":"ableton_state","tempo":98.5,"isPlaying":false,"selectedTrackName":"2-Audio","selectedSceneName":"Main"})");
  require(json.has_value(), "JSON Ableton packet should parse");
  require(std::abs(json->tempo - 98.5) < 0.01, "JSON tempo should parse");
  require(!json->isPlaying, "JSON isPlaying false should parse");
}

void testTunerCore() {
  const auto e2 = stomper::frequencyToNote(82.4069);
  require(e2 && e2->label == "E2" && e2->inTune, "E2 bass note should map accurately");

  const auto a4 = sine(440.0, 48000.0, 8192);
  const auto a4State = stomper::getTunerState(a4.data(), static_cast<int>(a4.size()), 48000.0);
  require(a4State.active && a4State.note && a4State.note->label == "A4", "sine A4 should be detected as A4");
  require(std::abs(a4State.frequency - 440.0) < 1.0, "A4 frequency should be close to 440Hz");

  const auto lowB = sine(30.8677, 48000.0, 8192);
  const auto lowBState = stomper::getTunerState(lowB.data(), static_cast<int>(lowB.size()), 48000.0);
  require(lowBState.active && lowBState.note && lowBState.note->label == "B0", "five-string bass low B should be detected");
}

void testPolyTunerCore() {
  const auto guitar = chord({82.4069, 110.0, 146.832, 195.998, 246.942, 329.628}, 48000.0, 8192);
  const auto guitarState = stomper::getPolyTunerState(guitar.data(), static_cast<int>(guitar.size()), 48000.0);
  require(guitarState.active, "poly guitar strum should be active");
  require(!guitarState.fallbackMono, "poly guitar strum should not use mono fallback");
  require(guitarState.profile == stomper::TuningProfile::GuitarStandard, "standard guitar strum should choose guitar profile");
  require(guitarState.strings.size() == 6, "standard guitar profile should expose six strings");
  for (const auto& stringState : guitarState.strings) {
    require(stringState.active, "every standard guitar string should be active in an EADGBE strum");
    require(stringState.inTune, "standard guitar strum should be in tune");
  }

  const auto unevenGuitar = weightedChord({{82.4069, 0.35}, {110.0, 0.25}, {146.832, 0.28}, {195.998, 1.0}, {246.942, 0.32}, {329.628, 0.30}}, 48000.0, 8192);
  const auto unevenGuitarState = stomper::getPolyTunerState(unevenGuitar.data(), static_cast<int>(unevenGuitar.size()), 48000.0);
  require(unevenGuitarState.active, "uneven real-world guitar strum should be active");
  require(!unevenGuitarState.fallbackMono, "uneven real-world guitar strum should stay in poly mode instead of returning to fine");
  require(unevenGuitarState.activeStringCount >= 4, "uneven real-world guitar strum should keep multiple string lanes active");

  const auto frontLoadedGuitar = weightedChord({{82.4069, 1.0}, {110.0, 0.18}, {146.832, 0.20}, {195.998, 0.22}, {246.942, 0.18}, {329.628, 0.80}}, 48000.0, 8192);
  const auto frontLoadedGuitarState = stomper::getPolyTunerState(frontLoadedGuitar.data(), static_cast<int>(frontLoadedGuitar.size()), 48000.0);
  require(frontLoadedGuitarState.active, "front-loaded full guitar strum should be active");
  require(!frontLoadedGuitarState.fallbackMono, "front-loaded full guitar strum should stay in poly matrix mode");
  require(frontLoadedGuitarState.activeStringCount >= 3, "front-loaded full guitar strum should keep more than one string lane active");

  const auto weakGStageStrum = weightedChord({{82.4069, 1.0}, {110.0, 0.60}, {146.832, 0.50}, {195.998, 0.45}, {246.942, 0.85}, {329.628, 0.68}}, 48000.0, 8192);
  const auto weakGStageStrumState = stomper::getPolyTunerState(weakGStageStrum.data(), static_cast<int>(weakGStageStrum.size()), 48000.0);
  require(weakGStageStrumState.active, "stage full guitar strum with weak G should be active");
  require(!weakGStageStrumState.fallbackMono, "stage full guitar strum with weak G should stay in poly matrix mode");
  require(weakGStageStrumState.strings.size() == 6 && weakGStageStrumState.strings[3].active, "stage full guitar strum should keep the G string visible even when it is weaker");

  const auto single = sine(82.4069, 48000.0, 8192);
  const auto singleState = stomper::getPolyTunerState(single.data(), static_cast<int>(single.size()), 48000.0);
  require(singleState.active, "single string in poly mode should remain active");
  require(singleState.fallbackMono, "single string in poly mode should use mono fallback");
  require(singleState.activeStringCount == 1, "single string in poly mode should light only one string lane");
  require(singleState.mono.note && singleState.mono.note->label == "E2", "single string fallback should retain mono note label");

  const auto harmonicSingle = harmonicString(82.4069, 48000.0, 8192);
  const auto harmonicSingleState = stomper::getPolyTunerState(harmonicSingle.data(), static_cast<int>(harmonicSingle.size()), 48000.0);
  require(harmonicSingleState.active, "harmonic-rich single string should remain active");
  require(harmonicSingleState.fallbackMono, "harmonic-rich single string should open the poly focus tuner");
  require(harmonicSingleState.activeStringCount == 1, "harmonic-rich single string should not light extra string lanes from overtones");
  require(harmonicSingleState.mono.note && harmonicSingleState.mono.note->label == "E2", "harmonic-rich single string should keep the fundamental note in focus");

  const auto lowStringWithBleed = weightedChord({{82.4069, 1.0}, {110.0, 0.16}, {146.832, 0.12}}, 48000.0, 8192);
  const auto lowStringWithBleedState = stomper::getPolyTunerState(lowStringWithBleed.data(), static_cast<int>(lowStringWithBleed.size()), 48000.0);
  require(lowStringWithBleedState.fallbackMono, "dominant low E with weak adjacent lane bleed should open the poly focus tuner");
  require(lowStringWithBleedState.activeStringCount == 1, "dominant low E with weak adjacent lane bleed should not stay displayed as multiple strings");
  require(lowStringWithBleedState.mono.note && lowStringWithBleedState.mono.note->label == "E2", "dominant low E bleed fallback should keep the E2 note");

  const auto noisyLowStringWithBleed = lowStringWithOvertoneBleed(48000.0, 8192);
  const auto noisyLowStringWithBleedState = stomper::getPolyTunerState(noisyLowStringWithBleed.data(), static_cast<int>(noisyLowStringWithBleed.size()), 48000.0);
  require(noisyLowStringWithBleedState.fallbackMono, "noisy dominant low E with overtone bleed should open the poly focus tuner");
  require(noisyLowStringWithBleedState.activeStringCount == 1, "noisy dominant low E with overtone bleed should not stay displayed as multiple strings");
  require(noisyLowStringWithBleedState.mono.note && noisyLowStringWithBleedState.mono.note->label == "E2", "noisy dominant low E bleed fallback should keep the E2 note");

  const auto stageLowString = stageLowStringWithStrongBleed(48000.0, 8192);
  const auto stageLowStringState = stomper::getPolyTunerState(stageLowString.data(), static_cast<int>(stageLowString.size()), 48000.0);
  require(stageLowStringState.fallbackMono, "stage low E with strong harmonic bleed should open unitary poly focus");
  require(stageLowStringState.activeStringCount == 1, "stage low E with strong harmonic bleed should collapse to one string");
  require(stageLowStringState.mono.note && stageLowStringState.mono.note->label == "E2", "stage low E focus should keep the E2 note");

  const auto stageAString = stageAStringWithStrongBleed(48000.0, 8192);
  const auto stageAStringState = stomper::getPolyTunerState(stageAString.data(), static_cast<int>(stageAString.size()), 48000.0);
  require(stageAStringState.fallbackMono, "stage A string with strong harmonic bleed should open unitary poly focus");
  require(stageAStringState.activeStringCount == 1, "stage A string with strong harmonic bleed should collapse to one string");
  require(stageAStringState.mono.note && stageAStringState.mono.note->label == "A2", "stage A focus should keep the A2 note");

  const auto resonantLowE = resonantLowEString(48000.0, 8192);
  const auto resonantLowEState = stomper::getPolyTunerState(resonantLowE.data(), static_cast<int>(resonantLowE.size()), 48000.0);
  require(resonantLowEState.fallbackMono, "low E with sympathetic resonance should still open unitary poly focus");
  require(resonantLowEState.activeStringCount == 1, "low E sympathetic resonance should collapse to one string instead of a fake strum");
  require(resonantLowEState.mono.note && resonantLowEState.mono.note->label == "E2", "low E sympathetic resonance focus should keep E2");

  const auto resonantA = resonantAString(48000.0, 8192);
  const auto resonantAState = stomper::getPolyTunerState(resonantA.data(), static_cast<int>(resonantA.size()), 48000.0);
  require(resonantAState.fallbackMono, "A string with sympathetic resonance should still open unitary poly focus");
  require(resonantAState.activeStringCount == 1, "A sympathetic resonance should collapse to one string instead of a fake strum");
  require(resonantAState.mono.note && resonantAState.mono.note->label == "A2", "A sympathetic resonance focus should keep A2");

  const auto wideResonantLowE = wideResonantLowEString(48000.0, 8192);
  const auto wideResonantLowEState = stomper::getPolyTunerState(wideResonantLowE.data(), static_cast<int>(wideResonantLowE.size()), 48000.0);
  require(wideResonantLowEState.fallbackMono, "low E with wide sympathetic resonance should still open unitary poly focus");
  require(wideResonantLowEState.activeStringCount == 1, "wide low E resonance should collapse to one string instead of a fake full strum");
  require(wideResonantLowEState.mono.note && wideResonantLowEState.mono.note->label == "E2", "wide low E resonance focus should keep E2");

  const auto wideResonantA = wideResonantAString(48000.0, 8192);
  const auto wideResonantAState = stomper::getPolyTunerState(wideResonantA.data(), static_cast<int>(wideResonantA.size()), 48000.0);
  require(wideResonantAState.fallbackMono, "A string with wide sympathetic resonance should still open unitary poly focus");
  require(wideResonantAState.activeStringCount == 1, "wide A resonance should collapse to one string instead of a fake full strum");
  require(wideResonantAState.mono.note && wideResonantAState.mono.note->label == "A2", "wide A resonance focus should keep A2");

  const auto sharpG = chord({82.4069, 110.0, 146.832, shifted(195.998, 15.0), 246.942, 329.628}, 48000.0, 8192);
  const auto sharpGState = stomper::getPolyTunerState(sharpG.data(), static_cast<int>(sharpG.size()), 48000.0);
  require(sharpGState.active && sharpGState.strings.size() == 6, "sharp G guitar strum should produce six lane states");
  require(sharpGState.strings[3].active, "G string lane should be active");
  require(sharpGState.strings[3].cents > 8, "sharp G string should report positive cents");
  require(!sharpGState.strings[3].inTune, "sharp G string should not be marked in tune");

  const auto bass4 = chord({41.2034, 55.0, 73.4162, 97.9989}, 48000.0, 8192);
  const auto bass4State = stomper::getPolyTunerState(bass4.data(), static_cast<int>(bass4.size()), 48000.0);
  require(bass4State.active, "standard four-string bass strum should be active");
  require(bass4State.profile == stomper::TuningProfile::Bass4Standard, "standard four-string bass should choose bass 4 profile");
  require(bass4State.strings.size() == 4, "bass 4 profile should expose four strings");

  stomper::PolyTunerOptions bass5Options;
  bass5Options.profile = stomper::TuningProfile::Bass5Standard;
  const auto bass5 = chord({30.8677, 41.2034, 55.0, 73.4162, 97.9989}, 48000.0, 8192);
  const auto bass5State = stomper::getPolyTunerState(bass5.data(), static_cast<int>(bass5.size()), 48000.0, {}, bass5Options);
  require(bass5State.active, "standard five-string bass strum should be active");
  require(bass5State.strings.size() == 5, "bass 5 profile should expose five strings");
  require(bass5State.strings.front().active, "low B lane should be active in bass 5 profile");

  std::vector<float> silence(8192);
  const auto silentState = stomper::getPolyTunerState(silence.data(), static_cast<int>(silence.size()), 48000.0);
  require(!silentState.active, "poly tuner should be inactive on silence");
  require(!silentState.fallbackMono, "poly tuner should not fallback on silence");

  const auto noise = deterministicNoise(8192, 0.04f);
  const auto noiseState = stomper::getPolyTunerState(noise.data(), static_cast<int>(noise.size()), 48000.0);
  require(!noiseState.active, "poly tuner should reject unpitched noise above the RMS threshold");

  auto weakNoisyString = deterministicNoise(8192, 0.03f);
  const auto weakE2 = sine(82.4069, 48000.0, 8192);
  for (std::size_t i = 0; i < weakNoisyString.size(); ++i) {
    weakNoisyString[i] += weakE2[i] * 0.09f;
  }
  const auto weakNoisyState = stomper::getPolyTunerState(weakNoisyString.data(), static_cast<int>(weakNoisyString.size()), 48000.0);
  require(!weakNoisyState.fallbackMono, "poly tuner should not open mono focus for weak string buried in input noise");

  const auto longGuitar = chord({82.4069, 110.0, 146.832, 195.998, 246.942, 329.628}, 48000.0, 50000);
  const auto longGuitarState = stomper::getPolyTunerState(longGuitar.data(), static_cast<int>(longGuitar.size()), 48000.0);
  require(longGuitarState.active && longGuitarState.activeStringCount >= 5, "poly tuner should support public buffer sizes above 46340 samples");
}

void testRealTunerCaptureFixture() {
  const auto fixture = readWavFixture(std::filesystem::path(STOMPER_TEST_FIXTURE_DIR) / "teste.wav");
  require(fixture.sampleRate == 44100, "real tuner capture should preserve the recorded 44.1kHz sample rate");
  require(fixture.channels == 2, "real tuner capture should preserve the recorded stereo Line 1/2 shape");
  require(fixture.bitsPerSample == 24, "real tuner capture should preserve the recorded 24-bit PCM depth");

  const int analysisChannel = std::min(1, fixture.channels - 1);
  const auto& samples = fixture.samplesByChannel[static_cast<std::size_t>(analysisChannel)];
  constexpr int windowSize = 8192;
  constexpr int hopSize = 4096;
  int intentionalFrames = 0;
  int monoActiveFrames = 0;
  int polyActiveFrames = 0;
  int polyFocusFrames = 0;
  int polyMatrixFrames = 0;
  std::set<std::string> monoLabels;

  for (int start = 0; start + windowSize <= static_cast<int>(samples.size()); start += hopSize) {
    const float peak = peakInWindow(samples, start, windowSize);
    if (!stomper::ui::shouldAnalyzeTunerInput(peak)) {
      continue;
    }

    ++intentionalFrames;
    const auto* frame = samples.data() + start;
    const auto mono = stomper::getTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    if (mono.active && mono.note) {
      ++monoActiveFrames;
      monoLabels.insert(mono.note->label);
    }

    const auto poly = stomper::getPolyTunerState(frame, windowSize, static_cast<double>(fixture.sampleRate));
    if (poly.active) {
      ++polyActiveFrames;
      if (poly.fallbackMono) {
        ++polyFocusFrames;
      } else if (poly.activeStringCount >= 2) {
        ++polyMatrixFrames;
      }
    }

    if (intentionalFrames >= 12
        && monoActiveFrames >= 8
        && polyActiveFrames >= 8
        && polyFocusFrames >= 2
        && polyMatrixFrames >= 2
        && monoLabels.size() >= 2) {
      break;
    }
  }

  const auto summary = "frames=" + std::to_string(intentionalFrames)
    + " mono=" + std::to_string(monoActiveFrames)
    + " poly=" + std::to_string(polyActiveFrames)
    + " focus=" + std::to_string(polyFocusFrames)
    + " matrix=" + std::to_string(polyMatrixFrames)
    + " notes=" + noteSetSummary(monoLabels);
  require(intentionalFrames >= 12, "real tuner capture should contain enough intentional signal frames: " + summary);
  require(monoActiveFrames >= 8, "real tuner capture should produce stable mono tuner detections: " + summary);
  require(polyActiveFrames >= 8, "real tuner capture should produce active poly tuner detections: " + summary);
  require(polyFocusFrames >= 2, "real tuner capture should include unitary focus moments: " + summary);
  require(polyMatrixFrames >= 2, "real tuner capture should include poly matrix moments: " + summary);
  require(monoLabels.size() >= 2, "real tuner capture should exercise more than one played note: " + summary);
}

void testUiRules() {
  require(stomper::ui::targetFrameRateHz() == 144, "UI animation target should match 144Hz displays");
  require(stomper::ui::tapPulseDurationMs() >= 500.0, "tap pulse should last long enough to keep breathing after the hit");
  require(stomper::ui::tapPulseLevel(-1.0) == 0.0, "negative tap pulse age should be invisible");
  require(stomper::ui::tapPulseLevel(60.0) > 0.0, "tap pulse should be visible shortly after a tap");
  require(stomper::ui::tapPulseLevel(260.0) > stomper::ui::tapPulseLevel(60.0), "tap pulse should ease into a visible peak");
  require(stomper::ui::tapPulseLevel(stomper::ui::tapPulseDurationMs() + 1.0) == 0.0, "tap pulse should stop after its duration");
  require(stomper::ui::actionCcColumnWidth() >= 116.0f, "action rows need a protected CC column");
  require(stomper::ui::actionColourForCc(50) != stomper::ui::actionColourForCc(51), "Delay and Reverb should have distinct active colours");
  require(stomper::ui::actionColourForCc(49) != stomper::ui::actionColourForCc(66), "Tap and Tuner should not share active colours");
  require(stomper::ui::actionColourForCc(0) == 0xfffacc15, "internal action should use amber");
  require(stomper::ui::topBarSubtitleText("Ultimo MIDI: CC46 CH1 127", "Ableton: Guitar / Chorus") == "Ableton: Guitar / Chorus",
          "Ableton track/scene context should not be overwritten by transient MIDI messages");
  require(stomper::ui::topBarSubtitleText("Conectado: StomperAYRES", "") == "Conectado: StomperAYRES",
          "top bar should fall back to the normal subtitle when Ableton has not reported context");
  require(!stomper::ui::shouldShowTunerTypeSelector(false), "tuner mode selector should be hidden outside tuner mode");
  require(stomper::ui::shouldShowTunerTypeSelector(true), "tuner mode selector should appear inside tuner mode");
  require(stomper::ui::polyMatrixRows() == 7, "poly matrix should use seven LED rows");
  require(stomper::ui::polyMatrixCenterRow() == 3, "poly matrix center row should be row 3");
  require(stomper::ui::polyMatrixRowForCents(0) == stomper::ui::polyMatrixCenterRow(), "in-tune strings should light the center row");
  require(stomper::ui::polyMatrixRowForCents(5) == stomper::ui::polyMatrixCenterRow(), "small sharp drift should stay centered");
  require(stomper::ui::polyMatrixRowForCents(12) < stomper::ui::polyMatrixCenterRow(), "sharp strings should light above center");
  require(stomper::ui::polyMatrixRowForCents(36) == 0, "very sharp strings should clamp to top row");
  require(stomper::ui::polyMatrixRowForCents(-12) > stomper::ui::polyMatrixCenterRow(), "flat strings should light below center");
  require(stomper::ui::polyMatrixRowForCents(-36) == stomper::ui::polyMatrixRows() - 1, "very flat strings should clamp to bottom row");
  require(stomper::ui::polyMatrixRowPositionForCents(0.0f) == static_cast<float>(stomper::ui::polyMatrixCenterRow()), "visual poly row should rest at center when in tune");
  require(stomper::ui::polyMatrixRowPositionForCents(14.0f) < static_cast<float>(stomper::ui::polyMatrixCenterRow()), "visual sharp strings should move upward continuously");
  require(stomper::ui::polyMatrixRowPositionForCents(-14.0f) > static_cast<float>(stomper::ui::polyMatrixCenterRow()), "visual flat strings should move downward continuously");
  require(stomper::ui::polyMatrixRowPositionForCents(80.0f) == 0.0f, "visual poly row should clamp very sharp values");
  require(stomper::ui::smoothTunerVisualCents(0.0f, 40.0f, 16.0) > 0.0f, "visual cents should move toward new readings");
  require(stomper::ui::smoothTunerVisualCents(0.0f, 40.0f, 16.0) < 40.0f, "visual cents should not jump to new readings in one frame");
  require(stomper::ui::smoothPolyVisualActivity(0.0f, true, 16.0) > 0.0f, "poly LEDs should fade in instead of snapping on");
  require(stomper::ui::smoothPolyVisualActivity(1.0f, false, 16.0) < 1.0f, "poly LEDs should fade out instead of snapping off");
  require(!stomper::ui::shouldShowPolyFocus(true, 1, 120.0), "poly mode should not jump to fine before focus stabilizes");
  require(stomper::ui::shouldShowPolyFocus(true, 1, 360.0), "poly mode should open fine after a stable single string");
  require(stomper::ui::shouldShowPolyFocus(true, 3, 360.0), "poly mode should trust single-string fallback even when harmonics light extra lanes");
  require(!stomper::ui::shouldShowPolyFocus(true, 0, 360.0), "poly focus should not open without an active string lane");
  require(!stomper::ui::shouldShowPolyFocus(false, 4, 500.0), "poly mode should stay in matrix view when the core does not request focus");
  require(!stomper::ui::shouldShowPolyFocus(false, 1, 500.0), "poly focus should require a mono fallback candidate");
  require(stomper::ui::shouldKeepPolyFallbackCandidate(true, 240.0), "poly focus candidate should survive a short matrix frame between detections");
  require(stomper::ui::shouldKeepPolyFallbackCandidate(true, 700.0), "poly focus candidate should survive sympathetic resonance flicker");
  require(!stomper::ui::shouldKeepPolyFallbackCandidate(true, 900.0), "poly focus candidate should reset after a real gap");
  require(stomper::ui::shouldHoldPolyFocus(true, 1900.0), "poly focus should stay open for two seconds after the detector finds one string");
  require(!stomper::ui::shouldHoldPolyFocus(true, 2600.0), "poly focus should release instead of leaving a ghost note forever");
  require(!stomper::ui::shouldShowAudioLevel(0.01f), "tuner footer should hide 1 percent idle noise");
  require(stomper::ui::shouldShowAudioLevel(0.03f), "tuner footer should show intentional input above the idle noise floor");
  const float boostedIdlePeak = 0.01f * stomper::tunerAnalysisGainForPeak(0.01f);
  require(boostedIdlePeak > 0.02f, "test fixture should represent idle noise after automatic analysis gain");
  require(!stomper::ui::shouldAnalyzeTunerInput(0.01f), "tuner analysis gate should use raw peak before automatic gain");
  require(stomper::ui::shouldAnalyzeTunerInput(0.03f), "tuner analysis gate should accept raw input above the idle noise floor");
}

} // namespace

int main() {
  testFootMap();
  testDeviceSelectionRules();
  testAudioInputSelection();
  testPedalState();
  testTapTempo();
  testAbletonParser();
  testTunerCore();
  testPolyTunerCore();
  testRealTunerCaptureFixture();
  testUiRules();
  std::cout << "All StomperAYRES core tests passed.\n";
  return 0;
}
