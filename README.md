# edge-vibration-monitor

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32-orange.svg)](platformio.ini)

Predictive maintenance for rotating machines on a $10 sensor. An ESP32 with an ADXL345
accelerometer analyses vibration on the device, learns what healthy operation looks
like for that particular machine, and raises a warning when a fault such as imbalance,
misalignment or bearing wear starts to develop, long before the machine fails.

![Dashboard during a simulated imbalance](docs/images/dashboard.png)

## Background

Fans, pumps, motors and compressors rarely fail without warning: an imbalance, a
misaligned coupling or a worn bearing changes how the machine vibrates weeks before it
breaks down. The problem is noticing in time.

- **Manual inspection** with a handheld analyser happens monthly at best, and faults
  that develop between rounds are missed.
- **Commercial wireless sensors** solve this but cost hundreds of dollars per
  measurement point, which rules them out for the many small machines in a workshop
  or a building.
- **Streaming raw vibration** to a server for analysis needs 4.8 KB/s per sensor even
  at a modest 800 Hz, plus storage and compute for every machine.
- **Fixed thresholds** do not work well either: a value that is normal for one fan is
  alarming for another, and depends on where the sensor is mounted.

This project does the analysis on the sensor itself. Each 1.28 s window of vibration is
reduced to the features a vibration analyst looks at (velocity severity, running-speed
harmonics, impulsiveness, band energy), compared against a baseline the device learned
from the same machine running healthy, and turned into a stable health state. Only
those results are sent over MQTT (about 0.9 KB/s), and a Grafana dashboard shows the
state, the trends and the live spectrum.

## How it works

```text
ADXL345 ──I2C──▶ sampler task ──▶ window (1024 samples × 3 axes, 1.28 s)
 800 Hz FIFO     double buffer        │
                                      ▼
            remove mean ─▶ Hann window ─▶ FFT ─▶ features ─▶ z-scores vs ─▶ state machine
                                                  (15)       learned        (debounce +
                                                             baseline       hysteresis)
                                      │
ESP32 ────────────────────────────────┼──────────────────────────────────────────────────
                                      ▼ MQTT: features, spectrum, status
                        Mosquitto ─▶ Telegraf ─▶ InfluxDB ─▶ Grafana
```

The engineering decisions that make it work:

| Concern | Approach |
|---|---|
| Evenly spaced samples despite Wi-Fi and task jitter | The sensor's FIFO is drained by a high-priority FreeRTOS task into a double buffer; overruns and dropped windows are counted and published |
| Sensor clock is not exactly 800 Hz | The real sample rate is measured and used for every frequency |
| I2C bandwidth | 800 Hz, the highest rate the ADXL345 datasheet recommends over 400 kHz I2C |
| Tones fall between FFT bins | Amplitude from the energy around the peak, frequency from Gaussian interpolation; both accurate wherever the tone lands |
| Severity in standard terms | Acceleration integrated to velocity in the frequency domain, as in ISO 10816 / 20816 |
| "Normal" differs per machine | A baseline of 15 features learned per machine (Welford), stored in flash |
| Noisy scores, flapping alarms | Score = RMS of z-scores with a floor on each feature's spread; debounce and hysteresis on the state |
| A stopped machine is not a fault | Windows below 0.3 mm/s are reported as `idle` and never learned |
| CPU budget | Three axes in two FFTs by packing two real signals into one complex transform |

[docs/signal-processing.md](docs/signal-processing.md) explains each step and the maths
behind it.

## Detection performance

Measured on a simulated fan (`tools/simulator/simulator evaluate`, 20 runs per case).
Each fault is applied after the baseline was learned; the alarm needs 3 consecutive
windows above the threshold, so 3 windows (3.8 s) is the fastest possible response.

| Fault | Size | Detected | Windows to alarm |
|---|---|---|---|
| Imbalance (1x) | 1.5× | 1 / 20 | 17 |
| | 2× | 20 / 20 | 3 |
| Misalignment (2x) | 2× | 0 / 20 | - |
| | 3× | 20 / 20 | 3 |
| Bearing impacts | 0.02 g | 0 / 20 | - |
| | 0.03 g | 20 / 20 | 3 |

