#include "evm/spectrum.hpp"

#include <algorithm>
#include <cmath>

namespace evm {

namespace {
constexpr double kPi = 3.14159265358979323846;
/// Bins on each side of a peak summed for tone amplitude. A Hann window puts
/// >99.9% of a tone's energy within ±2 bins of its centre.
constexpr std::size_t kToneHalfWidth = 2;
}  // namespace

std::size_t Spectrum::binAt(float hz) const {
  if (binHz <= 0.0f || hz <= 0.0f) return 0;
  const auto bin = static_cast<std::size_t>(std::lround(hz / binHz));
  return std::min(bin, bins() == 0 ? 0 : bins() - 1);
}

float Spectrum::bandRms(float lowHz, float highHz) const {
  if (bins() == 0 || highHz < lowHz) return 0.0f;
  const std::size_t lo = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(lowHz / binHz)));
  const std::size_t hi = std::min(bins() - 1, static_cast<std::size_t>(std::floor(highHz / binHz)));
  double sum = 0.0;
  for (std::size_t k = lo; k <= hi; ++k) sum += meanSquare[k];
  return static_cast<float>(std::sqrt(sum));
}

std::size_t Spectrum::peakBin(float lowHz, float highHz) const {
  if (bins() < 3) return 0;
  const std::size_t lo = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(lowHz / binHz)));
  const std::size_t hi = std::min(bins() - 2, static_cast<std::size_t>(std::floor(highHz / binHz)));
  if (lo > hi) return 0;
  std::size_t best = lo;
  for (std::size_t k = lo + 1; k <= hi; ++k) {
    if (meanSquare[k] > meanSquare[best]) best = k;
  }
  return best;
}

float Spectrum::interpolatedFrequency(std::size_t bin) const {
  if (bin == 0 || bin + 1 >= bins()) return frequency(bin);
  // Gaussian interpolation on amplitudes; mean square is amplitude², so the logs halve.
  const double a = std::log(std::max(meanSquare[bin - 1], 1e-30f));
  const double b = std::log(std::max(meanSquare[bin], 1e-30f));
  const double c = std::log(std::max(meanSquare[bin + 1], 1e-30f));
  const double denominator = a - 2.0 * b + c;
  if (denominator >= 0.0) return frequency(bin);  // not a local maximum
  const double offset = std::clamp(0.5 * (a - c) / denominator, -0.5, 0.5);
  return static_cast<float>((static_cast<double>(bin) + offset) * binHz);
}

float Spectrum::toneAmplitude(std::size_t bin) const {
  if (bins() == 0) return 0.0f;
  const std::size_t lo = bin > kToneHalfWidth ? bin - kToneHalfWidth : 1;
  const std::size_t hi = std::min(bins() - 1, bin + kToneHalfWidth);
  double sum = 0.0;
  for (std::size_t k = lo; k <= hi; ++k) sum += meanSquare[k];
  // A sine of peak amplitude A has mean square A²/2.
  return static_cast<float>(std::sqrt(2.0 * sum));
}

SpectrumAnalyzer::SpectrumAnalyzer(std::size_t windowSize)
    : size_(windowSize),
      fft_(windowSize),
      window_(windowSize),
      a_(windowSize),
      b_(windowSize),
      binsA_(windowSize / 2 + 1),
      binsB_(windowSize / 2 + 1) {
  double powerSum = 0.0;
  for (std::size_t n = 0; n < size_; ++n) {
    // Periodic (DFT-even) Hann window.
    const double w = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(n) / static_cast<double>(size_)));
    window_[n] = static_cast<float>(w);
    powerSum += w * w;
  }
  windowPowerSum_ = static_cast<float>(powerSum);
}

void SpectrumAnalyzer::prepare(const float* in, float* out) const {
  double mean = 0.0;
  for (std::size_t n = 0; n < size_; ++n) mean += in[n];
  mean /= static_cast<double>(size_);
  for (std::size_t n = 0; n < size_; ++n) out[n] = static_cast<float>(in[n] - mean) * window_[n];
}

void SpectrumAnalyzer::fill(const Complex* bins, float sampleRateHz, Spectrum& out) const {
  const std::size_t half = size_ / 2;
  out.binHz = sampleRateHz / static_cast<float>(size_);
  out.meanSquare.assign(half, 0.0f);
  // Single-sided mean square per bin: 2|X|² / (N * Σw²). Bin 0 is zero after mean removal.
  const float scale = 2.0f / (static_cast<float>(size_) * windowPowerSum_);
  for (std::size_t k = 1; k < half; ++k) out.meanSquare[k] = std::norm(bins[k]) * scale;
}

void SpectrumAnalyzer::analyze(const float* x, const float* y, const float* z, float sampleRateHz,
                               std::array<Spectrum, 3>& out) {
  prepare(x, a_.data());
  prepare(y, b_.data());
  fft_.forwardTwoReal(a_.data(), b_.data(), binsA_.data(), binsB_.data());
  fill(binsA_.data(), sampleRateHz, out[0]);
  fill(binsB_.data(), sampleRateHz, out[1]);

  prepare(z, a_.data());
  fft_.forwardReal(a_.data(), binsA_.data());
  fill(binsA_.data(), sampleRateHz, out[2]);
}

}  // namespace evm
