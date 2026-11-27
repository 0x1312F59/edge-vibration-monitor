#include "adxl345.h"

namespace {
// Register map, ADXL345 datasheet rev. G, table 19.
constexpr uint8_t kDevId = 0x00;
constexpr uint8_t kBwRate = 0x2C;
constexpr uint8_t kPowerCtl = 0x2D;
constexpr uint8_t kIntSource = 0x30;
constexpr uint8_t kDataFormat = 0x31;
constexpr uint8_t kDataX0 = 0x32;
constexpr uint8_t kFifoCtl = 0x38;
constexpr uint8_t kFifoStatus = 0x39;

constexpr uint8_t kExpectedDevId = 0xE5;
constexpr uint8_t kMeasure = 0x08;       // POWER_CTL
constexpr uint8_t kFullResolution = 0x08; // DATA_FORMAT
constexpr uint8_t kFifoStream = 0x80;     // FIFO_CTL mode bits
constexpr uint8_t kOverrun = 0x01;        // INT_SOURCE
constexpr float kGPerLsb = 0.0039f;       // full resolution scale factor
}  // namespace

bool Adxl345::begin(Rate rate, Range range) {
  uint8_t id = 0;
  if (!readRegisters(kDevId, &id, 1) || id != kExpectedDevId) return false;
  return writeRegister(kPowerCtl, 0x00)  // standby while configuring
         && writeRegister(kBwRate, static_cast<uint8_t>(rate))
         && writeRegister(kDataFormat, kFullResolution | static_cast<uint8_t>(range))
         && writeRegister(kFifoCtl, kFifoStream | 16)  // watermark at half the FIFO
         && writeRegister(kPowerCtl, kMeasure);
}

uint8_t Adxl345::available() {
  uint8_t status = 0;
  return readRegisters(kFifoStatus, &status, 1) ? (status & 0x3F) : 0;
}

uint8_t Adxl345::read(Sample* out, uint8_t max) {
  const uint8_t count = min(available(), max);
  for (uint8_t i = 0; i < count; ++i) {
    // Each FIFO entry pops only after all six data bytes are read in one burst.
    uint8_t raw[6];
    if (!readRegisters(kDataX0, raw, sizeof raw)) return i;
    out[i].x = static_cast<int16_t>(raw[1] << 8 | raw[0]) * kGPerLsb;
    out[i].y = static_cast<int16_t>(raw[3] << 8 | raw[2]) * kGPerLsb;
    out[i].z = static_cast<int16_t>(raw[5] << 8 | raw[4]) * kGPerLsb;
  }
  return count;
}

bool Adxl345::overrunOccurred() {
  uint8_t source = 0;
  return readRegisters(kIntSource, &source, 1) && (source & kOverrun);
}

float Adxl345::nominalRateHz(Rate rate) {
  switch (rate) {
    case Rate::Hz400: return 400.0f;
    case Rate::Hz800: return 800.0f;
    case Rate::Hz1600: return 1600.0f;
    case Rate::Hz3200: return 3200.0f;
  }
  return 0.0f;
}

bool Adxl345::writeRegister(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Adxl345::readRegisters(uint8_t reg, uint8_t* buffer, uint8_t length) {
  wire_.beginTransmission(address_);
  wire_.write(reg);  // multi-byte reads auto-increment the register address
  if (wire_.endTransmission(false) != 0) return false;
  if (wire_.requestFrom(address_, length) != length) return false;
  for (uint8_t i = 0; i < length; ++i) buffer[i] = wire_.read();
  return true;
}
