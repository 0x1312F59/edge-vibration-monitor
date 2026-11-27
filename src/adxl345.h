#pragma once

#include <Arduino.h>
#include <Wire.h>

/// Minimal ADXL345 driver for continuous high-rate sampling through the FIFO.
///
/// The sensor samples on its own clock and buffers up to 32 samples, so the host
/// can read in bursts without losing or duplicating samples, and the sample
/// interval stays uniform regardless of Wi-Fi or task scheduling jitter.
class Adxl345 {
 public:
  /// Output data rates selectable in BW_RATE (datasheet table 7).
  enum class Rate : uint8_t { Hz400 = 0x0C, Hz800 = 0x0D, Hz1600 = 0x0E, Hz3200 = 0x0F };
  /// Measurement ranges in DATA_FORMAT; full resolution keeps 3.9 mg/LSB in all of them.
  enum class Range : uint8_t { G2 = 0x00, G4 = 0x01, G8 = 0x02, G16 = 0x03 };

  struct Sample {
    float x, y, z;  // g
  };

  explicit Adxl345(TwoWire& wire, uint8_t address = 0x53) : wire_(wire), address_(address) {}

  /// Checks the device ID and starts measuring in FIFO stream mode.
  bool begin(Rate rate, Range range);

  /// Number of samples waiting in the FIFO (0-32).
  uint8_t available();

  /// Reads up to `max` samples from the FIFO; returns how many were read.
  uint8_t read(Sample* out, uint8_t max);

  /// True if the FIFO overflowed since the last call, meaning samples were lost.
  bool overrunOccurred();

  static float nominalRateHz(Rate rate);

 private:
  bool writeRegister(uint8_t reg, uint8_t value);
  bool readRegisters(uint8_t reg, uint8_t* buffer, uint8_t length);

  TwoWire& wire_;
  uint8_t address_;
};
