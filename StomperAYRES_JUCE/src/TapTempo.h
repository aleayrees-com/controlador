#pragma once

#include <cstdint>
#include <vector>

namespace stomper {

class TapTempo {
public:
  explicit TapTempo(double initialBpm = 120.0);

  bool handleControlValue(int value, std::int64_t nowMs);
  void reset();

  double bpm() const;
  bool isRunning() const;

private:
  static double clampBpm(double value);

  double bpm_ = 120.0;
  bool running_ = false;
  std::vector<std::int64_t> tapTimes_;
};

} // namespace stomper
