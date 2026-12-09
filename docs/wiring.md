# Wiring — OV2640 breakout + addressable LED strip

**Main target: ESP32-S3-DevKitC-1 N16R8** (16 MB flash, 8 MB octal PSRAM), build env `esp32s3_n16r8_tvamb`.
Secondary target: ESP32 DevKit V1 (WROOM-32, no PSRAM), build env `esp32dev_tvamb` — see the appendix.

Status: **candidate pin maps, derived from driver constraints, Espressif reference boards and WLED's pin rules. Not yet validated on hardware.**
They are the usermod's per-chip default pins (`usermods/tv_ambilight/tv_ambilight.cpp`, `_defaultPins`). All pins can be changed in
*Settings → Usermods → TVAmbilight → camera*.

## Before wiring

1. Use GPIO numbers from your board's silkscreen, not header positions.
2. Check your OV2640 breakout:
   - It must have **on-board regulators** (the sensor needs 2.8 V and 1.2 V) and accept 3.3 V on its VCC pin. A bare 24-pin FPC sensor cannot be wired directly.
   - Note its pin labels. Breakouts usually label data pins **D2–D9** (sensor bits Y2–Y9). The driver calls these D0–D7: **driver D0 = module D2 … driver D7 = module D9**.
   - SIOD/SIOC (SDA/SCL) need pull-ups (most breakouts have them; otherwise 4.7 kΩ to 3.3 V).
3. **Change WLED's LED output pin to GPIO 14 first** (*Settings → LED Preferences*). WLED's default LED pin is 16, which is camera D7 below.
   If you enable the usermod first, the Info page reports "camera pin already in use, GPIO 16".

## Camera → ESP32-S3

Same map as Espressif's ESP32-S3-EYE board.

| OV2640 breakout pin | Driver name | ESP32-S3 GPIO | Notes |
|---|---|---|---|
| D9 (Y9) | D7 | 16 | |
| D8 (Y8) | D6 | 17 | |
| D7 (Y7) | D5 | 18 | |
| D6 (Y6) | D4 | 12 | |
| D5 (Y5) | D3 | 10 | |
| D4 (Y4) | D2 | 8 | |
| D3 (Y3) | D1 | 9 | |
| D2 (Y2) | D0 | 11 | |
| VSYNC | VSYNC | 6 | |
| HREF / HS | HREF | 7 | |
| PCLK | PCLK | 13 | |
| XCLK / MCLK | XCLK | 15 | 20 MHz default; set 10 MHz if wires are long |
| SIOD / SDA | SDA | 4 | SCCB on I2C port 1 |
| SIOC / SCL | SCL | 5 | |
| PWDN | PWDN | — | tie to GND (`pwdn-pin = -1`) |
| RESET | RESET | — | module pull-up or tie to 3.3 V (`reset-pin = -1`) |
| 3V3 | — | 3V3 | |
| GND | — | GND | |

## LED strip

| Strip | Connect to | Notes |
|---|---|---|
| DIN | GPIO **14** (or 21) via level shifter + ~330 Ω series resistor | set in *Settings → LED Preferences* |
| +5 V (WS2812B/SK6812) or +12 V (WS2815) | **separate power supply** | never from the ESP32 3V3 pin; size PSU for the strip; inject power at both ends of long runs |
| GND | PSU GND **and** ESP32 GND | common ground is mandatory |
| WS2815 BIN | GND at the first LED, or as the strip vendor specifies | backup data line |

Level shifter: 74AHCT125 or 74HCT245 powered from 5 V. A 1000 µF capacitor across the strip power input and a fuse on the LED supply are recommended.

## Pins to keep free (S3 N16R8)

| GPIO | Reason |
|---|---|
| 19, 20 | USB (native USB port, flashing/serial over USB-CDC) |
| 26–32 | SPI flash |
| 33–37 | octal PSRAM (N16R8) |
| 43, 44 | UART0 (USB-UART port) |
| 0, 3, 45, 46 | strapping |
| 48 or 38 | on-board RGB LED (GPIO48 on DevKitC-1 v1.0, GPIO38 on v1.1) |

Spare after this map: 1, 2, 21, 39, 40, 41, 42, 47 (14 is used for LEDs).

## S3-specific constraints (handled or documented)

- The camera uses the **LCD_CAM** peripheral, so the audioreactive usermod is not a hardware conflict on the S3.
- **Keep LED outputs on RMT.** WLED's S3 "parallel" LED driver uses the LCD half of the same LCD_CAM block and resets the whole
  peripheral when it initialises (`wled00/src/WLEDpixelBus/WLEDpixelBus_I2S.cpp:82-83`). WLED assigns RMT first and the S3 has
  4 RMT channels, so up to 4 digital strips are fine; more would fall through to the parallel driver.
