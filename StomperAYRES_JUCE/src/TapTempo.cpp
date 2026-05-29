#include "TapTempo.h"
#include "AppConfig.h"

#include <algorithm>

namespace stomper {

TapTempo::TapTempo(double initialBpm)
  : bpm_(clampBpm(initialBpm)) {}

bool TapTempo::handleControlValue(int value, std::int64_t nowMs) {
  if (value < activeThreshold()) {
    return false;
  }

  tapTimes_.push_back(nowMs);
  if (tapTimes_.size() > 5) {
    tapTimes_.erase(tapTimes_.begin());
  }

  if (tapTimes_.size() >= 2) {
    double sum = 0.0;
    int count = 0;
    for (std::size_t i = 1; i < tapTimes_.size(); ++i) {
      const auto interval = tapTimes_[i] - tapTimes_[i - 1];
      if (interval > 150 && interval < 3000) {
        sum += static_cast<double>(interval);
        ++count;
      }
    }
    if (count > 0) {
      bpm_ = clampBpm(60000.0 / (sum / static_cast<double>(count)));
    }
  }

  running_ = true;
  return true;
}

void TapTempo::reset() {
  tapTimes_.clear();
  running_ = false;
  bpm_ = 120.0;
}

double TapTempo::bpm() const {
  return bpm_;
}

bool TapTempo::isRunning() const {
  return running_;
}

double TapTempo::clampBpm(double value) {
  return std::max(30.0, std::min(300.0, value));
}

} // namespace stomper
