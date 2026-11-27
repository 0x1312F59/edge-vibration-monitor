// Baseline learning, the alarm state machine and end-to-end fault detection.
#include <unity.h>

#include <cstring>
#include <vector>

#include "evm/monitor.hpp"
#include "evm/payload.hpp"
#include "evm/synthetic.hpp"

namespace {
constexpr std::size_t kN = 1024;
constexpr float kFs = 800.0f;

struct Rig {
  evm::Monitor monitor{kN};
  evm::FanSignal signal;
  std::vector<float> x, y, z;
  explicit Rig(std::uint32_t seed) : signal(kFs, seed) {}

  const evm::Report& step(const evm::FanModel& model) {
    signal.generate(model, kN, x, y, z);
    return monitor.process(x.data(), y.data(), z.data(), kFs);
  }
  void learn(const evm::FanModel& healthy) {
    while (!monitor.baselineReady()) step(healthy);
  }
};

/// Windows until the monitor first reports `wanted`, or -1 within `limit` windows.
int windowsUntil(Rig& rig, const evm::FanModel& model, evm::Health wanted, int limit = 60) {
  for (int i = 1; i <= limit; ++i) {
    if (rig.step(model).health == wanted) return i;
  }
  return -1;
}
}  // namespace

void test_welford_matches_two_pass_statistics() {
  evm::Baseline<1> b;
  const float values[] = {2.0f, 4.0f, 4.0f, 4.0f, 5.0f, 5.0f, 7.0f, 9.0f};
  for (float v : values) b.add({v});
  TEST_ASSERT_EQUAL_UINT32(8, b.count());
  TEST_ASSERT_FLOAT_WITHIN(1e-9, 5.0, b.mean(0));
  TEST_ASSERT_FLOAT_WITHIN(1e-9, std::sqrt(32.0 / 7.0), b.stddev(0));  // sample stddev
}

void test_baseline_snapshot_round_trip_and_rejection() {
  evm::Baseline<2> b;
  b.add({1.0f, 10.0f});
  b.add({3.0f, 30.0f});
  evm::Baseline<2>::State copy;
  std::memcpy(&copy, &b.state(), sizeof copy);  // as written to and read from flash
  evm::Baseline<2> restored;
  TEST_ASSERT_TRUE(restored.restore(copy));
  TEST_ASSERT_FLOAT_WITHIN(1e-9, 20.0, restored.mean(1));
  copy.featureCount = 3;  // snapshot from a firmware with different features
  TEST_ASSERT_FALSE(restored.restore(copy));
  TEST_ASSERT_EQUAL_UINT32(0, restored.count());
}

void test_detector_debounces_and_applies_hysteresis() {
  evm::Detector d({/*warning*/ 3.0f, /*alarm*/ 6.0f, /*hysteresis*/ 0.5f, /*debounce*/ 3});
  // One outlier window does not raise anything.
  TEST_ASSERT_EQUAL(evm::Health::Normal, d.update(9.0f));
  TEST_ASSERT_EQUAL(evm::Health::Normal, d.update(1.0f));
  // Three consecutive alarm-level windows do.
  d.update(7.0f);
  d.update(7.0f);
  TEST_ASSERT_EQUAL(evm::Health::Alarm, d.update(7.0f));
  // Just below the threshold is not enough to leave the alarm...
  for (int i = 0; i < 5; ++i) TEST_ASSERT_EQUAL(evm::Health::Alarm, d.update(5.8f));
  // ...but clearly below it is, after debouncing.
  d.update(4.0f);
  d.update(4.0f);
  TEST_ASSERT_EQUAL(evm::Health::Warning, d.update(4.0f));
}

void test_healthy_fan_raises_no_false_alarms() {
  Rig rig(1);
  const evm::FanModel healthy;
  rig.learn(healthy);
  int warnings = 0, alarms = 0;
  for (int i = 0; i < 1000; ++i) {
    const auto health = rig.step(healthy).health;
    warnings += health == evm::Health::Warning;
    alarms += health == evm::Health::Alarm;
  }
  TEST_ASSERT_EQUAL_INT(0, alarms);
  TEST_ASSERT_EQUAL_INT(0, warnings);
}

