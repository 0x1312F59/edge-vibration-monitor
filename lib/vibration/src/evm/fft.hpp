#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace evm {

using Complex = std::complex<float>;

/// Radix-2 decimation-in-time FFT with precomputed twiddles and bit-reversal table.
class Fft {
 public:
  /// `size` must be a power of two.
  explicit Fft(std::size_t size);

  std::size_t size() const { return size_; }

  /// In-place forward transform of `size()` complex values.
  void forward(Complex* data) const;

  /// Transforms two real signals with a single complex FFT by packing them as
  /// `a + i*b` and separating the result using conjugate symmetry.
  /// Writes bins `0..size()/2` (inclusive) of each spectrum.
  void forwardTwoReal(const float* a, const float* b, Complex* outA, Complex* outB);

  /// Transforms one real signal. Writes bins `0..size()/2` (inclusive).
  void forwardReal(const float* a, Complex* out);

 private:
  std::size_t size_;
  std::vector<Complex> twiddles_;
  std::vector<std::uint32_t> bitReverse_;
  std::vector<Complex> scratch_;
};

}  // namespace evm
