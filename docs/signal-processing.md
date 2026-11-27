# Signal processing

This document explains every step between the accelerometer and the alarm, and why
each step is done the way it is. The code is in [`lib/vibration/src/evm`](../lib/vibration/src/evm).

## 1. Sampling

The ADXL345 samples on its own clock at 800 Hz and buffers up to 32 samples in a FIFO.
A FreeRTOS task reads the FIFO every 10 ms (about 8 samples, a quarter of its capacity),
so samples are evenly spaced no matter what Wi-Fi or the analysis is doing.

- **Why 800 Hz.** The datasheet recommends 1600 and 3200 Hz only with SPI at 2 MHz or
  more, and 800 Hz as the maximum for 400 kHz I2C. 800 Hz gives a 400 Hz analysis band,
  enough for running speed, its harmonics and blade-pass frequencies of fans, pumps
  and motors up to about 3600 RPM.
- **Measured sample rate.** The sensor's clock is not exact. The sampler measures the
  real rate (samples read divided by elapsed time since the first read, which converges
  as the run gets longer) and every frequency is computed from it rather than from the
  nominal 800 Hz.
- **No lost samples.** The task fills one of two window buffers while the application
  analyses the other. A FIFO overflow and a window dropped because analysis fell a full
  window behind are both counted and published (`fifo_overruns`, `dropped_windows`).

## 2. Spectrum

Each window holds 1024 samples per axis: 1.28 s, with 0.78 Hz between frequency bins.

1. **Remove the mean.** This removes gravity and sensor offset, which would otherwise
   dominate bin 0 and leak into neighbouring bins.
2. **Apply a Hann window.** A window that is not a whole number of cycles of each
   tone causes spectral leakage. The Hann window keeps leakage within a few bins.
3. **FFT.** A radix-2 FFT with precomputed twiddles. The x and y axes are packed into
   one complex FFT as `x + i·y` and separated with conjugate symmetry
   (`X[k] = (Z[k] + Z*[N−k]) / 2`), so three axes cost two FFTs.
4. **Mean square per bin.** Each bin is scaled to its share of the signal's variance:

   `ms[k] = 2 |X[k]|² / (N · Σ w²)`

   With this scaling, summing bins gives the RMS² of the signal in that band
   (Parseval), whatever the window. The tests check this against the time-domain variance.

### Tones between bins

A tone rarely sits exactly on a bin. Reading the peak bin's height underestimates its
amplitude by up to 15% (scalloping loss) and its frequency by up to half a bin.

- **Amplitude** is taken from energy instead: the bins within ±2 of the peak hold more
  than 99.9% of a tone's energy through a Hann window, so `A = √(2 · Σ ms)` is accurate
  wherever the tone falls.
- **Frequency** is refined by Gaussian interpolation of the three bins around the peak,
  `δ = ½ (ln a₋ − ln a₊) / (ln a₋ − 2 ln a₀ + ln a₊)`, accurate to a few hundredths of a
  bin for a Hann window.

## 3. Features

| Feature | Definition | Responds to |
|---|---|---|
| Velocity RMS (per axis) | Acceleration spectrum integrated to velocity, `v = a / (2πf)`, summed over 10 Hz to Nyquist, in mm/s | Overall severity; the quantity used by ISO 10816 / 20816 |
| Acceleration RMS (per axis) | Time-domain RMS after mean removal | Overall energy, including higher frequencies |
| Crest factor | Peak / RMS | Short impacts (bearing defects, looseness) |
| Kurtosis | `E[d⁴] / E[d²]²`; 3 for random vibration, 1.5 for a sine | Impulsiveness, an early bearing indicator |
| Running speed | Largest peak between 5 and 60 Hz, interpolated | Context for the harmonics |
| 1x, 2x, 3x amplitude | Tone amplitude at multiples of running speed | 1x: imbalance; 2x: misalignment; several: looseness |
| Band RMS | 10-100, 100-200, 200-300, 300-400 Hz | Where new energy appears, e.g. excited resonances |

Velocity is integrated in the frequency domain because integrating samples in the time
domain accumulates drift from any offset or low-frequency noise.

## 4. Baseline

What "normal" means differs between machines and even between mounting points, so
fixed thresholds either miss faults or raise false alarms. Instead, the monitor learns
each machine's own healthy behaviour.

- During the first 100 windows of operation (about two minutes), the mean and standard
  deviation of 15 features are learned with Welford's algorithm, which is numerically
  stable and needs no sample storage.
- Windows in which the machine is stopped (overall velocity below 0.3 mm/s) are not
  learned, and are reported as `idle` rather than scored.
- The baseline is stored in flash (NVS) and survives reboots. Publishing `relearn` to
  `evm/<device>/cmd` discards it, for example after maintenance.

## 5. Score

Each feature is turned into a z-score against the baseline:

`z = (x − μ) / max(σ, 0.05·|μ|, 10⁻⁶)`

The floor on the spread matters: a feature that happened to be very steady while
learning would otherwise produce huge z-scores from tiny, harmless changes. The window's
anomaly score is the RMS of the 15 z-scores, and the feature with the largest |z| is
reported as the top contributor, which hints at the kind of fault.

## 6. State

The score is noisy from window to window. The state machine turns it into a stable
`normal` / `warning` / `alarm`:

- **Thresholds:** warning at 3, alarm at 6.
- **Debounce:** a level is entered or left only after 3 consecutive windows agree,
  so one outlier window never raises an alarm.
- **Hysteresis:** a level is left only when the score drops 0.5 below its threshold,
  so a score hovering at the threshold does not flap.

## 7. Detection performance

`tools/simulator/simulator evaluate` runs the pipeline on a physically motivated fan
model (running speed with residual imbalance, blade pass, motor hum, sensor noise; faults
grow 1x, 2x, or add bearing impacts ringing a 300 Hz resonance) with 20 random seeds per
case. These are simulation results; see the README for their limits.
