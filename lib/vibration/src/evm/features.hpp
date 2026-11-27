#pragma once

#include <array>
#include <cstddef>

#include "evm/spectrum.hpp"

namespace evm {

constexpr float kStandardGravity = 9.80665f;  // m/s² per g

struct FeatureConfig {
  /// Velocity severity band of ISO 10816 / 20816 (capped at the Nyquist frequency).
  float velocityLowHz = 10.0f;
  float velocityHighHz = 1000.0f;
  /// Range searched for the running speed (1x). 5-60 Hz is 300-3600 RPM.
  float speedLowHz = 5.0f;
  float speedHighHz = 60.0f;
  /// Edges of the band RMS features, in Hz.
  std::array<float, 5> bandEdgesHz{10.0f, 100.0f, 200.0f, 300.0f, 400.0f};
};

struct AxisFeatures {
  float rmsG = 0.0f;        ///< acceleration RMS with gravity removed
  float peakG = 0.0f;       ///< largest absolute acceleration deviation
  float crestFactor = 0.0f; ///< peak / RMS; rises with impacts (bearing defects, looseness)
  float kurtosis = 0.0f;    ///< 3 for Gaussian noise, 1.5 for a sine; rises with impulsiveness
  float velocityMmS = 0.0f; ///< velocity RMS in the severity band, mm/s
};

struct Features {
  std::array<AxisFeatures, 3> axis;
  float sampleRateHz = 0.0f;
  float speedHz = 0.0f;                ///< running speed (1x) estimate
  std::array<float, 3> harmonicG{};    ///< tone amplitude at 1x, 2x, 3x running speed
  std::array<float, 4> bandRmsG{};     ///< acceleration RMS per band
  float velocityMmS = 0.0f;            ///< overall velocity RMS (vector sum of the axes)
};

/// Turns a window of three-axis acceleration samples (in g) into features.
class FeatureExtractor {
 public:
  FeatureExtractor(std::size_t windowSize, FeatureConfig config = {});

  std::size_t windowSize() const { return analyzer_.windowSize(); }
  const FeatureConfig& config() const { return config_; }

  const Features& compute(const float* x, const float* y, const float* z, float sampleRateHz);

  const Features& features() const { return features_; }
  /// Per-axis spectra of the last window.
  const std::array<Spectrum, 3>& spectra() const { return spectra_; }
  /// Sum of the three axis spectra, used for frequency features and display.
  const Spectrum& resultant() const { return resultant_; }

 private:
  AxisFeatures timeDomain(const float* samples) const;
  float velocityRms(const Spectrum& spectrum) const;

  FeatureConfig config_;
  SpectrumAnalyzer analyzer_;
  std::array<Spectrum, 3> spectra_;
  Spectrum resultant_;
  Features features_;
};

}  // namespace evm
