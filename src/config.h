#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy src/secrets.example.h to src/secrets.h and fill in your Wi-Fi and MQTT settings."
#endif

#include <cstddef>
#include <cstdint>

#include "adxl345.h"

namespace config {

// Sampling. 800 Hz is the highest rate the ADXL345 datasheet recommends over
// 400 kHz I2C, giving a 400 Hz analysis bandwidth.
constexpr Adxl345::Rate kSampleRate = Adxl345::Rate::Hz800;
constexpr Adxl345::Range kRange = Adxl345::Range::G4;
/// Samples per analysis window: 1.28 s at 800 Hz, 0.78 Hz frequency resolution.
constexpr std::size_t kWindowSize = 1024;
/// The FIFO holds 32 samples (40 ms at 800 Hz); polling every 10 ms leaves ample margin.
constexpr std::uint32_t kPollIntervalMs = 10;

// Wiring (ESP32 DevKit default I2C pins).
constexpr int kSdaPin = 21;
constexpr int kSclPin = 22;
constexpr std::uint32_t kI2cHz = 400000;
constexpr int kLedPin = 2;

// Publishing.
constexpr const char* kTopicPrefix = "evm";
/// Spectra are larger than feature messages and change slowly; send every Nth window.
constexpr std::uint32_t kSpectrumEveryWindows = 4;
constexpr std::uint16_t kMqttBufferBytes = 2048;
constexpr std::uint32_t kReconnectIntervalMs = 5000;

}  // namespace config
