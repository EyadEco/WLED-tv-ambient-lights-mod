# TV Ambilight for WLED

A camera-based TV ambient light: an OV2640 camera on an ESP32 watches the TV picture and drives an addressable
LED strip behind it. It runs as a WLED usermod with a "TV Ambilight" effect, so the WLED app, web UI, presets,
segments and JSON API all keep working.

Main board: ESP32-S3-DevKitC-1 N16R8. Also builds for a classic ESP32 DevKit V1 and the AI-Thinker ESP32-CAM.
The software compiles; it has not yet been tested on hardware.

## What is in this repository

| Path | Contents |
|---|---|
| `usermods/tv_ambilight/` | The usermod: camera task, image processing, effect, calibration page |
| `test/host/` | Unit tests for the image-processing code, run on a PC (`run_tests.ps1`) |
| `docs/` | Wiring, build and flash, testing, troubleshooting, performance, design notes, HTML explainers |
| `platformio_override.ini.example` | Build environments; copy to `WLED/platformio_override.ini` |

WLED itself is not stored here. It lives in `WLED/`, a separate clone that `.gitignore` excludes.

## Setting up WLED

```powershell
git clone https://github.com/wled/WLED.git WLED
cd WLED
git checkout 7f83621
git apply ..\docs\wled-no-dev-banner.patch
copy ..\platformio_override.ini.example platformio_override.ini
```

Commit `7f83621` (WLED `main`, 17.0.0-dev) is the version this project was built and checked against. The patch
only removes the "development build" banner from the web UI and is optional.

Then follow [docs/build-and-flash.md](docs/build-and-flash.md) to install PlatformIO, build and flash.
