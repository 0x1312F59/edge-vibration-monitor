#include "evm/detector.hpp"

namespace evm {

const char* toString(Health health) {
  switch (health) {
    case Health::Learning: return "learning";
    case Health::Idle: return "idle";
    case Health::Normal: return "normal";
    case Health::Warning: return "warning";
    case Health::Alarm: return "alarm";
  }
  return "unknown";
}

namespace {
int rank(Health h) { return h == Health::Alarm ? 2 : h == Health::Warning ? 1 : 0; }
}  // namespace

Health Detector::target(float score) const {
  // Thresholds for leaving the current level are lowered by the hysteresis.
  const float alarm = config_.alarmScore - (level_ == Health::Alarm ? config_.hysteresis : 0.0f);
  const float warning = config_.warningScore - (rank(level_) >= 1 ? config_.hysteresis : 0.0f);
  if (score >= alarm) return Health::Alarm;
  if (score >= warning) return Health::Warning;
  return Health::Normal;
}

Health Detector::update(float score) {
  const Health wanted = target(score);
  if (wanted == level_) {
    streak_ = 0;
    return level_;
  }
  if (wanted == pending_) {
    ++streak_;
  } else {
    pending_ = wanted;
    streak_ = 1;
  }
  if (streak_ >= config_.debounceWindows) {
    level_ = wanted;
    streak_ = 0;
  }
  return level_;
}

void Detector::reset() {
  level_ = Health::Normal;
  pending_ = Health::Normal;
  streak_ = 0;
}

}  // namespace evm
