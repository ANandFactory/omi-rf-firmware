# Omi CV1 RF Test Firmware

BLE radio validation firmware for the Omi CV1 nRF5340 wearable.

Tests BLE identity, passive scan (RX chain), NUS echo throughput, PER, and connection stability. Stripped config — no WiFi, mic, SD, IMU, or Opus.

## Quick Start

```bash
# 1. Install NCS v2.9.0 (one-time)
# Follow: https://docs.nordicsemi.com/bundle/ncs-latest/page/nrf/installation.html
# Default location: ~/ncs/v2.9.0

# 2. Place BSP alongside this directory
#    (already done if you extracted the source archive)
ls ../omi-cv1-bsp/boards/omi   # should exist

# 3. Build
make build

# 4. Flash (connect J-Link to Omi board)
make flash

# 5. Run tests
make test

# Or do it all at once:
make all
```

If NCS is installed elsewhere:
```bash
make build NCS_DIR=/path/to/ncs/v2.9.0
```

## Prerequisites

| Tool | Version | Notes |
|------|---------|-------|
| **nRF Connect SDK** | **v2.9.0** | [Install guide](https://docs.nordicsemi.com/bundle/ncs-latest/page/nrf/installation.html) |
| **Zephyr SDK** | **0.16.8** | [Download](https://github.com/zephyrproject-rtos/sdk-ng/releases/tag/v0.16.8) → extract → run `setup.sh` |
| west, cmake, ninja, dtc | any | Installed with NCS |
| python3 | 3.10+ | Required by NCS build system |
| **nRF Command Line Tools** | any | [Download](https://www.nordicsemi.com/Products/Development-tools/nrf-command-line-tools/download) (includes nrfjprog) |
| **J-Link** | **>= 8.80** | [Download](https://www.segger.com/downloads/jlink/) |
| Serial terminal | any | picocom (Linux/macOS), PuTTY (Windows) — set `UART_TERM=<name>` |

Run `make doctor` to verify your environment.

## Daily Workflow

```
  edit src/     →     make build     →     make flash     →     make test
     ↑                                                              │
     └──────────────── fix & iterate ───────────────────────────────┘
```

```bash
make build              # incremental ~10s, clean ~60s
make flash              # programs both APP + NET cores
make test               # sends 'rf_test' command, prints PASS/FAIL summary
make monitor            # interactive UART shell (manual commands)
make all                # build + flash + test in one shot
```

## Multiple J-Links

```bash
make info                       # shows connected J-Link serial numbers
make flash SERIAL=69730329      # flash specific probe
make test SERIAL=69730329       # test specific device
```

## Windows / Cross-Platform Notes

UART auto-detect works on macOS and Linux. On Windows, set the port explicitly:

```bash
make test UART_DEV=COM3
make monitor UART_DEV=COM3 UART_TERM=putty
```

## Shell Commands

Connect via `make monitor` (230400 baud). Type `help` for all commands.

| Command | What it tests |
|---------|---------------|
| `rf_test` | Full RF suite: BLE identity + scan |
| `rf_test ble` | BLE-only subset |

The host-side `ble_mfg_suite.py` drives throughput, PER, bond-cycle, and stability tests over GATT (connects to the NUS service exposed by this firmware).

## Test Output Format

```
RF_TEST_START
RESULT|rf_ble_id|P|1|||bool|0|addr=DE:AD:BE:EF:12:34_device=0494A11CD68D0441
RESULT|rf_ble_scan|P|50|1|999|devices|3004|best_rssi=-69
RF_TEST_END|2P|0F|3045ms
```

`RF_TEST_END|<pass>P|<fail>F|<duration>ms`

## Project Structure

```
omi-rf-firmware/            ← this repo (west manifest + app source)
├── west.yml                # pulls NCS v2.9.0 + omi-cv1-bsp
├── Makefile                # build / flash / test / monitor
├── CMakeLists.txt          # Zephyr project
├── prj.conf                # BLE-only Kconfig (minimal footprint)
├── app.overlay             # UART 230400 baud
├── pm_static.yml           # partition map (no MCUboot)
├── sysbuild.conf           # MCUboot=n
├── sysbuild/
│   └── ipc_radio.conf      # NET core BLE HCI config
└── src/
    ├── main.c              # BLE init, RF switch, advertising
    └── rf_test.c           # BLE identity, scan, NUS echo service
```

omi-rf/                     ← workspace root
├── .west/                  # west metadata
├── app/                    ← this repo (you work here)
├── modules/
│   └── omi-cv1-bsp/       # board definition (auto-fetched)
├── nrf/                    # NCS v2.9.0 (auto-fetched)
├── zephyr/                 # Zephyr RTOS (auto-fetched)
├── bootloader/             # MCUboot (auto-fetched)
└── ...                     # other NCS modules
```

## Submitting Changes

```bash
# Make your changes, commit with git
git add -A && git commit -m "fix: describe your change"

# Submit patches via the CLI
omi-rf patch
```
