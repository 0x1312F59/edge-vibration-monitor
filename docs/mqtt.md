# MQTT interface

All topics start with `evm/<device>/`, where `<device>` is `EVM_DEVICE_ID`.

| Topic | Direction | Payload |
|---|---|---|
| `evm/<device>/features` | device → broker | JSON, one message per window (1.28 s) |
| `evm/<device>/spectrum` | device → broker | JSON, every 4th window |
| `evm/<device>/status` | device → broker | `online`, or `offline` published by the broker as the device's last will; retained |
| `evm/<device>/cmd` | broker → device | `relearn`: discard the baseline and learn again |

## `features`

| Field | Unit | Meaning |
|---|---|---|
| `seq` | | Window counter since boot |
| `uptime_s` | s | Time since boot |
| `health` | | `learning`, `idle`, `normal`, `warning` or `alarm` |
| `health_code` | | Same as a number: 0 to 4 in that order |
| `score` | | Anomaly score (RMS of feature z-scores) |
| `top_feature`, `top_z` | | Feature deviating most from the baseline, and its z-score |
| `learning_progress` | 0-1 | Progress of baseline learning |
| `sample_rate_hz` | Hz | Measured sample rate |
| `speed_hz`, `speed_rpm` | Hz, RPM | Running speed estimate |
| `velocity_mm_s` | mm/s | Overall velocity RMS (vector sum of the axes) |
| `{x,y,z}_rms_g` | g | Acceleration RMS per axis |
| `{x,y,z}_peak_g` | g | Largest deviation per axis |
| `{x,y,z}_crest` | | Crest factor per axis |
| `{x,y,z}_kurtosis` | | Kurtosis per axis |
| `{x,y,z}_velocity_mm_s` | mm/s | Velocity RMS per axis |
| `harmonic_{1,2,3}x_g` | g | Amplitude at 1x, 2x, 3x running speed |
| `band_{1..4}_g` | g | Acceleration RMS in 10-100, 100-200, 200-300, 300-400 Hz |
| `processing_ms` | ms | Analysis time of the window |
| `fifo_overruns` | | Times the sensor FIFO overflowed (cumulative) |
| `dropped_windows` | | Windows skipped because analysis fell behind (cumulative) |

## `spectrum`

`seq`, `grid_hz` (4) and fields `b000` to `b099`: the resultant spectrum on a fixed 4 Hz
grid from 0 to 400 Hz, in mg. Field `bNNN` covers `[NNN·4, NNN·4 + 4)` Hz. A fixed grid
lets the dashboard plot spectra without knowing each device's exact sample rate.

## Example

```console
$ mosquitto_sub -h <broker> -u evm -P <password> -t 'evm/+/features' -v
evm/fan-1/features {"seq":412,"uptime_s":527,"health":"normal","health_code":2,"score":0.71,...}

$ mosquitto_pub -h <broker> -u evm -P <password> -t evm/fan-1/cmd -m relearn
```
