#pragma once

#include <cstdint>
#include <string>

#include "evm/monitor.hpp"

namespace evm {

/// Device-side counters reported with every window.
struct Telemetry {
  std::uint32_t sequence = 0;
  std::uint32_t uptimeS = 0;
  float processingMs = 0.0f;
  std::uint32_t fifoOverruns = 0;
  std::uint32_t droppedWindows = 0;
};

/// Width and count of the fixed frequency grid used for the published spectrum, so
/// the dashboard can plot it without knowing the device's exact sample rate.
constexpr float kSpectrumGridHz = 4.0f;
constexpr std::size_t kSpectrumGridBins = 100;  // 0-400 Hz

/// Flat JSON object with every feature, as published on `<prefix>/<device>/features`.
std::string featuresJson(const Report& report, const Telemetry& telemetry);

/// Resultant spectrum on the fixed grid, in mg per grid cell, as published on
/// `<prefix>/<device>/spectrum`. Field `bNNN` covers [NNN*4, NNN*4+4) Hz.
std::string spectrumJson(const Spectrum& spectrum, std::uint32_t sequence);

}  // namespace evm
