// FFT and spectrum accuracy.
#include <unity.h>

#include <cmath>
#include <random>
#include <vector>

#include "evm/fft.hpp"
#include "evm/spectrum.hpp"

using evm::Complex;

namespace {
constexpr double kTwoPi = 6.28318530717958647692;

std::vector<Complex> naiveDft(const std::vector<Complex>& x) {
  const std::size_t n = x.size();
  std::vector<Complex> out(n);
  for (std::size_t k = 0; k < n; ++k) {
    std::complex<double> sum = 0.0;
    for (std::size_t t = 0; t < n; ++t) {
      const double angle = -kTwoPi * static_cast<double>(k * t) / static_cast<double>(n);
      sum += std::complex<double>(x[t]) * std::polar(1.0, angle);
    }
    out[k] = Complex(static_cast<float>(sum.real()), static_cast<float>(sum.imag()));
  }
  return out;
}

std::vector<float> sine(std::size_t n, float fs, float hz, float amplitude, float phase = 0.0f) {
  std::vector<float> s(n);
  for (std::size_t i = 0; i < n; ++i) s[i] = amplitude * std::sin(kTwoPi * hz * i / fs + phase);
  return s;
}
}  // namespace

void test_fft_matches_naive_dft() {
  std::mt19937 rng(7);
  std::uniform_real_distribution<float> u(-1.0f, 1.0f);
  for (std::size_t n : {8u, 64u, 512u}) {
    std::vector<Complex> x(n);
    for (auto& v : x) v = Complex(u(rng), u(rng));
    const auto expected = naiveDft(x);
    evm::Fft fft(n);
    fft.forward(x.data());
    for (std::size_t k = 0; k < n; ++k) {
      TEST_ASSERT_FLOAT_WITHIN(2e-4f * n, expected[k].real(), x[k].real());
      TEST_ASSERT_FLOAT_WITHIN(2e-4f * n, expected[k].imag(), x[k].imag());
    }
  }
}

void test_two_real_packing_equals_separate_transforms() {
  constexpr std::size_t n = 256;
  std::mt19937 rng(3);
  std::normal_distribution<float> g(0.0f, 1.0f);
  std::vector<float> a(n), b(n);
  for (std::size_t i = 0; i < n; ++i) { a[i] = g(rng); b[i] = g(rng); }

  evm::Fft fft(n);
  std::vector<Complex> packedA(n / 2 + 1), packedB(n / 2 + 1), aloneA(n / 2 + 1), aloneB(n / 2 + 1);
  fft.forwardTwoReal(a.data(), b.data(), packedA.data(), packedB.data());
  fft.forwardReal(a.data(), aloneA.data());
  fft.forwardReal(b.data(), aloneB.data());
  for (std::size_t k = 0; k <= n / 2; ++k) {
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, std::abs(aloneA[k]), std::abs(packedA[k]));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, std::abs(aloneB[k]), std::abs(packedB[k]));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, aloneA[k].real(), packedA[k].real());
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, aloneB[k].imag(), packedB[k].imag());
  }
}

void test_spectrum_energy_equals_signal_variance() {
  // Parseval: the mean square summed over all bins is the variance of the signal.
  constexpr std::size_t n = 2048;
  std::mt19937 rng(11);
  std::normal_distribution<float> g(0.0f, 0.05f);
  std::vector<float> x(n), y(n), z(n);
  double variance = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    x[i] = 1.0f + g(rng);  // offset must not matter
    y[i] = z[i] = 0.0f;
    variance += (x[i] - 1.0) * (x[i] - 1.0);
  }
  variance /= n;
  evm::SpectrumAnalyzer analyzer(n);
  std::array<evm::Spectrum, 3> spectra;
  analyzer.analyze(x.data(), y.data(), z.data(), 1600.0f, spectra);
  double total = 0.0;
  for (float v : spectra[0].meanSquare) total += v;
  // White noise through a Hann window: within a few percent for one window.
  TEST_ASSERT_FLOAT_WITHIN(0.05 * variance, variance, total);
}

void test_tone_frequency_and_amplitude_between_bins() {
  constexpr std::size_t n = 2048;
  constexpr float fs = 1600.0f;
  const float binHz = fs / n;
  evm::SpectrumAnalyzer analyzer(n);
  std::array<evm::Spectrum, 3> spectra;
  const std::vector<float> zero(n, 0.0f);
  // Tones at, between and a quarter of a bin away from bin centres.
  for (float offset : {0.0f, 0.25f, 0.5f, 0.73f}) {
    const float hz = (25.0f + offset) * binHz;
    const auto x = sine(n, fs, hz, 0.02f, 0.4f);
    analyzer.analyze(x.data(), zero.data(), zero.data(), fs, spectra);
    const auto bin = spectra[0].peakBin(5.0f, 100.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.03f * binHz, hz, spectra[0].interpolatedFrequency(bin));
    TEST_ASSERT_FLOAT_WITHIN(0.02f * 0.02f, 0.02f, spectra[0].toneAmplitude(bin));
  }
}

void test_band_rms_isolates_tones() {
  constexpr std::size_t n = 2048;
  constexpr float fs = 1600.0f;
  auto x = sine(n, fs, 40.0f, 0.03f);
  const auto high = sine(n, fs, 400.0f, 0.01f);
  for (std::size_t i = 0; i < n; ++i) x[i] += high[i];
  const std::vector<float> zero(n, 0.0f);
  evm::SpectrumAnalyzer analyzer(n);
  std::array<evm::Spectrum, 3> spectra;
  analyzer.analyze(x.data(), zero.data(), zero.data(), fs, spectra);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.03f / std::sqrt(2.0f), spectra[0].bandRms(10.0f, 100.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.01f / std::sqrt(2.0f), spectra[0].bandRms(300.0f, 500.0f));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_fft_matches_naive_dft);
  RUN_TEST(test_two_real_packing_equals_separate_transforms);
  RUN_TEST(test_spectrum_energy_equals_signal_variance);
  RUN_TEST(test_tone_frequency_and_amplitude_between_bins);
  RUN_TEST(test_band_rms_isolates_tones);
  return UNITY_END();
}
