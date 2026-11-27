#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace evm {

/// Running mean and variance of a feature vector (Welford's algorithm), used to
/// learn what "healthy" looks like for one particular machine.
template <std::size_t N>
class Baseline {
 public:
  using Vector = std::array<float, N>;

  /// Plain-old-data snapshot for persisting the baseline across reboots.
  struct State {
    std::uint32_t magic = kMagic;
    std::uint32_t featureCount = N;
    std::uint32_t count = 0;
    std::array<double, N> mean{};
    std::array<double, N> m2{};
  };

  void reset() { state_ = State{}; }

  void add(const Vector& x) {
    ++state_.count;
    for (std::size_t i = 0; i < N; ++i) {
      const double delta = x[i] - state_.mean[i];
      state_.mean[i] += delta / state_.count;
      state_.m2[i] += delta * (x[i] - state_.mean[i]);
    }
  }

  std::uint32_t count() const { return state_.count; }
  double mean(std::size_t i) const { return state_.mean[i]; }
  double stddev(std::size_t i) const {
    return state_.count > 1 ? std::sqrt(state_.m2[i] / (state_.count - 1)) : 0.0;
  }

  const State& state() const { return state_; }

  /// Restores a snapshot; returns false (and leaves the baseline empty) if it is not
  /// a snapshot of a baseline with the same features.
  bool restore(const State& state) {
    if (state.magic != kMagic || state.featureCount != N) {
      reset();
      return false;
    }
    state_ = state;
    return true;
  }

 private:
  static constexpr std::uint32_t kMagic = 0x45564d31;  // "EVM1"
  State state_;
};

}  // namespace evm
