# Hardware

## Parts

| Part | Notes |
|---|---|
| ESP32 DevKit (ESP32-WROOM-32) | Any ESP32 board works; adjust the pins in `src/config.h` |
| ADXL345 breakout (e.g. GY-291) | 3-axis, ±2 to ±16 g, 3.9 mg/LSB, 32-sample FIFO |
| 4 jumper wires, USB cable | |
| Something to monitor | A desk fan is ideal for a first test |

## Wiring (I2C)

| ADXL345 | ESP32 DevKit | Why |
|---|---|---|
| VCC / 3V3 | 3V3 | The ADXL345 is a 3.3 V part |
| GND | GND | |
| SDA | GPIO 21 | Default I2C data |
| SCL | GPIO 22 | Default I2C clock |
| CS | 3V3 | High selects I2C instead of SPI |
| SDO | GND | Selects address 0x53 |

Many GY-291 boards already pull CS high and SDO low. If the firmware prints
`ADXL345 not found`, check these two pins first.

## Mounting

Vibration measurements are only as good as the mounting:

- **Rigid.** Screw, glue or use strong double-sided tape. A loose sensor adds its own
  rattle and resonances. Hot glue on a fan's motor housing works well for a demo.
- **Close to the bearing**, on the motor or fan housing, not on a thin cover panel.
- **Same place every time.** The baseline belongs to the mounting point. If the sensor
  is moved, publish `relearn`.

## Demo with a desk fan

1. Mount the sensor on the fan's motor housing and power the ESP32.
2. Switch the fan on at the speed you will use, and let it run healthy for about two
   minutes while the dashboard shows `Learning`, then `Normal`.
3. Stop the fan. The state becomes `Idle`, not an alarm.
4. Fix a small weight to the tip of one blade: a coin or a few paper clips with tape.
   This is an imbalance, the most common fault of rotating machines.
5. Run the fan again. The 1x harmonic and the velocity rise, the anomaly score crosses
   the thresholds, and the state goes to `Warning` or `Alarm` with `harmonic_1x` or a
   velocity feature as the top contributor.
6. Remove the weight and the state returns to `Normal`.

Changing the fan's speed setting changes its vibration signature too, and is reported
as an anomaly. Learn at the speed you monitor, or relearn after changing it.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| `ADXL345 not found` and fast blinking LED | Wiring, or CS/SDO not set for I2C at address 0x53 |
| `fifo_overruns` increasing | The sampling task was blocked for more than 40 ms |
| `dropped_windows` increasing | Analysis takes longer than a window (1.28 s) |
| Sample rate far from 800 Hz | Normal within a few percent; the measured value is used |
| `mqtt connect failed (state -2)` | Broker unreachable: check `EVM_MQTT_HOST` and the port |
| `mqtt connect failed (state 4 or 5)` | Wrong MQTT user or password |
