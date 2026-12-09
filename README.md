<p align="center">
  <img src="docs/images/banner.svg" alt="A TV on a dark wall, with LEDs behind it lighting the wall in the colours at each edge of the picture" width="100%">
</p>

<h1 align="center">TV Ambilight for WLED</h1>

<p align="center">
  A camera watches your TV. One ESP32 turns the picture into light on the wall behind it.<br>
  No PC, no HDMI box, no cloud: just a WLED usermod.
</p>

<p align="center">
  <img alt="ESP32-S3 / ESP32" src="https://img.shields.io/badge/chip-ESP32--S3%20%C2%B7%20ESP32-3d6cf0">
  <img alt="WLED 17.0.0-dev" src="https://img.shields.io/badge/WLED-17.0.0--dev-f0b35a">
  <img alt="Camera OV2640" src="https://img.shields.io/badge/camera-OV2640-3fc6b0">
  <img alt="Status: not yet tested on hardware" src="https://img.shields.io/badge/hardware-not%20yet%20tested-e8453c">
</p>

---

An OV2640 camera sits in front of the TV and takes a small picture five times a second. The ESP32 straightens the
camera's angled view of the screen, averages it into zones, and colours each LED of the strip behind the TV to match
the part of the picture nearest to it.

It is built as a **WLED usermod** that adds a **TV Ambilight** effect. Everything WLED already does keeps working:
the official app, the web UI, presets, playlists, segments, schedules, the JSON API and Home Assistant.

> [!NOTE]
> **Project status:** all the software is written and compiles for all three boards, and the image-processing code
> passes its unit tests on a PC. It has **not yet been run on real hardware**: camera, LEDs and timing still need
> checking. The checklist is in [docs/testing.md](docs/testing.md).

## Features

- **One board does everything.** Capture, image processing and LED output all run on the ESP32.
- **A real WLED effect.** Pick *TV Ambilight* in the app like any other effect, save it in presets, run it on a segment.
- **Angle correction.** Drag the four corners of the TV in the camera picture; the zones follow the screen even when the camera looks at it from an angle.
- **Smooth, calm colours.** Fades are time-based, and each LED blends its nearest zones so colour flows along the strip instead of jumping.
- **Colour control.** Saturation, gain, gamma, minimum and maximum brightness, per-channel calibration, black-bar and black-screen handling.
- **Calibration page** at `http://<wled-ip>/ambilight` with the live camera picture, zone grid and zone colours.
- **TV-mode switch** over the JSON API: `{"TVAmbilight":{"on":true}}`, also as a button on the Info page.
- **Camera only when needed.** It starts when a segment uses the effect and stops 10 seconds after, releasing its memory.
- **Built-in diagnostics** on the Info page: frame rate, capture and decode times, latency, memory, task stack.

## How it works

The ESP32 has two processor cores. The slow camera work runs on one; WLED and the effect run on the other and never
wait for the camera.

```mermaid
flowchart LR
  subgraph core0 ["Core 0: camera task, 5 fps"]
    A["OV2640<br>160×120 JPEG"] --> B["Decode at 1/4 size<br>40×30"] --> C["Average into zones<br>4×4, angle-corrected"]
  end
  subgraph core1 ["Core 1: WLED"]
    D["Colour correction"] --> E["Time-based smoothing"] --> F["Blend zones per LED"] --> G["WLED output<br>brightness, segments"]
  end
  C -- "latest zones" --> D
```

The image-processing code (zone grid, averaging, colour, smoothing, LED mapping) is plain C++ in
[`usermods/tv_ambilight/core/`](usermods/tv_ambilight/core), so it is tested on a PC without any hardware.

## Hardware

| Board | Build environment | Notes |
|---|---|---|
| **ESP32-S3-DevKitC-1 N16R8** (recommended) | `esp32s3_n16r8_tvamb` | 8 MB PSRAM holds the camera frames; plenty of free pins |
| ESP32 DevKit V1 | `esp32dev_tvamb` | Works without PSRAM; tighter on memory; not with the sound-reactive usermod |
| AI-Thinker ESP32-CAM | `esp32cam_tvamb` | Camera on the board; LEDs on GPIO 13; needs a solid 5 V supply |

You also need an **OV2640 camera module**, an addressable **LED strip** (WS2812B or similar), a **5 V power supply**
sized for the strip, and a **3.3 V → 5 V level shifter** for the LED data line.

<details>
<summary><b>ESP32-S3 wiring</b></summary>

