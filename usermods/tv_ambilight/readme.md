# TV Ambilight (camera) usermod

Camera-based ambilight for WLED on a single ESP32: an OV2640 watches the TV, the usermod averages the picture into
screen zones, and the "TV Ambilight" effect maps the zones onto the LED strip behind the TV.

**Status: Phase 7 (software part) — all features implemented, reviewed, with diagnostics for hardware benchmarking. Builds for `esp32s3_n16r8_tvamb` (main), `esp32dev_tvamb` and `esp32cam_tvamb`; not tested on hardware.**

- Main target: ESP32-S3-DevKitC-1 N16R8. Also: classic ESP32 DevKit V1 (OV2640 breakout) and AI-Thinker ESP32-CAM (`esp32cam_tvamb`, camera on board). Per-board default pins.
- Classic ESP32: not compatible with `audioreactive` (both need I2S0). ESP32-S3: keep LEDs on RMT (WLED's parallel LED driver resets the shared LCD_CAM peripheral).
- Classic ESP32 needs ~50–55 KB of RAM while the camera runs, including one contiguous 32 KB DMA block; the S3 keeps frame buffers in PSRAM.

## Files

| File | Role |
|---|---|
| `tv_ambilight.cpp` | Usermod: settings, pin/LEDC reservation, camera supervision, Info page, "TV Ambilight" effect |
| `ambilight_engine.*` | FreeRTOS camera task on core 0: capture → JPEG decode at 1/4 scale → zone averages |
| `camera_manager.*` | esp32-camera wrapper (init/deinit, frame grab/release, sensor settings) |
| `calibration_page.h` | HTML/JS of the calibration page (`/ambilight`) |
| `core/` | Pure C++ (host-tested): zone grid with keystone correction, averager, colour processing, smoothing, LED mapper |

## Settings (*Settings → Usermods → TVAmbilight*)

| Key | Meaning |
|---|---|
| `enabled` | master switch; the camera then starts automatically while a visible segment uses the effect |
| `idle-timeout` | seconds the camera keeps running after the effect was last in use (0–600, default 10; avoids restarts when presets/playlists switch) |
| `always-on` | run the camera even without the effect (for calibration from the Info page) |
| `fps` | target frames per second (1–15, default 5) |
| `decode-scale` | JPEG decode downscale: 1/4 (40×30 at QQVGA) default |
| `camera:*-pin` | camera GPIOs (defaults in `docs/wiring.md`) |
| `camera:xclk-mhz`, `fb-count`, `jpeg-quality` | camera clock, frame buffers (2 = lower latency), JPEG quality |
| `grid:cols`, `rows` | zone layout (default 4×4, max 64 zones) |
| `grid:tl-x … bl-y` | screen corners in the camera image, 1/1000 units; perspective is corrected |
| `grid:rotation`, `mirror-x`, `mirror-y` | screen orientation in the image |
| `grid:dark-threshold` | ignore dark pixels (black bars) in zones that also contain brighter content |
| `leds:top/right/bottom/left` | LEDs per edge, viewed from the front (0 = no LEDs on that edge) |
| `leds:start-corner`, `clockwise`, `offset` | where the strip starts, which way it runs, and how many LEDs past the corner LED 0 sits |
| `leds:reverse-*` | flip the LED order of one edge |
| `color:gain-r/g/b` | calibration in % (100 = unchanged) |
| `color:gamma`, `max-brightness`, `black-threshold` | ×10 gamma (10 = off), brightness ceiling, mean luma treated as a black screen |
| `sensor:*` | OV2640 mirror/flip, exposure, gain, white balance, brightness/contrast/saturation |

## Using the effect

Select **TV Ambilight** like any other effect (web UI or the official app). It can be saved in presets and playlists and
used per segment; WLED's brightness, transitions and segment options apply as usual.

| Effect control | Meaning |
|---|---|
| Smoothing (speed) | fade time constant, 0 = none … 255 = 3 s |
| Saturation (intensity) | 128 = unchanged, 0 = grey, 255 ≈ ×2 |
| Gain (custom 1) | 128 = unchanged, 255 ≈ ×2 (on top of WLED brightness) |
| Min brightness (custom 2) | LEDs never go darker than this (also used for black screens) |
| Colour 1 ("Fallback") | shown while the camera delivers no picture (disabled, starting, error) |

The segment's LEDs are matched to the `leds` layout. If the segment length differs from the layout total, the layout
is stretched over the segment.

The effect ID is assigned at boot (first free slot). It stays the same for a given firmware build, but presets that
use it may point to a different effect if the set of compiled usermods changes.

See `docs/` in the project root for wiring, build, testing and the architecture analysis.

## Camera lifecycle

The camera runs only when all of these hold: `enabled`, a visible segment (on, brightness > 0, not overridden by realtime
data) uses the effect — or `always-on` is set — and no OTA update is running. It stops `idle-timeout` seconds after the
effect was last in use and releases its RAM, pins stay reserved. While it starts (about a second) the effect shows the
fallback colour.

## TV mode switch (JSON API)

| Request (`POST /json/state`) | Result |
|---|---|
| `{"TVAmbilight":{"on":true}}` | main segment switches to the TV Ambilight effect; its previous effect is remembered |
| `{"TVAmbilight":{"on":false}}` | main segment returns to the remembered effect (Solid after a reboot) |
| `{"TVAmbilight":{"on":"t"}}` | toggle |

`GET /json/state` reports `"TVAmbilight":{"on":<main segment runs the effect>,"fx":<effect ID>}`. The Info page has a
toggle button for the same switch. Saved as an *API command* preset, `{"TVAmbilight":{"on":true}}` keeps working even if
the effect's numeric ID changes in a future build; presets can be triggered from the official app, buttons, IR or Home Assistant.

## Calibration page (`http://<wled-ip>/ambilight`)

Linked from the Info page ("Ambilight calibration") and from the usermod settings.

- Shows the camera picture (refreshed every second) with the zone grid projected onto it.
- Drag the four handles onto the corners of the TV picture, then **Save corners** (stored in `cfg.json` like any setting).
- **Full image** resets the corners; **Restart camera** re-initialises the camera.
- Zone colours, FPS, decode time, LEDs mapped, free heap / minimum free heap and free PSRAM are shown live.
- While the page is open the camera keeps running (15 s after the last poll), even if the effect is not selected.

| Endpoint | Method | Notes |
|---|---|---|
| `/ambilight` | GET | page |
| `/ambilight-status` | GET | JSON status (state, fps, decode ms, image size, grid, corners, zone colours, heap) |
| `/ambilight-frame.jpg` | GET | latest camera JPEG; 503 until the first snapshot exists |
| `/ambilight-corners` | POST | form fields `tl-x … bl-y` (1/1000 of the image, −500…1500); rejected if the quad is degenerate |
| `/ambilight-restart` | POST | restart the camera |

POST endpoints follow WLED's settings rules: local network only (same ranges as WLED's settings handler) and the
settings PIN if one is set. The camera snapshot is copied only while the page requests it and freed 10 s later.

## Diagnostics (Info page)

State and fault reason, LEDs in layout vs strip length, heap (free, minimum, PSRAM), FPS, capture/decode time,
capture→zones latency, effect render time, camera task stack headroom, frame/error counters, image size, zone colours,
largest DMA block. See `docs/performance.md` for what to record and `docs/troubleshooting.md` for what the messages mean.
