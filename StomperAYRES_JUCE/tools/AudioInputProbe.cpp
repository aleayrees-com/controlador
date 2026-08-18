#include <JuceHeader.h>

#include "AppConfig.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int maxProbeChannels = 8;

juce::String toJuce(const std::string& value) {
  return juce::String::fromUTF8(value.c_str());
}

std::string toStdString(const juce::String& value) {
  return value.toStdString();
}

class ProbeCallback final : public juce::AudioIODeviceCallback {
public:
  ProbeCallback(const std::string& routeMode, const std::string& routeDeviceName, int routePreferredChannel)
    : routeMode_(routeMode), routeDeviceName_(routeDeviceName), routePreferredChannel_(routePreferredChannel) {}

  void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                        int numInputChannels,
                                        float* const* outputChannelData,
                                        int numOutputChannels,
                                        int numSamples,
                                        const juce::AudioIODeviceCallbackContext&) override {
    for (int output = 0; output < numOutputChannels; ++output) {
      if (outputChannelData != nullptr && outputChannelData[output] != nullptr) {
        juce::FloatVectorOperations::clear(outputChannelData[output], numSamples);
      }
    }

    if (inputChannelData == nullptr || numInputChannels <= 0 || numSamples <= 0) {
      return;
    }

    const int channelCount = std::min(numInputChannels, maxProbeChannels);
    std::lock_guard<std::mutex> lock(mutex_);
    inputChannels_ = numInputChannels;
    callbackCount_ += 1;
    sampleCount_ += numSamples;
    for (int channel = 0; channel < channelCount; ++channel) {
      const auto* samples = inputChannelData[channel];
      if (samples == nullptr) {
        continue;
      }

      double sum = 0.0;
      float peak = 0.0f;
      for (int sample = 0; sample < numSamples; ++sample) {
        const float value = samples[sample];
        peak = std::max(peak, std::abs(value));
        sum += static_cast<double>(value) * static_cast<double>(value);
      }

      peaks_[static_cast<std::size_t>(channel)] = std::max(peaks_[static_cast<std::size_t>(channel)], peak);
      sums_[static_cast<std::size_t>(channel)] += sum;
      channelSamples_[static_cast<std::size_t>(channel)] += numSamples;
    }
  }

  void audioDeviceAboutToStart(juce::AudioIODevice* device) override {
    if (device == nullptr) {
      return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    deviceName_ = device->getName().toStdString();
    deviceType_ = device->getTypeName().toStdString();
    sampleRate_ = device->getCurrentSampleRate();
    bufferSize_ = device->getCurrentBufferSizeSamples();
    actualPreferredChannel_ = stomper::tunerPreferredInputChannelIndexForDevice(deviceName_);
  }

  void audioDeviceStopped() override {}

  void print() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << "routeMode=" << routeMode_
              << "\nrouteDevice=" << (routeDeviceName_.empty() ? "<default>" : routeDeviceName_)
              << "\nroutePreferredChannel=" << routePreferredChannel_
              << "\nopenedDevice=" << deviceName_
              << "\ndeviceType=" << deviceType_
              << "\nactualPreferredChannel=" << actualPreferredChannel_
              << "\nsampleRate=" << sampleRate_
              << "\nbufferSize=" << bufferSize_
              << "\ninputChannels=" << inputChannels_
              << "\ncallbacks=" << callbackCount_
              << "\nsamples=" << sampleCount_
              << '\n';

    for (int channel = 0; channel < maxProbeChannels; ++channel) {
      const auto count = channelSamples_[static_cast<std::size_t>(channel)];
      if (count <= 0) {
        continue;
      }

      const double rms = std::sqrt(sums_[static_cast<std::size_t>(channel)] / static_cast<double>(count));
      std::cout << "channel=" << channel
                << " peak=" << peaks_[static_cast<std::size_t>(channel)]
                << " rms=" << rms
                << '\n';
    }
  }

private:
  mutable std::mutex mutex_;
  std::string routeMode_;
  std::string routeDeviceName_;
  int routePreferredChannel_ = -1;
  std::string deviceName_;
  std::string deviceType_;
  int actualPreferredChannel_ = -1;
  double sampleRate_ = 0.0;
  int bufferSize_ = 0;
  int inputChannels_ = 0;
  int callbackCount_ = 0;
  int sampleCount_ = 0;
  std::array<float, maxProbeChannels> peaks_{};
  std::array<double, maxProbeChannels> sums_{};
  std::array<int, maxProbeChannels> channelSamples_{};
};

