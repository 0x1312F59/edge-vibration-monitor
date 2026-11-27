#include "evm/features.hpp"

#include <algorithm>
#include <cmath>

namespace evm {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
/// Harmonics are searched within this many bins of their expected position, since
/// the 1x estimate carries interpolation error that grows with the harmonic order.
constexpr std::size_t kHarmonicSearchBins = 2;
}  // namespace

FeatureExtractor::FeatureExtractor(std::size_t windowSize, FeatureConfig config)
    : config_(config), analyzer_(windowSize) {}

AxisFeatures FeatureExtractor::timeDomain(const float* samples) const {
  const std::size_t n = windowSize();
  double mean = 0.0;
  for (std::size_t i = 0; i < n; ++i) mean += samples[i];
  mean /= static_cast<double>(n);

  double m2 = 0.0, m4 = 0.0, peak = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    const double d = samples[i] - mean;
    const double d2 = d * d;
    m2 += d2;
    m4 += d2 * d2;
    peak = std::max(peak, std::fabs(d));
  }
  m2 /= static_cast<double>(n);
  m4 /= static_cast<double>(n);

  AxisFeatures f;
  f.rmsG = static_cast<float>(std::sqrt(m2));
  f.peakG = static_cast<float>(peak);
  f.crestFactor = m2 > 0.0 ? static_cast<float>(peak / std::sqrt(m2)) : 0.0f;
  f.kurtosis = m2 > 0.0 ? static_cast<float>(m4 / (m2 * m2)) : 0.0f;
  return f;
}

float FeatureExtractor::velocityRms(const Spectrum& spectrum) const {
  // Integrate in the frequency domain: a velocity tone is the acceleration tone / (2πf).
  const float nyquist = spectrum.binHz * static_cast<float>(spectrum.bins());
  const float high = std::min(config_.velocityHighHz, nyquist);
  const std::size_t lo = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(config_.velocityLowHz / spectrum.binHz)));
  const std::size_t hi = std::min(spectrum.bins() - 1, static_cast<std::size_t>(std::floor(high / spectrum.binHz)));
  double sum = 0.0;  // (m/s)²
  for (std::size_t k = lo; k <= hi; ++k) {
    const double omega = kTwoPi * spectrum.frequency(k);
    const double toMs2 = kStandardGravity;  // mean square is in g²
    sum += spectrum.meanSquare[k] * toMs2 * toMs2 / (omega * omega);
  }
  return static_cast<float>(std::sqrt(sum) * 1000.0);  // mm/s
}

const Features& FeatureExtractor::compute(const float* x, const float* y, const float* z, float sampleRateHz) {
  const float* axes[3] = {x, y, z};
  analyzer_.analyze(x, y, z, sampleRateHz, spectra_);

  features_.sampleRateHz = sampleRateHz;
  double velocitySquared = 0.0;
  for (std::size_t a = 0; a < 3; ++a) {
    features_.axis[a] = timeDomain(axes[a]);
    features_.axis[a].velocityMmS = velocityRms(spectra_[a]);
    velocitySquared += static_cast<double>(features_.axis[a].velocityMmS) * features_.axis[a].velocityMmS;
  }
  features_.velocityMmS = static_cast<float>(std::sqrt(velocitySquared));

  resultant_.binHz = spectra_[0].binHz;
  resultant_.meanSquare.resize(spectra_[0].bins());
  for (std::size_t k = 0; k < resultant_.bins(); ++k) {
    resultant_.meanSquare[k] = spectra_[0].meanSquare[k] + spectra_[1].meanSquare[k] + spectra_[2].meanSquare[k];
  }

  const std::size_t speedBin = resultant_.peakBin(config_.speedLowHz, config_.speedHighHz);
  features_.speedHz = speedBin == 0 ? 0.0f : resultant_.interpolatedFrequency(speedBin);
  for (std::size_t h = 0; h < 3; ++h) {
    if (features_.speedHz <= 0.0f) {
      features_.harmonicG[h] = 0.0f;
      continue;
    }
    const float expected = features_.speedHz * static_cast<float>(h + 1);
    const float tolerance = static_cast<float>(kHarmonicSearchBins) * resultant_.binHz;
    const std::size_t bin = resultant_.peakBin(expected - tolerance, expected + tolerance);
    features_.harmonicG[h] = bin == 0 ? 0.0f : resultant_.toneAmplitude(bin);
  }

  for (std::size_t b = 0; b < features_.bandRmsG.size(); ++b) {
    features_.bandRmsG[b] = resultant_.bandRms(config_.bandEdgesHz[b], config_.bandEdgesHz[b + 1]);
  }
  return features_;
}

}  // namespace evm
