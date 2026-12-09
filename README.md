# Zephyr Emulated Sensor Monitor

A small [Zephyr RTOS](https://github.com/zephyrproject-rtos/zephyr) application that reads an
**emulated ADT7420 temperature sensor** and exposes its readings through custom **Zephyr shell**
commands. It runs on the `native_sim` board, so it builds and runs on a Linux PC with no hardware.

![CI](https://github.com/Tag0305/zephyr-sensor-monitor/actions/workflows/build.yml/badge.svg)

## What it demonstrates

| Zephyr feature | Where |
| --- | --- |
| **Devicetree**: the sensor is declared as an I2C device on the emulated bus `i2c0` | `app.overlay` |
| **Device model and sensor driver API**: Zephyr's real ADT7420 driver is used through `sensor_sample_fetch()` / `sensor_channel_get()` | `src/monitor.c` |
| **Device emulation**: the emulator's backend API (`emul_sensor_backend_set_channel()`) injects temperatures as Q31 fixed-point values | `src/simulator.c` |
| **Kernel**: a dedicated sampling thread, mutexes for shared state, a semaphore to wake the thread when the interval changes | `src/monitor.c` |
| **Shell**: a `tempmon` command tree with subcommands and argument validation | `src/shell_cmds.c` |
| **Kconfig**: app and board-specific configuration fragments | `prj.conf`, `boards/` |
| **Testing**: Ztest suite run by Twister, plus GitHub Actions CI | `tests/`, `.github/workflows/` |

## How it works

```
 tempmon shell commands ──► monitor (thread, stats, threshold alerts)
                                  │  sensor API
                                  ▼
                 Zephyr ADT7420 driver  ──I2C──►  emulated i2c0 controller
                                                        │
                 simulator ── emul backend API ──►  ADT7420 emulator (registers)
```

1. `app.overlay` places an `adi,adt7420` node at address `0x48` on `native_sim`'s emulated I2C
   controller. Zephyr builds both the real driver and its emulator for that node.
2. The **simulator** drives the emulator: by default the temperature drifts between 22 and 30 C
   with a little noise; `tempmon sim set <C>` holds it at a fixed value.
3. The **monitor thread** samples the sensor through the standard sensor API at a configurable
   interval, keeps last/min/max/average, and logs an alert when a threshold is crossed (with
   0.5 C hysteresis so it does not flap).
4. Temperatures are handled as integer millidegrees Celsius throughout, so the app needs no
   floating point.

## Build and run

Requirements: Linux (or WSL2 on Windows), Python 3.10+, CMake, Ninja and GCC. `native_sim` uses
the host compiler, so the Zephyr SDK is not needed.

```bash
# 1. Create a west workspace that fetches this app plus Zephyr v4.5.0
pip install west
west init -m https://github.com/Tag0305/zephyr-sensor-monitor --mr main zephyr-ws
cd zephyr-ws
west update --narrow -o=--depth=1
pip install -r zephyr/scripts/requirements-base.txt

# 2. Build for the 64-bit native simulator
export ZEPHYR_TOOLCHAIN_VARIANT=host
west build -b native_sim/native/64 -d build zephyr-sensor-monitor

# 3. Run it (Ctrl+C to quit)
./build/zephyr/zephyr.exe
```

The 32-bit `native_sim` board also works if your system has `gcc-multilib` installed.

## Shell commands

| Command | What it does |
| --- | --- |
| `tempmon read` | Read the sensor now |
| `tempmon stats` | Show samples, last/min/max/average, interval, mode and threshold |
| `tempmon reset` | Clear the statistics |
| `tempmon interval [ms]` | Show or set the sampling interval (100 to 60000 ms) |
| `tempmon threshold [C\|off]` | Show, set or disable the high-temperature alert |
| `tempmon sim set <C>` | Hold the emulated sensor at a temperature (-40 to 150 C) |
| `tempmon sim auto` | Return to the automatic drift |
| `sensor get adt7420@48` | Zephyr's built-in sensor shell, reading the same device |

Example session:

```
tempmon:~$ tempmon read
Temperature: 25.687 C
tempmon:~$ tempmon threshold 35
Alert when temperature goes above 35.000 C
tempmon:~$ tempmon sim set 40.5
Emulated sensor held at 40.500 C
tempmon:~$ [00:00:03.940,000] <wrn> monitor: ALERT: 40.500 C is above threshold 35.000 C
tempmon:~$ tempmon sim set 20
Emulated sensor held at 20.000 C
tempmon:~$ [00:00:05.200,000] <inf> monitor: Alert cleared: 20.000 C
tempmon:~$ tempmon stats
Samples   : 19 (errors: 0)
Last      : 22.687 C at 6250 ms uptime
Min / Max : 20.000 C / 40.500 C
Average   : 29.065 C
Interval  : 200 ms
Mode      : auto (drifting)
Threshold : 35.000 C
```

## Tests

The Ztest suite in `tests/sensor_monitor` checks positive and negative readings across the
sensor's range, rejection of out-of-range values, interval limits, threshold handling, and that
the sampling thread collects statistics.

```bash
zephyr/scripts/twister -T zephyr-sensor-monitor/tests -p native_sim/native/64
```

GitHub Actions runs the build, a shell smoke test and the Twister suite on every push.

## A bug worth noting

Converting millidegrees to the emulator's Q31 format first used
`(int64_t)temp_mc * BIT(23)`. On a 64-bit host, `BIT()` is an `unsigned long`, so the
multiplication was done unsigned and negative temperatures came back as nonsense
(-3.5 C read as 148 C). Casting `BIT()` to `int64_t` fixed it, and the negative-value test now
covers it.

## Project layout

```
.
├── CMakeLists.txt
├── prj.conf                    # Kconfig: sensor, emulation, shell, logging
├── app.overlay                 # Devicetree: emulated ADT7420 on i2c0
├── boards/                     # native_sim-specific Kconfig
├── src/
│   ├── main.c                  # Starts the monitor
│   ├── monitor.c/.h            # Sampling thread, statistics, threshold alerts
│   ├── simulator.c/.h          # Drives the emulator through its backend API
│   └── shell_cmds.c            # "tempmon" shell commands
├── tests/sensor_monitor/       # Ztest suite (run with Twister)
├── west.yml                    # Pins Zephyr v4.5.0
└── .github/workflows/build.yml # CI
```

## License

Apache-2.0, the same license as Zephyr.
