#include "evm/payload.hpp"

#include <array>
#include <cmath>
#include <cstdio>

namespace evm {

namespace {

/// Minimal writer for a flat JSON object. Non-finite numbers become null, since
/// JSON has no NaN and a single bad value must not invalidate the message.
class JsonObject {
 public:
  JsonObject() { out_.reserve(1024); out_ += '{'; }

  void number(const char* key, double value) {
    begin(key);
    if (!std::isfinite(value)) {
      out_ += "null";
      return;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.6g", value);
    out_ += buffer;
  }

  void integer(const char* key, std::uint32_t value) {
    begin(key);
    out_ += std::to_string(value);
  }

  void boolean(const char* key, bool value) {
    begin(key);
    out_ += value ? "true" : "false";
  }

  /// `value` must not need escaping; every string written here is a fixed identifier.
  void string(const char* key, const char* value) {
    begin(key);
    out_ += '"';
    out_ += value;
    out_ += '"';
  }

  std::string finish() {
    out_ += '}';
    return std::move(out_);
  }

 private:
  void begin(const char* key) {
    if (out_.size() > 1) out_ += ',';
    out_ += '"';
    out_ += key;
    out_ += "\":";
  }

  std::string out_;
};

constexpr const char* kAxisNames[3] = {"x", "y", "z"};

}  // namespace

std::string featuresJson(const Report& report, const Telemetry& telemetry) {
  const Features& f = report.features;
  JsonObject json;
  json.integer("seq", telemetry.sequence);
  json.integer("uptime_s", telemetry.uptimeS);
  json.string("health", toString(report.health));
  json.integer("health_code", static_cast<std::uint32_t>(report.health));
  json.number("score", report.score);
  json.string("top_feature", kScoredFeatureNames[report.topFeature]);
  json.number("top_z", report.topZ);
  json.number("learning_progress", report.learningProgress);

  json.number("sample_rate_hz", f.sampleRateHz);
  json.number("speed_hz", f.speedHz);
  json.number("speed_rpm", f.speedHz * 60.0f);
  json.number("velocity_mm_s", f.velocityMmS);
  char key[32];
  for (std::size_t a = 0; a < 3; ++a) {
    const AxisFeatures& axis = f.axis[a];
    std::snprintf(key, sizeof key, "%s_rms_g", kAxisNames[a]);
    json.number(key, axis.rmsG);
    std::snprintf(key, sizeof key, "%s_peak_g", kAxisNames[a]);
    json.number(key, axis.peakG);
    std::snprintf(key, sizeof key, "%s_crest", kAxisNames[a]);
    json.number(key, axis.crestFactor);
    std::snprintf(key, sizeof key, "%s_kurtosis", kAxisNames[a]);
    json.number(key, axis.kurtosis);
    std::snprintf(key, sizeof key, "%s_velocity_mm_s", kAxisNames[a]);
    json.number(key, axis.velocityMmS);
  }
  for (std::size_t h = 0; h < f.harmonicG.size(); ++h) {
    std::snprintf(key, sizeof key, "harmonic_%ux_g", static_cast<unsigned>(h + 1));
    json.number(key, f.harmonicG[h]);
  }
  for (std::size_t b = 0; b < f.bandRmsG.size(); ++b) {
    std::snprintf(key, sizeof key, "band_%u_g", static_cast<unsigned>(b + 1));
    json.number(key, f.bandRmsG[b]);
  }

  json.number("processing_ms", telemetry.processingMs);
  json.integer("fifo_overruns", telemetry.fifoOverruns);
  json.integer("dropped_windows", telemetry.droppedWindows);
  return json.finish();
}

std::string spectrumJson(const Spectrum& spectrum, std::uint32_t sequence) {
  JsonObject json;
  json.integer("seq", sequence);
  json.number("grid_hz", kSpectrumGridHz);
  std::array<double, kSpectrumGridBins> cells{};
  for (std::size_t k = 1; k < spectrum.bins(); ++k) {
    const auto cell = static_cast<std::size_t>(spectrum.frequency(k) / kSpectrumGridHz);
    if (cell < cells.size()) cells[cell] += spectrum.meanSquare[k];
  }
  char key[8];
  for (std::size_t cell = 0; cell < cells.size(); ++cell) {
    std::snprintf(key, sizeof key, "b%03u", static_cast<unsigned>(cell));
    // Amplitude of the energy in the cell, as a sine would have it: sqrt(2 * mean square).
    json.number(key, std::sqrt(2.0 * cells[cell]) * 1000.0);
  }
  return json.finish();
}

}  // namespace evm
