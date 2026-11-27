#include "evm/fft.hpp"

#include <cassert>
#include <cmath>

namespace evm {

namespace {
constexpr double kPi = 3.14159265358979323846;

bool isPowerOfTwo(std::size_t n) { return n >= 2 && (n & (n - 1)) == 0; }
}  // namespace

Fft::Fft(std::size_t size) : size_(size), twiddles_(size / 2), bitReverse_(size), scratch_(size) {
  assert(isPowerOfTwo(size));
  for (std::size_t k = 0; k < size / 2; ++k) {
    const double angle = -2.0 * kPi * static_cast<double>(k) / static_cast<double>(size);
    twiddles_[k] = Complex(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)));
  }
  std::uint32_t bits = 0;
  while ((std::size_t{1} << bits) < size) ++bits;
  for (std::uint32_t i = 0; i < size; ++i) {
    std::uint32_t reversed = 0;
    for (std::uint32_t b = 0; b < bits; ++b) reversed |= ((i >> b) & 1u) << (bits - 1 - b);
    bitReverse_[i] = reversed;
  }
}

void Fft::forward(Complex* data) const {
  for (std::uint32_t i = 0; i < size_; ++i) {
    const std::uint32_t j = bitReverse_[i];
    if (i < j) std::swap(data[i], data[j]);
  }
  for (std::size_t length = 2; length <= size_; length <<= 1) {
    const std::size_t half = length / 2;
    const std::size_t stride = size_ / length;
    for (std::size_t start = 0; start < size_; start += length) {
      for (std::size_t j = 0; j < half; ++j) {
        const Complex v = data[start + j + half] * twiddles_[j * stride];
        const Complex u = data[start + j];
        data[start + j] = u + v;
        data[start + j + half] = u - v;
      }
    }
  }
}

void Fft::forwardTwoReal(const float* a, const float* b, Complex* outA, Complex* outB) {
  for (std::size_t i = 0; i < size_; ++i) scratch_[i] = Complex(a[i], b[i]);
  forward(scratch_.data());
  // A[k] = (Z[k] + conj(Z[N-k])) / 2,  B[k] = (Z[k] - conj(Z[N-k])) / 2i
  for (std::size_t k = 0; k <= size_ / 2; ++k) {
    const Complex z = scratch_[k];
    const Complex zc = std::conj(scratch_[(size_ - k) % size_]);
    outA[k] = 0.5f * (z + zc);
    outB[k] = Complex(0.0f, -0.5f) * (z - zc);
  }
}

void Fft::forwardReal(const float* a, Complex* out) {
  for (std::size_t i = 0; i < size_; ++i) scratch_[i] = Complex(a[i], 0.0f);
  forward(scratch_.data());
  for (std::size_t k = 0; k <= size_ / 2; ++k) out[k] = scratch_[k];
}

}  // namespace evm
