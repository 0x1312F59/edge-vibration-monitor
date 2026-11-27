// Features computed from signals whose correct values are known analytically.
#include <unity.h>

#include <cmath>
#include <random>
#include <vector>

#include "evm/features.hpp"

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
constexpr std::size_t kN = 1024;
constexpr float kFs = 800.0f;

struct Window {
  std::vector<float> x = std::vector<float>(kN, 0.0f);
  std::vector<float> y = std::vector<float>(kN, 0.0f);
  std::vector<float> z = std::vector<float>(kN, 1.0f);  // gravity
};

void addSine(std::vector<float>& s, float hz, float amplitude) {
  for (std::size_t i = 0; i < kN; ++i) s[i] += amplitude * std::sin(kTwoPi * hz * i / kFs);
}

const evm::Features& extract(evm::FeatureExtractor& fx, const Window& w) {
  return fx.compute(w.x.data(), w.y.data(), w.z.data(), kFs);
}
}  // namespace

void test_sine_statistics() {
  Window w;
  addSine(w.x, 23.7f, 0.05f);
  evm::FeatureExtractor fx(kN);
  const auto& f = extract(fx, w);
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 0.05f / std::sqrt(2.0f), f.axis[0].rmsG);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, std::sqrt(2.0f), f.axis[0].crestFactor);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.5f, f.axis[0].kurtosis);  // kurtosis of a sine
  // Gravity is a constant and must not appear in any feature.
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, f.axis[2].rmsG);
}

void test_velocity_is_integrated_acceleration() {
  // v_rms = a_peak * g / (sqrt(2) * 2*pi*f), the textbook conversion.
  for (float hz : {15.0f, 50.0f, 200.0f}) {
    Window w;
    addSine(w.y, hz, 0.1f);
    evm::FeatureExtractor fx(kN);
    const auto& f = extract(fx, w);
    const double expected = 0.1 * evm::kStandardGravity / (std::sqrt(2.0) * kTwoPi * hz) * 1000.0;
    TEST_ASSERT_FLOAT_WITHIN(0.01 * expected, expected, f.axis[1].velocityMmS);
  }
}

void test_velocity_ignores_content_outside_iso_band() {
  Window w;
  addSine(w.x, 4.0f, 0.2f);  // below the 10 Hz lower edge
  evm::FeatureExtractor fx(kN);
  const auto& f = extract(fx, w);
  TEST_ASSERT_LESS_THAN_FLOAT(0.05f, f.axis[0].velocityMmS);
}

void test_running_speed_and_harmonics() {
  Window w;
  const float speed = 19.6f;
  addSine(w.x, speed, 0.03f);
  addSine(w.x, 2 * speed, 0.012f);
  addSine(w.z, 3 * speed, 0.005f);
  addSine(w.y, 100.0f, 0.004f);  // mains hum, outside the speed search range
  evm::FeatureExtractor fx(kN);
  const auto& f = extract(fx, w);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, speed, f.speedHz);
  TEST_ASSERT_FLOAT_WITHIN(0.0006f, 0.03f, f.harmonicG[0]);
  TEST_ASSERT_FLOAT_WITHIN(0.0006f, 0.012f, f.harmonicG[1]);
  TEST_ASSERT_FLOAT_WITHIN(0.0006f, 0.005f, f.harmonicG[2]);
}

void test_impacts_raise_kurtosis_and_crest_factor() {
  Window healthy, impacting;
  std::mt19937 rng(5);
  std::normal_distribution<float> noise(0.0f, 0.01f);
  for (std::size_t i = 0; i < kN; ++i) healthy.x[i] = impacting.x[i] = noise(rng);
  for (std::size_t i = 0; i < kN; i += 90) impacting.x[i] += 0.15f;

  evm::FeatureExtractor fx(kN);
  const float healthyKurtosis = extract(fx, healthy).axis[0].kurtosis;
  const float healthyCrest = fx.features().axis[0].crestFactor;
  TEST_ASSERT_FLOAT_WITHIN(0.4f, 3.0f, healthyKurtosis);  // Gaussian noise
  const auto& f = extract(fx, impacting);
  TEST_ASSERT_GREATER_THAN_FLOAT(3.0f * healthyKurtosis, f.axis[0].kurtosis);
  TEST_ASSERT_GREATER_THAN_FLOAT(1.5f * healthyCrest, f.axis[0].crestFactor);
}

void test_frequency_axis_follows_measured_sample_rate() {
  // The ADXL345 clock is not exact; features must use the rate actually measured.
  Window w;
  const float actualFs = 781.0f;
  for (std::size_t i = 0; i < kN; ++i) w.x[i] = 0.02f * std::sin(kTwoPi * 30.0 * i / actualFs);
  evm::FeatureExtractor fx(kN);
  const auto& f = fx.compute(w.x.data(), w.y.data(), w.z.data(), actualFs);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 30.0f, f.speedHz);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sine_statistics);
  RUN_TEST(test_velocity_is_integrated_acceleration);
  RUN_TEST(test_velocity_ignores_content_outside_iso_band);
  RUN_TEST(test_running_speed_and_harmonics);
  RUN_TEST(test_impacts_raise_kurtosis_and_crest_factor);
  RUN_TEST(test_frequency_axis_follows_measured_sample_rate);
  return UNITY_END();
}