| Signal | GPIO |
|---|---|
| Camera D0–D7 | 11, 9, 8, 10, 12, 18, 17, 16 |
| VSYNC, HREF, PCLK | 6, 7, 13 |
| XCLK, SDA, SCL | 15, 4, 5 |
| PWDN, RESET | tie PWDN to GND, RESET to 3.3 V |
| LED data | 14, through the level shifter |

Full wiring, power and the pins to avoid for every board: [docs/wiring.md](docs/wiring.md).
</details>

## Getting started

**1. Get this repository and WLED** (PowerShell):

```powershell
git clone https://github.com/EyadEco/WLED-tv-ambient-lights-mod.git
cd WLED-tv-ambient-lights-mod
git clone https://github.com/wled/WLED.git WLED
cd WLED
git checkout 7f83621
git apply ..\docs\wled-no-dev-banner.patch
copy ..\platformio_override.ini.example platformio_override.ini
```

WLED commit `7f83621` is the version this project was built against. The patch only removes the "development build"
banner from WLED's web pages and is optional.

**2. Build and flash.** Install PlatformIO as described in [docs/build-and-flash.md](docs/build-and-flash.md), then,
from the `WLED` folder (replace `COM8` with your board's port; `pio device list` shows them):

```powershell
..\.venv\Scripts\pio.exe run -e esp32s3_n16r8_tvamb -t upload --upload-port COM8
```

**3. Set it up in WLED.**
1. Connect to WLED's Wi-Fi hotspot and enter your home network, as for any WLED device.
2. In **Settings → LED Preferences**, set the LED type, count and data pin (GPIO 14 on the ESP32-S3). On the S3, keep the default RMT driver: the parallel LED driver would reset the camera.
3. In **Settings → Usermods → TVAmbilight**, tick `enabled` and enter how many LEDs run along each edge of the TV.
4. Open `http://<wled-ip>/ambilight` and drag the four corners onto the TV picture. Click **Save corners**.
5. Choose the **TV Ambilight** effect in the app or web UI.

## Using it

| Control | What it does |
|---|---|
| **Smoothing** (speed) | Fade time, from instant to 3 seconds |
| **Saturation** (intensity) | 128 = as filmed, lower is paler, higher is more vivid |
| **Gain** (custom 1) | Brightens the picture colours; 128 = unchanged |
| **Min brightness** (custom 2) | Keeps dark scenes from switching the LEDs off |
| **Fallback** colour | Shown while there is no camera picture |

To switch the TV light on and off from a preset, button, schedule or Home Assistant, send this to `/json/state`:

```json
{"TVAmbilight": {"on": true}}
```

Use `false` to return to the previous effect, or `"t"` to toggle. Every setting is explained in the
[usermod readme](usermods/tv_ambilight/readme.md).

## Repository layout

```
usermods/tv_ambilight/   the usermod: camera task, effect, settings, calibration page
  core/                  image processing in plain C++ (unit-tested)
test/host/               PC unit tests: run_tests.ps1
docs/                    wiring, build and flash, testing, troubleshooting, performance, design notes
platformio_override.ini.example   build environments, copied into WLED/
```

## Documentation

| Guide | |
|---|---|
| [Wiring](docs/wiring.md) | Pins, power and level shifting for each board |
| [Build and flash](docs/build-and-flash.md) | Installing PlatformIO, building, flashing over USB or Wi-Fi |
| [Troubleshooting](docs/troubleshooting.md) | What the Info page messages mean and how to fix them |
| [Testing](docs/testing.md) | Unit tests, build results, the hardware checklist |
| [Performance](docs/performance.md) | Memory use per board and what to measure |
| [Architecture](docs/01-phase1-architecture-analysis.md) | How WLED and the camera driver fit together, and why it is built this way |
| `docs/project-overview.html`, `docs/building-a-new-mode.html` | Illustrated explainers; download and open in a browser |

## Development

Run the image-processing unit tests on Windows (needs `g++`, for example from MSYS2):

```powershell
.\test\host\run_tests.ps1
```

Always build from **PowerShell**: the ESP32 build tools refuse to run from Git Bash.

## Credits

Built on [WLED](https://github.com/wled/WLED) (EUPL-1.2), Espressif's
[esp32-camera](https://github.com/espressif/esp32-camera) driver and the
[esp_jpeg](https://components.espressif.com/components/espressif/esp_jpeg) decoder.
Written with AI assistance (Claude Code); every change was built and checked as described in [docs/testing.md](docs/testing.md).