On the healthy fan the score stays at a median of 0.62 and a maximum of 1.74 over
5,000 windows, against a warning threshold of 3: no false warnings or alarms.

These numbers come from a model, not from real machines. They show that the pipeline
behaves as designed; real sensitivity depends on the machine, the mounting and the noise.

## Getting started

### Try it without hardware

The backend includes a simulated fan that runs the same analysis code as the firmware
and loops through learning, healthy operation, a developing imbalance, a stop for
service and bearing wear (about 11 minutes per loop).

```console
$ cd backend
$ cp .env.example .env
$ docker compose --profile demo up -d
$ python3 smoke_test.py        # checks that every dashboard panel receives data
```

Open http://localhost:3000 (user `admin`, password `admin` unless changed in `.env`).

### With an ESP32 and an ADXL345

1. Wire the sensor (I2C: SDA to GPIO 21, SCL to GPIO 22, CS to 3V3, SDO to GND). See
   [docs/hardware.md](docs/hardware.md) for details and mounting advice.
2. Start the backend as above, without `--profile demo`.
3. Configure the firmware:

   ```console
   $ cp src/secrets.example.h src/secrets.h   # Wi-Fi, broker address and MQTT credentials
   ```

4. Build and flash with [PlatformIO](https://platformio.org):

   ```console
   $ pio run -e esp32dev -t upload
   $ pio device monitor
   ```

   The serial monitor prints one line per window: state, score, running speed,
   velocity, top contributing feature, processing time and measured sample rate.

5. Run the machine normally for about two minutes while the baseline is learned. The
   dashboard then shows `Normal`, and a developing fault moves it to `Warning` or `Alarm`.

To learn again, for example after maintenance or after moving the sensor:

```console
$ mosquitto_pub -h <broker> -u evm -P <password> -t evm/fan-1/cmd -m relearn
```

[docs/hardware.md](docs/hardware.md) describes a demo with a desk fan and a coin taped to
one blade. [docs/mqtt.md](docs/mqtt.md) documents every topic and field.

## Testing

```console
$ pio test -e native                  # 21 tests of the analysis core, no hardware
$ pio run -e esp32dev                 # firmware build (needs src/secrets.h)
$ make -C tools/simulator && tools/simulator/simulator evaluate
$ python3 backend/smoke_test.py       # end-to-end check of a running backend
```

The native tests check the analysis against known answers: the FFT against a direct
DFT, energy conservation (Parseval), frequency and amplitude of tones between bins,
velocity against the textbook conversion, kurtosis and crest factor of sines, noise and
impacts, the state machine's debounce and hysteresis, and end-to-end detection of
imbalance, misalignment and bearing impacts without false alarms on a healthy fan.

## Project layout

```text
lib/vibration/   analysis core in portable C++17: FFT, spectrum, features, baseline,
                 detector, MQTT payloads; shared by firmware, tests and simulator
src/             ESP32 firmware: ADXL345 driver, sampling task, Wi-Fi/MQTT, storage
test/            native unit tests (Unity)
tools/simulator/ simulated fan for demos and the detection evaluation
backend/         Docker Compose stack: Mosquitto, Telegraf, InfluxDB, Grafana
docs/            signal processing, hardware, MQTT reference
```

## Limitations

- **Hardware validation is still in progress.** The firmware builds and the analysis is
  verified in tests and simulation; results from a real fan will be added here.
- **400 Hz bandwidth.** Enough for running speed, harmonics and blade-pass frequencies,
  but professional bearing diagnostics look at kHz-range resonances with envelope
  analysis, which needs a faster sensor (or the ADXL345 over SPI at 3200 Hz).
- **One operating condition per baseline.** A machine that runs at several speeds needs
  a relearn when its speed setting changes, or it is reported as anomalous.
- **ISO 10816 zones are a reference only.** The dashboard colours velocity by the class I
  zones, which assume a properly mounted sensor on an industrial machine.
- **No offline buffering.** Results produced while the broker is unreachable are not
  stored on the device.
- **MQTT without TLS.** Intended for a trusted local network.

## License

[MIT](LICENSE)