void test_detects_imbalance_and_names_it() {
  Rig rig(2);
  evm::FanModel model;
  rig.learn(model);
  model.imbalanceG *= 3.0f;  // e.g. a blade picked up dirt or a clip
  const int windows = windowsUntil(rig, model, evm::Health::Alarm);
  TEST_ASSERT_TRUE(windows > 0 && windows <= 5);
  const char* top = evm::kScoredFeatureNames[rig.monitor.report().topFeature];
  TEST_ASSERT_TRUE(std::strcmp(top, "harmonic_1x") == 0 || std::strncmp(top, "velocity_", 9) == 0 ||
                   std::strncmp(top, "rms_", 4) == 0);
}

void test_detects_misalignment_through_2x() {
  Rig rig(3);
  evm::FanModel model;
  rig.learn(model);
  model.misalignmentG *= 6.0f;
  TEST_ASSERT_TRUE(windowsUntil(rig, model, evm::Health::Alarm) > 0);
  TEST_ASSERT_EQUAL_STRING("harmonic_2x", evm::kScoredFeatureNames[rig.monitor.report().topFeature]);
}

void test_detects_bearing_impacts_through_high_frequency_energy() {
  Rig rig(4);
  evm::FanModel model;
  rig.learn(model);
  model.bearingImpactG = 0.08f;
  TEST_ASSERT_TRUE(windowsUntil(rig, model, evm::Health::Alarm) > 0);
  const char* top = evm::kScoredFeatureNames[rig.monitor.report().topFeature];
  TEST_ASSERT_TRUE(std::strncmp(top, "band_", 5) == 0 || std::strcmp(top, "kurtosis") == 0 ||
                   std::strcmp(top, "crest_factor") == 0);
}

void test_stopped_machine_is_idle_not_faulty() {
  Rig rig(5);
  evm::FanModel model;
  rig.learn(model);
  model.running = false;
  TEST_ASSERT_EQUAL(evm::Health::Idle, rig.step(model).health);
  model.running = true;
  int alarms = 0;
  for (int i = 0; i < 50; ++i) alarms += rig.step(model).health == evm::Health::Alarm;
  TEST_ASSERT_EQUAL_INT(0, alarms);
}

void test_idle_windows_are_not_learned() {
  Rig rig(6);
  evm::FanModel stopped;
  stopped.running = false;
  for (int i = 0; i < 20; ++i) TEST_ASSERT_EQUAL(evm::Health::Learning, rig.step(stopped).health);
  TEST_ASSERT_EQUAL_UINT32(0, rig.monitor.baseline().count());
}

void test_payload_is_complete_json() {
  Rig rig(7);
  rig.step(evm::FanModel{});
  const std::string features = evm::featuresJson(rig.monitor.report(), evm::Telemetry{42, 7, 3.5f, 0, 0});
  TEST_ASSERT_EQUAL_CHAR('{', features.front());
  TEST_ASSERT_EQUAL_CHAR('}', features.back());
  for (const char* key : {"\"seq\":42", "\"health\":\"learning\"", "\"speed_rpm\":", "\"x_velocity_mm_s\":",
                          "\"harmonic_3x_g\":", "\"band_4_g\":", "\"processing_ms\":3.5"}) {
    TEST_ASSERT_NOT_NULL_MESSAGE(std::strstr(features.c_str(), key), key);
  }
  TEST_ASSERT_NULL(std::strstr(features.c_str(), "nan"));

  const std::string spectrum = evm::spectrumJson(rig.monitor.extractor().resultant(), 42);
  TEST_ASSERT_NOT_NULL(std::strstr(spectrum.c_str(), "\"b000\":"));
  TEST_ASSERT_NOT_NULL(std::strstr(spectrum.c_str(), "\"b099\":"));
  TEST_ASSERT_NULL(std::strstr(spectrum.c_str(), "\"b100\":"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_welford_matches_two_pass_statistics);
  RUN_TEST(test_baseline_snapshot_round_trip_and_rejection);
  RUN_TEST(test_detector_debounces_and_applies_hysteresis);
  RUN_TEST(test_healthy_fan_raises_no_false_alarms);
  RUN_TEST(test_detects_imbalance_and_names_it);
  RUN_TEST(test_detects_misalignment_through_2x);
  RUN_TEST(test_detects_bearing_impacts_through_high_frequency_energy);
  RUN_TEST(test_stopped_machine_is_idle_not_faulty);
  RUN_TEST(test_idle_windows_are_not_learned);
  RUN_TEST(test_payload_is_complete_json);
  return UNITY_END();
}
