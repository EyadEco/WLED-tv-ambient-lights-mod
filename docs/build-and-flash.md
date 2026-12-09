# Build and flash

## One-time setup (Windows)

Run these in **PowerShell** (not Git Bash — the Tasmota platform's `idf_tools.py` refuses MSYS shells and the compiler is then missing).

```powershell
cd "D:\projects\Adressable leds\tv ambient light"
python -m venv .venv
.\.venv\Scripts\python -m pip install -r WLED\requirements.txt
cd WLED
npm ci
npm run build
Copy-Item ..\platformio_override.ini.example platformio_override.ini
```

`platformio_override.ini` is git-ignored by WLED; it adds these environments:

| Env | Purpose |
|---|---|
| **`esp32s3_n16r8_tvamb`** | **main target**: ESP32-S3-DevKitC-1 N16R8 + TV Ambilight usermod (extends WLED's `esp32s3dev_16MB_opi`) |
| `esp32dev_tvamb` | classic ESP32 (DevKit V1) + usermod, **without audioreactive** (I2S0 conflict) |
| `esp32dev_tvamb_debug` | classic ESP32 with `-D WLED_DEBUG` (serial diagnostics, larger, slower) |
| `esp32cam_tvamb` | AI-Thinker ESP32-CAM: board `esp32cam` (PSRAM, flash DIO 40 MHz), camera pins preset, LED default GPIO 13, default button disabled |

The first build downloads the platform and toolchain (~1 GB) and takes 10+ minutes.

## Build

```powershell
cd "D:\projects\Adressable leds\tv ambient light\WLED"
..\.venv\Scripts\pio.exe run -e esp32s3_n16r8_tvamb
```

Output: `WLED\.pio\build\esp32s3_n16r8_tvamb\firmware.bin` (use `-e esp32dev_tvamb` for the DevKit V1).

### Local WLED UI patch: dev-build banner removed

WLED's `main` branch shows a striped "DEVELOPMENT BUILD — WORK IN PROGRESS" bar on every web page. This
checkout removes it with a cosmetic edit to four WLED web UI files (the only change to WLED itself):
`wled00/data/index.htm` and `welcome.htm` (banner line deleted), `index.css` (`--dbh: 0px`) and
`common.js` (banner script returns early). The firmware build regenerates the UI headers automatically.

The diff is saved in [wled-no-dev-banner.patch](wled-no-dev-banner.patch). After updating WLED
(`git pull`), re-apply it from the `WLED` folder:

```powershell
git apply ..\docs\wled-no-dev-banner.patch
```

If it no longer applies, upstream changed those lines: redo the four edits by hand. To bring the banner
back, run `git checkout -- wled00/data` in the `WLED` folder.

## Flash over USB

```powershell
..\.venv\Scripts\pio.exe run -e esp32s3_n16r8_tvamb -t upload
..\.venv\Scripts\pio.exe device monitor -b 115200
```

The DevKitC-1 has two USB-C ports and either can flash. This env sets `ARDUINO_USB_CDC_ON_BOOT=1`, so the serial log appears on the
port labelled **USB** (native), not on **UART**. If the upload does not start: hold BOOT, tap RST, release BOOT.

## Flash over the air

An existing WLED install can be updated from *Settings → Security & Updates → Manual OTA update* with `firmware.bin`.
The usermod stops the camera while an OTA update runs.

## After flashing

1. Connect to the `WLED-AP` access point (password `wled1234`) and set up Wi-Fi as usual.
2. *Settings → LED Preferences*: LED type, count, **GPIO 14** on the S3 — GPIO 16 is a camera pin there (see `docs/wiring.md`). Keep the default RMT driver.
3. *Settings → Usermods → TVAmbilight*: check pins, tick **enabled**, save.
4. *Info* page: the "TV Ambilight" rows show camera state, FPS, decode time, frame counters, zone colours and heap.
5. Open `http://<wled-ip>/ambilight`, drag the corners onto the TV picture and save.
6. Configure the LED layout (*Settings → Usermods → TVAmbilight → leds*), then select the **TV Ambilight** effect.

## Host unit tests

```powershell
& "D:\projects\Adressable leds\tv ambient light\test\host\run_tests.ps1"
```

Requires any `g++` on `PATH` (MinGW-w64 on Windows).

## Flashing an AI-Thinker ESP32-CAM

The board has no USB port.

- **With an ESP32-CAM-MB adapter:** plug the board onto the adapter, connect USB, find the COM port with
  `pio device list`, then:

  ```powershell
  ..\.venv\Scripts\pio.exe run -e esp32cam_tvamb -t upload --upload-port COM8
  ```

  If it does not connect, hold the adapter's IO0 button while pressing the board's RST button.
- **With a 3.3 V USB-serial adapter:** TX→U0R, RX→U0T, GND→GND, 5 V→5V. Connect IO0 to GND, press RST, flash,
  then remove the IO0–GND link and press RST again.

After flashing: in *Settings → LED Preferences* check that the LED output is on GPIO 13 (or 14) and that no button
uses GPIO 0.
