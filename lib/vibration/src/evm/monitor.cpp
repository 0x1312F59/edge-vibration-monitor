#include "evm/monitor.hpp"

#include <algorithm>
#include <cmath>

namespace evm {

const std::array<const char*, kScoredFeatures> kScoredFeatureNames = {
    "velocity_x", "velocity_y", "velocity_z", "rms_x",  "rms_y",  "rms_z",  "crest_factor", "kurtosis",
    "harmonic_1x", "harmonic_2x", "harmonic_3x", "band_1", "band_2", "band_3", "band_4",
};

namespace {
/// Absolute floor on feature spread, below sensor resolution for every feature.
constexpr double kAbsoluteSpreadFloor = 1e-6;
}  // namespace

Monitor::Monitor(std::size_t windowSize, MonitorConfig config)
    : config_(config), extractor_(windowSize, config.features), detector_(config.detector) {}

Monitor::FeatureBaseline::Vector Monitor::toVector(const Features& f) {
  float crest = 0.0f, kurtosis = 0.0f;
  for (const auto& axis : f.axis) {
    crest = std::max(crest, axis.crestFactor);
    kurtosis = std::max(kurtosis, axis.kurtosis);
  }
  return {
      f.axis[0].velocityMmS, f.axis[1].velocityMmS, f.axis[2].velocityMmS,
      f.axis[0].rmsG,        f.axis[1].rmsG,        f.axis[2].rmsG,
      crest,                 kurtosis,
      f.harmonicG[0],        f.harmonicG[1],        f.harmonicG[2],
      f.bandRmsG[0],         f.bandRmsG[1],         f.bandRmsG[2],
      f.bandRmsG[3],
  };
}

const Report& Monitor::process(const float* x, const float* y, const float* z, float sampleRateHz) {
  report_.features = extractor_.compute(x, y, z, sampleRateHz);
  report_.score = 0.0f;
  report_.topZ = 0.0f;
  report_.topFeature = 0;

  if (report_.features.velocityMmS < config_.idleVelocityMmS) {
    // A stopped machine is not anomalous, and must not be learned as healthy.
    report_.health = baselineReady() ? Health::Idle : Health::Learning;
    if (baselineReady()) detector_.reset();
    return report_;
  }

  const auto vector = toVector(report_.features);
  if (!baselineReady()) {
    baseline_.add(vector);
    report_.learningProgress = std::min(1.0f, static_cast<float>(baseline_.count()) / config_.learningWindows);
    report_.health = Health::Learning;
    return report_;
  }

  report_.learningProgress = 1.0f;
  score(vector);
  report_.health = detector_.update(report_.score);
  return report_;
}

void Monitor::score(const FeatureBaseline::Vector& x) {
  double sumSquares = 0.0;
  double largest = -1.0;
  for (std::size_t i = 0; i < kScoredFeatures; ++i) {
    const double mean = baseline_.mean(i);
    const double spread = std::max({baseline_.stddev(i), config_.relativeSpreadFloor * std::fabs(mean),
                                    kAbsoluteSpreadFloor});
    const double z = (x[i] - mean) / spread;
    sumSquares += z * z;
    if (std::fabs(z) > largest) {
      largest = std::fabs(z);
      report_.topFeature = i;
      report_.topZ = static_cast<float>(z);
    }
  }
  report_.score = static_cast<float>(std::sqrt(sumSquares / kScoredFeatures));
}

void Monitor::relearn() {
  baseline_.reset();
  detector_.reset();
  report_ = Report{};
}

bool Monitor::restoreBaseline(const FeatureBaseline::State& state) {
  detector_.reset();
  return baseline_.restore(state);
}

}  // namespace evm
