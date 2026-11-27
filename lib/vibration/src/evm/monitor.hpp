#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "evm/baseline.hpp"
#include "evm/detector.hpp"
#include "evm/features.hpp"

namespace evm {

/// Features compared against the baseline, in this order.
constexpr std::size_t kScoredFeatures = 15;
extern const std::array<const char*, kScoredFeatures> kScoredFeatureNames;

struct MonitorConfig {
  FeatureConfig features;
  DetectorConfig detector;
  /// Healthy windows collected before scoring starts.
  std::uint32_t learningWindows = 100;
  /// Below this overall velocity the machine is considered stopped.
  float idleVelocityMmS = 0.3f;
  /// Lower bound on each feature's spread, as a fraction of its mean, so that a
  /// feature that happened to be very stable while learning cannot dominate the score.
  float relativeSpreadFloor = 0.05f;
};

struct Report {
  Health health = Health::Learning;
  float score = 0.0f;              ///< RMS of the per-feature z-scores
  std::size_t topFeature = 0;      ///< index into kScoredFeatureNames of the largest |z|
  float topZ = 0.0f;               ///< signed z-score of that feature
  float learningProgress = 0.0f;   ///< 0..1
  Features features;
};

/// The complete on-device pipeline: features, baseline learning, scoring and state.
/// The firmware, the simulator and the tests all run this same class.
class Monitor {
 public:
  using FeatureBaseline = Baseline<kScoredFeatures>;

  Monitor(std::size_t windowSize, MonitorConfig config = {});

  const Report& process(const float* x, const float* y, const float* z, float sampleRateHz);

  /// Forgets the baseline and starts learning again.
  void relearn();
  bool restoreBaseline(const FeatureBaseline::State& state);
  const FeatureBaseline& baseline() const { return baseline_; }
  bool baselineReady() const { return baseline_.count() >= config_.learningWindows; }

  const FeatureExtractor& extractor() const { return extractor_; }
  const Report& report() const { return report_; }

  static FeatureBaseline::Vector toVector(const Features& features);

 private:
  void score(const FeatureBaseline::Vector& x);

  MonitorConfig config_;
  FeatureExtractor extractor_;
  FeatureBaseline baseline_;
  Detector detector_;
  Report report_;
};

}  // namespace evm
