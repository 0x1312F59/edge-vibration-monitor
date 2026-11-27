#pragma once

#include <cstdint>

namespace evm {

/// The numeric values are published as `health_code`; do not reorder.
enum class Health : std::uint8_t {
  Learning,  ///< collecting the healthy baseline
  Idle,      ///< machine not running; nothing is scored
  Normal,
  Warning,
  Alarm,
};

const char* toString(Health health);

struct DetectorConfig {
  float warningScore = 3.0f;
  float alarmScore = 6.0f;
  /// A level is left only once the score drops this far below its threshold.
  float hysteresis = 0.5f;
  /// Consecutive windows needed to raise or lower the level.
  std::uint8_t debounceWindows = 3;
};

/// Turns a noisy per-window anomaly score into a stable Normal / Warning / Alarm
/// state. Thresholds alone would flap around the boundary and a single outlier
/// window would raise an alarm; debounce and hysteresis prevent both.
class Detector {
 public:
  explicit Detector(DetectorConfig config = {}) : config_(config) {}

  Health update(float score);
  Health level() const { return level_; }
  void reset();

 private:
  Health target(float score) const;

  DetectorConfig config_;
  Health level_ = Health::Normal;
  Health pending_ = Health::Normal;
  std::uint8_t streak_ = 0;
};

}  // namespace evm
