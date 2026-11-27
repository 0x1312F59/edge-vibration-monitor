#pragma once

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace evm {

/// Physically motivated vibration of a small fan, for tests and the simulator.
///
/// A healthy fan shows its running speed (1x) from residual imbalance, the
/// blade-pass frequency, a little motor hum at twice the mains frequency and
/// sensor noise. Faults change this signature the way they do on real machines:
/// imbalance grows 1x, misalignment grows 2x, and a bearing defect adds periodic
/// impacts that ring a structural resonance.
struct FanModel {
  float speedHz = 20.0f;         ///< 1200 RPM
  int blades = 3;
  float imbalanceG = 0.010f;     ///< 1x amplitude, radial (x and y)
  float misalignmentG = 0.002f;  ///< 2x amplitude, axial (z)
  float bladePassG = 0.004f;
  float mainsHz = 50.0f;
  float humG = 0.002f;           ///< at 2x mains
  float bearingImpactG = 0.0f;   ///< peak of each impact; 0 means a healthy bearing
  float bearingDefectOrder = 3.57f;  ///< outer-race defect frequency / running speed
  float resonanceHz = 300.0f;
  float noiseG = 0.003f;         ///< per sample, roughly the ADXL345 noise floor
  float speedJitter = 0.002f;    ///< relative window-to-window speed variation
  bool running = true;
};

/// Generates consecutive windows of three-axis samples in g (z includes gravity).
class FanSignal {
 public:
  FanSignal(float sampleRateHz, std::uint32_t seed) : sampleRateHz_(sampleRateHz), rng_(seed) {}

  void generate(const FanModel& m, std::size_t n, std::vector<float>& x, std::vector<float>& y,
                std::vector<float>& z) {
    constexpr double kTwoPi = 6.28318530717958647692;
    x.resize(n);
    y.resize(n);
    z.resize(n);
    std::normal_distribution<float> noise(0.0f, m.noiseG);
    std::normal_distribution<double> jitter(0.0, m.speedJitter);
    const double speed = m.running ? m.speedHz * (1.0 + jitter(rng_)) : 0.0;
    const double dt = 1.0 / sampleRateHz_;
    const double impactPeriod = speed > 0 ? 1.0 / (speed * m.bearingDefectOrder) : 0.0;

    for (std::size_t i = 0; i < n; ++i, time_ += dt) {
      double vx = 0.0, vy = 0.0, vz = 1.0;  // gravity on z
      if (m.running) {
        phase_ += kTwoPi * speed * dt;
        const double hum = m.humG * std::sin(kTwoPi * 2.0 * m.mainsHz * time_);
        // Imbalance is a rotating force: it appears in quadrature on the two radial axes.
        vx += m.imbalanceG * std::cos(phase_) + m.bladePassG * std::sin(m.blades * phase_) + hum;
        vy += m.imbalanceG * std::sin(phase_) + 0.7 * m.bladePassG * std::cos(m.blades * phase_);
        vz += m.misalignmentG * std::sin(2.0 * phase_ + 0.3) + 0.5 * hum;
        if (m.bearingImpactG > 0.0f) {
          const double sinceImpact = std::fmod(time_, impactPeriod);
          const double ring = m.bearingImpactG * std::exp(-sinceImpact * 400.0) *
                              std::sin(kTwoPi * m.resonanceHz * sinceImpact);
          vx += ring;
          vy += 0.6 * ring;
        }
      }
      x[i] = static_cast<float>(vx) + noise(rng_);
      y[i] = static_cast<float>(vy) + noise(rng_);
      z[i] = static_cast<float>(vz) + noise(rng_);
    }
  }

 private:
  float sampleRateHz_;
  std::mt19937 rng_;
  double time_ = 0.0;
  double phase_ = 0.0;
};

}  // namespace evm
