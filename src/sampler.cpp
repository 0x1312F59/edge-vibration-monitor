#include "sampler.h"

bool Sampler::start(int core, UBaseType_t priority) {
  ready_ = xQueueCreate(1, sizeof(SampleWindow*));
  if (ready_ == nullptr) return false;
  return xTaskCreatePinnedToCore(&Sampler::taskEntry, "sampler", 4096, this, priority, nullptr, core) == pdPASS;
}

SampleWindow* Sampler::acquire() {
  SampleWindow* window = nullptr;
  return xQueueReceive(ready_, &window, 0) == pdTRUE ? window : nullptr;
}

void Sampler::release(SampleWindow* window) {
  inUse_[window == &windows_[0] ? 0 : 1].store(false);
}

void Sampler::taskEntry(void* self) { static_cast<Sampler*>(self)->run(); }

float Sampler::measuredRateHz(std::uint32_t nowUs) const {
  // Average over everything sampled since the first read: the error from read
  // timing shrinks as the run gets longer, converging on the sensor's own clock.
  const std::uint32_t elapsedUs = nowUs - firstReadUs_;
  if (elapsedUs < 100000) return Adxl345::nominalRateHz(config::kSampleRate);
  return static_cast<float>(static_cast<double>(totalSamples_ - samplesAtFirstRead_) * 1e6 / elapsedUs);
}

void Sampler::run() {
  std::size_t current = 0, filled = 0;
  inUse_[current].store(true);
  Adxl345::Sample batch[32];
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(config::kPollIntervalMs));
    if (sensor_.overrunOccurred()) fifoOverruns_.fetch_add(1);

    const uint8_t count = sensor_.read(batch, sizeof batch / sizeof batch[0]);
    const std::uint32_t nowUs = micros();
    if (count > 0 && totalSamples_ == 0) {
      firstReadUs_ = nowUs;
      samplesAtFirstRead_ = count;
    }
    totalSamples_ += count;

    for (uint8_t i = 0; i < count; ++i) {
      SampleWindow& window = windows_[current];
      window.x[filled] = batch[i].x;
      window.y[filled] = batch[i].y;
      window.z[filled] = batch[i].z;
      if (++filled < config::kWindowSize) continue;

      filled = 0;
      window.sampleRateHz = measuredRateHz(nowUs);
      const std::size_t next = 1 - current;
      if (inUse_[next].load()) {
        // The application still holds the other buffer: drop this window and refill it.
        droppedWindows_.fetch_add(1);
        continue;
      }
      SampleWindow* complete = &window;
      xQueueOverwrite(ready_, &complete);
      inUse_[next].store(true);
      current = next;
    }
  }
}