- XCLK uses LEDC low-speed channel 7 / timer 3; the usermod reserves WLED LEDC indices 6 and 7, so analog (PWM) LED outputs can use at most 6 channels.
- Camera frame buffers are placed in PSRAM (`fb-count` default 2 for lowest latency).
- All camera pins are claimed in WLED's `PinManager`; WLED refuses to assign them to LEDs/buttons and the settings page shows them as used.

## Signal integrity

The camera bus is a parallel bus clocked at 10–20 MHz. Keep jumper wires short (< 10 cm), use a solid common ground, avoid breadboards for
permanent installs. If the Info page shows many decode or grab errors, lower `xclk-mhz` to 10.

---

# Appendix: ESP32 DevKit V1 (secondary target)

Default pins when built with `esp32dev_tvamb`. Here the LED output can stay on WLED's default GPIO 16.

| OV2640 breakout pin | Driver name | ESP32 GPIO | Notes |
|---|---|---|---|
| D9 (Y9) | D7 | 35 | input-only pin |
| D8 (Y8) | D6 | 34 | input-only pin |
| D7 (Y7) | D5 | 39 (VN) | input-only pin |
| D6 (Y6) | D4 | 36 (VP) | input-only pin |
| D5 (Y5) | D3 | 21 | |
| D4 (Y4) | D2 | 19 | |
| D3 (Y3) | D1 | 18 | |
| D2 (Y2) | D0 | 4 | |
| VSYNC | VSYNC | 25 | |
| HREF / HS | HREF | 23 | |
| PCLK | PCLK | 22 | |
| XCLK / MCLK | XCLK | 32 | |
| SIOD / SDA | SDA | 26 | |
| SIOC / SCL | SCL | 27 | |
| PWDN | PWDN | 33 | or tie to GND and set `pwdn-pin = -1` |
| RESET | RESET | — | module pull-up (`reset-pin = -1`) |
| LED DIN | — | 16 | via level shifter |

Keep free: 0 (boot/button), 1/3 (USB serial), 2/5/15 (strapping, usable with care), 6–11 (flash), 12 (strapping: high at boot selects 1.8 V flash). Spare: 13, 14, 17.

Classic-ESP32 constraints: camera and the **audioreactive** usermod both need I2S0 (the build env leaves audioreactive out, and the usermod
refuses to start if it is present); the camera needs a contiguous 32 KB DMA block (~50–55 KB RAM in total); XCLK reserves WLED LEDC indices 14 and 15.

---

# Appendix: AI-Thinker ESP32-CAM (build env `esp32cam_tvamb`)

The camera is already on the board, so no camera wiring. Pins are fixed by the board (from esp32-camera's
`examples/camera_example/main/camera_pinout.h`, `BOARD_ESP32CAM_AITHINKER`) and are the usermod's defaults in this build.
Status: **builds; not tested on an ESP32-CAM.**

| Signal | GPIO |
|---|---|
| D0–D7 | 5, 18, 19, 21, 36, 39, 34, 35 |
| VSYNC, HREF, PCLK | 25, 23, 22 |
| XCLK, SDA, SCL | 0, 26, 27 |
| PWDN, RESET | 32, none |

**LED data: GPIO 13** (default in this build) or 14 — both are SD-card pins, so leave the SD slot empty.
Do not use GPIO 4 (bright flash LED), 12 (boot strapping), 16 (PSRAM), 1/3 (serial), 2/15 (strapping).

What the build changes for you:
- WLED's default LED pin becomes 13 (WLED's PSRAM default is 25, which is camera VSYNC here).
- WLED's default button is disabled (it would be GPIO 0, which is the camera clock here). On a board that already
  ran WLED with saved settings, set *Settings → LED Preferences → Button 0* to −1 yourself, otherwise the Info page
  reports "camera pin already in use, GPIO 0".

Hardware notes:
- Power the board from a solid 5 V supply (≥ 1 A) on the 5V pin; the on-board 3.3 V regulator is weak and Wi-Fi plus
  camera can cause brownout resets on a poor supply. Do not power the LED strip from the board.
- No USB on the board: use an ESP32-CAM-MB adapter, or a 3.3 V USB-serial adapter (TX→U0R, RX→U0T, GND) with IO0
  connected to GND while flashing.
- The whole board must face the TV, so the LED data wire runs from the board to the strip: use a level shifter and
  keep that run as short as practical.
- Classic-ESP32 rules apply: no audioreactive (I2S0), the camera needs a contiguous 32 KB DMA block, XCLK reserves
  WLED LEDC indices 14 and 15.
