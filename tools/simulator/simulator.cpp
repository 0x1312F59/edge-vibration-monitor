// Runs the on-device pipeline on a simulated fan, without hardware.
//
//   simulator stream [--device ID] [--interval-ms N] [--seed N]
//       Prints "<topic> <payload>" lines for a looping fault scenario, paced in
//       real time; pipe into mosquitto_pub to feed the dashboard.
//   simulator evaluate
//       Prints false-alarm and detection statistics for a range of fault sizes.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "evm/monitor.hpp"
#include "evm/payload.hpp"
#include "evm/synthetic.hpp"

namespace {

constexpr std::size_t kWindowSize = 1024;
constexpr float kSampleRateHz = 800.0f;

struct Phase {
  const char* name;
  int windows;
  void (*apply)(evm::FanModel&, float progress);  // progress 0..1 through the phase
};

// A loop of roughly ten minutes: learn, run healthy, then a fault grows, the fan is
// serviced and stopped, and a bearing starts to fail.
const Phase kScenario[] = {
    {"learning", 110, [](evm::FanModel&, float) {}},
    {"healthy", 90, [](evm::FanModel&, float) {}},
    {"imbalance developing", 120, [](evm::FanModel& m, float p) { m.imbalanceG *= 1.0f + 3.0f * p; }},
    {"stopped for service", 30, [](evm::FanModel& m, float) { m.running = false; }},
    {"healthy", 60, [](evm::FanModel&, float) {}},
    {"bearing wear", 120, [](evm::FanModel& m, float p) { m.bearingImpactG = 0.06f * p; }},
};

int stream(const std::string& device, int intervalMs, std::uint32_t seed) {
  evm::Monitor monitor(kWindowSize);
  evm::FanSignal signal(kSampleRateHz, seed);
  std::vector<float> x, y, z;
  const std::string prefix = "evm/" + device + "/";
  std::uint32_t sequence = 0;
  std::printf("%sstatus online\n", prefix.c_str());

  for (;;) {
    for (const Phase& phase : kScenario) {
      std::fprintf(stderr, "phase: %s\n", phase.name);
      for (int i = 0; i < phase.windows; ++i) {
        evm::FanModel model;
        phase.apply(model, static_cast<float>(i) / phase.windows);
        signal.generate(model, kWindowSize, x, y, z);
        const auto start = std::chrono::steady_clock::now();
        const evm::Report& report = monitor.process(x.data(), y.data(), z.data(), kSampleRateHz);
        const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        ++sequence;
        const evm::Telemetry telemetry{sequence, sequence * intervalMs / 1000, ms, 0, 0};
        std::printf("%sfeatures %s\n", prefix.c_str(), evm::featuresJson(report, telemetry).c_str());
        if (sequence % 4 == 0) {
          std::printf("%sspectrum %s\n", prefix.c_str(),
                      evm::spectrumJson(monitor.extractor().resultant(), sequence).c_str());
        }
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
      }
    }
  }
}

/// Learns a healthy baseline, then counts windows until the first alarm (0 = none in 30).
int windowsToAlarm(std::uint32_t seed, void (*fault)(evm::FanModel&, float), float size) {
  evm::Monitor monitor(kWindowSize);
  evm::FanSignal signal(kSampleRateHz, seed);
  std::vector<float> x, y, z;
  evm::FanModel model;
  while (!monitor.baselineReady()) {
    signal.generate(model, kWindowSize, x, y, z);
    monitor.process(x.data(), y.data(), z.data(), kSampleRateHz);
  }
  fault(model, size);
  for (int i = 1; i <= 30; ++i) {
    signal.generate(model, kWindowSize, x, y, z);
    if (monitor.process(x.data(), y.data(), z.data(), kSampleRateHz).health == evm::Health::Alarm) return i;
  }
  return 0;
}

int evaluate() {
  // Scores of a healthy fan after learning: how far normal operation stays from the thresholds.
  std::vector<float> scores;
  for (std::uint32_t seed = 1; seed <= 5; ++seed) {
    evm::Monitor monitor(kWindowSize);
    evm::FanSignal signal(kSampleRateHz, seed);
    std::vector<float> x, y, z;
    const evm::FanModel healthy;
    for (int i = 0; i < 1100; ++i) {
      signal.generate(healthy, kWindowSize, x, y, z);
      const auto& report = monitor.process(x.data(), y.data(), z.data(), kSampleRateHz);
      if (report.health != evm::Health::Learning) scores.push_back(report.score);
    }
  }
  std::sort(scores.begin(), scores.end());
  std::printf("healthy fan, %zu windows: score median %.2f, p99 %.2f, max %.2f (warning at 3, alarm at 6)\n\n",
              scores.size(), scores[scores.size() / 2], scores[scores.size() * 99 / 100], scores.back());

  struct Fault {
    const char* name;
    void (*apply)(evm::FanModel&, float);
  };
  const Fault faults[] = {
      {"imbalance (1x)", [](evm::FanModel& m, float k) { m.imbalanceG *= k; }},
      {"misalignment (2x)", [](evm::FanModel& m, float k) { m.misalignmentG *= k; }},
      {"bearing impacts", [](evm::FanModel& m, float k) { m.bearingImpactG = 0.01f * k; }},
  };
  std::printf("%-20s %-8s %-10s %s\n", "fault", "size", "detected", "windows to alarm");
  for (const Fault& fault : faults) {
    for (float size : {1.5f, 2.0f, 3.0f, 5.0f}) {
      int detected = 0, total = 0;
      const int trials = 20;
      for (int t = 0; t < trials; ++t) {
        const int windows = windowsToAlarm(100 + t, fault.apply, size);
        if (windows > 0) {
          ++detected;
          total += windows;
        }
      }
      std::printf("%-20s x%-7.1f %2d/%-7d %s\n", fault.name, size, detected, trials,
                  detected ? std::to_string(static_cast<double>(total) / detected).substr(0, 4).c_str() : "-");
    }
  }
  return 0;
}

const char* option(int argc, char** argv, const char* name, const char* fallback) {
  for (int i = 2; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
  }
  return fallback;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode == "stream") {
    return stream(option(argc, argv, "--device", "sim-fan"), std::atoi(option(argc, argv, "--interval-ms", "1280")),
                  static_cast<std::uint32_t>(std::atoi(option(argc, argv, "--seed", "1"))));
  }
  if (mode == "evaluate") return evaluate();
  std::fprintf(stderr, "usage: %s stream [--device ID] [--interval-ms N] [--seed N] | evaluate\n", argv[0]);
  return 2;
}
