#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <array>
#include <atomic>

#include "adxl345.h"
#include "config.h"

/// One analysis window of three-axis samples.
struct SampleWindow {
  std::array<float, config::kWindowSize> x, y, z;
  float sampleRateHz = 0.0f;  ///< measured, not nominal
};

/// Reads the accelerometer FIFO in a high-priority task and hands out complete
/// windows through a double buffer.
///
/// While the application analyses one window, the task fills the other, so
/// analysis time never causes lost samples. If the application falls a whole
/// window behind, the newest window is dropped (and counted) rather than
/// blocking the sampler.
class Sampler {
 public:
  explicit Sampler(Adxl345& sensor) : sensor_(sensor) {}

  /// Starts the sampling task pinned to `core`.
  bool start(int core, UBaseType_t priority);

  /// Returns the next complete window, or nullptr if none is ready yet.
  /// The window stays valid until release() is called.
  SampleWindow* acquire();
  void release(SampleWindow* window);

  std::uint32_t fifoOverruns() const { return fifoOverruns_.load(); }
  std::uint32_t droppedWindows() const { return droppedWindows_.load(); }

 private:
  static void taskEntry(void* self);
  void run();
  float measuredRateHz(std::uint32_t nowUs) const;

  Adxl345& sensor_;
  std::array<SampleWindow, 2> windows_;
  std::array<std::atomic<bool>, 2> inUse_{};
  QueueHandle_t ready_ = nullptr;
  std::atomic<std::uint32_t> fifoOverruns_{0};
  std::atomic<std::uint32_t> droppedWindows_{0};
  std::uint64_t totalSamples_ = 0;
  std::uint64_t samplesAtFirstRead_ = 0;
  std::uint32_t firstReadUs_ = 0;
};