struct ProbeArgs {
  std::string deviceName;
  std::string deviceType;
  int seconds = 8;
  double sampleRate = stomper::tunerPreferredSampleRateHz();
  bool listOnly = false;
};

ProbeArgs parseArgs(int argc, char** argv) {
  ProbeArgs args;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--list") {
      args.listOnly = true;
    } else if (arg == "--device" && i + 1 < argc) {
      args.deviceName = argv[++i];
    } else if (arg == "--type" && i + 1 < argc) {
      args.deviceType = argv[++i];
    } else if (arg == "--seconds" && i + 1 < argc) {
      args.seconds = std::max(1, std::stoi(argv[++i]));
    } else if (arg == "--rate" && i + 1 < argc) {
      args.sampleRate = std::stod(argv[++i]);
    }
  }
  return args;
}

} // namespace

int main(int argc, char** argv) {
  const auto args = parseArgs(argc, argv);

  juce::ScopedJuceInitialiser_GUI juceInit;
  juce::AudioDeviceManager manager;

  std::vector<std::string> inputNames;
  juce::String selectedTypeName;
  for (auto* type : manager.getAvailableDeviceTypes()) {
    type->scanForDevices();
    const auto names = type->getDeviceNames(true);
    std::cout << "type=" << type->getTypeName() << '\n';
    for (const auto& name : names) {
      std::cout << "  input=" << name << '\n';
      inputNames.push_back(toStdString(name));
    }
  }

  if (args.listOnly) {
    return 0;
  }

  const auto route = stomper::resolveTunerAudioInputRoute(inputNames, args.deviceName);
  if (!route) {
    std::cerr << "Requested tuner input not found: " << args.deviceName << '\n';
    return 2;
  }

  const auto selectedName = route->deviceName ? toJuce(*route->deviceName) : juce::String{};
  if (selectedName.isNotEmpty()) {
    for (auto* type : manager.getAvailableDeviceTypes()) {
      if (!args.deviceType.empty() && type->getTypeName() != toJuce(args.deviceType)) {
        continue;
      }

      if (type->getDeviceNames(true).contains(selectedName)) {
        selectedTypeName = type->getTypeName();
        break;
      }
    }
  } else if (!args.deviceType.empty()) {
    for (auto* type : manager.getAvailableDeviceTypes()) {
      if (type->getTypeName() == toJuce(args.deviceType)) {
        selectedTypeName = type->getTypeName();
        break;
      }
    }
  }

  if (selectedTypeName.isNotEmpty()) {
    manager.setCurrentAudioDeviceType(selectedTypeName, false);
  }

  juce::String error;
  if (selectedName.isNotEmpty()) {
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.inputDeviceName = selectedName;
    setup.outputDeviceName = {};
    setup.sampleRate = args.sampleRate;
    setup.useDefaultInputChannels = true;
    setup.useDefaultOutputChannels = true;
    error = manager.initialise(stomper::tunerInputChannelCount(), 0, nullptr, false, {}, &setup);
  } else {
    error = manager.initialise(stomper::tunerInputChannelCount(), 0, nullptr, true, {});
  }

  if (error.isEmpty() && manager.getCurrentAudioDevice() == nullptr) {
    error = "JUCE did not open an audio input";
  }
  if (error.isNotEmpty()) {
    manager.closeAudioDevice();
    std::cerr << "Open failed for " << (selectedName.isNotEmpty() ? selectedName : juce::String("default input")) << ": " << error << '\n';
    return 3;
  }

  const std::string routeMode = !args.deviceName.empty() ? "manual" : route->deviceName ? "auto-fast-track" : "auto-default";
  const std::string routeDeviceName = route->deviceName.value_or("");
  ProbeCallback callback(routeMode, routeDeviceName, route->preferredChannelIndex);
  manager.addAudioCallback(&callback);
  std::cout << "Capturing " << args.seconds << "s from " << (selectedName.isNotEmpty() ? selectedName : juce::String("default input")) << "...\n";
  std::this_thread::sleep_for(std::chrono::seconds(args.seconds));
  manager.removeAudioCallback(&callback);
  callback.print();
  manager.closeAudioDevice();
  return 0;
}
