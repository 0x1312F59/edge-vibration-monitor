#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "evm/fft.hpp"

namespace evm {

/// Single-sided spectrum of one window, bins `0..n/2 - 1`.
///
/// `meanSquare[k]` is the share of the signal's mean square (variance) in bin k,
/// so summing a range of bins gives the RMS² of the signal in that band. This
/// is what band RMS, velocity and tone amplitudes are computed from; it is
/// independent of where a tone falls between bins.
struct Spectrum {
  float binHz = 0.0f;
  std::vector<float> meanSquare;

  std::size_t bins() const { return meanSquare.size(); }
  float frequency(std::size_t bin) const { return static_cast<float>(bin) * binHz; }
  std::size_t binAt(float hz) const;

  /// RMS of the signal between `lowHz` and `highHz` (inclusive).
  float bandRms(float lowHz, float highHz) const;

  /// Index of the largest bin between `lowHz` and `highHz`, or 0 if the range is empty.
  std::size_t peakBin(float lowHz, float highHz) const;

  /// Frequency of the peak at `bin`, refined between bins by Gaussian interpolation,
  /// which is accurate to a few hundredths of a bin for a Hann window.
  float interpolatedFrequency(std::size_t bin) const;

  /// Peak amplitude of a tone centred on `bin`, from the energy of the bins around it.
  float toneAmplitude(std::size_t bin) const;
};

/// Removes the mean, applies a periodic Hann window and computes spectra of
/// three axes using two complex FFTs.
class SpectrumAnalyzer {
 public:
  explicit SpectrumAnalyzer(std::size_t windowSize);

  std::size_t windowSize() const { return size_; }

  void analyze(const float* x, const float* y, const float* z, float sampleRateHz,
               std::array<Spectrum, 3>& out);

 private:
  void prepare(const float* in, float* out) const;
  void fill(const Complex* bins, float sampleRateHz, Spectrum& out) const;

  std::size_t size_;
  Fft fft_;
  std::vector<float> window_;
  float windowPowerSum_ = 0.0f;
  std::vector<float> a_, b_;
  std::vector<Complex> binsA_, binsB_;
};

}  // namespace evm
