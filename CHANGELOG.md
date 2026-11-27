# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project adheres to
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-11-27

### Added

- Analysis core: FFT with two-real packing, Hann-windowed spectra, velocity severity,
  running speed and harmonics, crest factor, kurtosis, band energy.
- Baseline learning with flash persistence, z-score anomaly score, state machine with
  debounce and hysteresis, idle detection.
- ESP32 firmware for the ADXL345: FIFO sampling task with double buffering, measured
  sample rate, MQTT with last will and a `relearn` command.
- Backend: Mosquitto, Telegraf, InfluxDB and a provisioned Grafana dashboard.
- Fan simulator for demos and detection evaluation; native unit tests; backend smoke test.
