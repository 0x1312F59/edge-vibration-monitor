# Contributing

Thanks for your interest in improving `edge-vibration-monitor`.

## Ground rules

- **The analysis core stays portable.** Code in `lib/vibration` must not depend on
  Arduino or ESP-IDF, so it keeps running in the native tests and the simulator.
- **Prove changes with numbers.** A change to the analysis needs a test against a known
  answer, and the output of `tools/simulator/simulator evaluate` before and after.
- **Firmware must not block sampling.** Nothing in the main loop may hold the CPU long
  enough to delay the sampling task by 40 ms (the FIFO's capacity).

## Before opening a pull request

```console
$ pio test -e native
$ pio run -e esp32dev
$ make -C tools/simulator && tools/simulator/simulator evaluate
$ cd backend && docker compose --profile demo up -d && python3 smoke_test.py
```

Results from real machines are especially welcome: the machine, its speed, how the
sensor was mounted, and what the dashboard showed.
