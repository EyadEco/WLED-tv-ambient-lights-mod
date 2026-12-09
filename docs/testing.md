# Testing

Legend: **automated** = runs on a PC, **hardware** = needs the ESP32 + camera (+ LEDs). Nothing in the hardware list has been executed yet.

## Automated (host) — `test/host/test_core.cpp`

Run: `test/host/run_tests.ps1` (g++ `-std=c++17 -Wall -Wextra -Werror`).

| Area | What is checked |
|---|---|
| Zone grid | 4×4 identity layout, equal pixel counts per zone, invalid configs rejected (0 / >64 zones, degenerate quad), inset screen marks outside pixels, homography maps all four corners exactly for a trapezoid, mirror X/Y, rotation 90°/180° |
| Averager | solid image, per-zone averages, outside pixels ignored, empty zone → black, dark-pixel skipping keeps zone colour with black bars but leaves genuinely dark scenes dark |
| Colour | default params are identity, saturation 0 → luma grey, saturation boost, per-channel calibration gain, brightness gain with clipping, max/min brightness keep hue, gamma LUT, black-frame detection |
| Smoothing | spec formula `alpha*new + (1-alpha)*old`, time-constant alpha is frame-rate independent, fixed-point state converges exactly (no stall at 1 LSB), reset jumps to target |
| Colour (live) | slider overrides do not rebuild the gamma LUT; min brightness limited to max; gamma change rebuilds the LUT |
| End-to-end | synthetic keystoned screen with four coloured quadrants on a dark background → each zone gets exactly its quadrant colour |
| LED mapper | clockwise walk from top-left (edge order and positions), counter-clockwise walk, other start corners, offset = rotated walk, per-edge reverse, unequal edges and a missing bottom edge, blend weights sum to 256, corner LEDs hit the corner zones, top-edge LEDs only use the top zone row, monotonic small-step transitions along an edge, invalid layouts/grids rejected |

Last result (2026-12-08): 24 tests, 2043 checks, 0 failed. Mutation check: removing the counter-clockwise direction flip in `led_mapper.cpp` makes 5 checks fail.

## Calibration page (browser, against a mock server)

The page's JavaScript passes `node --check`. It was loaded in a browser from a local Node mock of the five endpoints
(fake status JSON, a generated 160×120 image of a tilted screen with four coloured quadrants):

- page renders with WLED's `style.css`; status line, zone swatches and diagnostics show the mock values; no console errors;
- dragging the four handles onto the tilted screen: the projected grid's centre lines fall on the colour boundaries;
- the 1 s status refresh does not overwrite corners being edited;
- **Save corners** posted `tl-x=189&tl-y=164&tr-x=825&tr-y=196&br-x=877&br-y=835&bl-x=141&bl-y=794`
  (expected from the test image: 188/150, 825/200, 875/833, 138/792) and showed "Corners saved.";
- found and fixed: corner labels were clipped at the image edge.

Not covered by the mock: the real firmware handlers, PIN/local-network checks, JPEG snapshots from the camera.

## Firmware build

`pio run -e esp32s3_n16r8_tvamb` (main target) and `pio run -e esp32dev_tvamb` must succeed after every change (see `build-and-flash.md`).

Results 2026-12-08 (WLED main `7f83621`, Arduino 3.3.8 / IDF 5.5.4). Static RAM = `.data` + `.bss` at link time; runtime heap use comes on top.

| Env | Result | Static RAM | Flash (app partition) | Notes |
|---|---|---|---|---|
| `esp32dev` (stock WLED, with audioreactive) | success | 85,848 B (26.2 %) | 1,331,135 B of 1,572,864 (84.6 %) | baseline |
| `esp32dev_tvamb` (Phase 3) | success | 94,880 B (29.0 %) | 1,343,947 B of 1,572,864 (85.4 %) | no warnings from usermod files; WLED link check: `tv_ambilight` found in binary |
| `esp32s3_n16r8_tvamb` (Phase 3) | success | 58,180 B (17.8 %) | 1,286,383 B of 3,145,728 (40.9 %) | same |
| `esp32s3_n16r8_tvamb` (Phase 4, main target) | success | 58,628 B (17.9 %) | 1,291,283 B of 3,145,728 (41.0 %) | effect + LED mapper; no usermod warnings |
| `esp32dev_tvamb` (Phase 4) | success | 95,328 B (29.1 %) | 1,348,991 B of 1,572,864 (85.8 %) | same |
| `esp32s3_n16r8_tvamb` (Phase 5, main target) | success | 58,628 B (17.9 %) | 1,292,871 B of 3,145,728 (41.1 %) | camera follows effect, TV-mode JSON switch |
| `esp32dev_tvamb` (Phase 5) | success | 95,336 B (29.1 %) | 1,350,679 B of 1,572,864 (85.9 %) | same |
| `esp32s3_n16r8_tvamb` (Phase 6, main target) | success | 58,660 B (17.9 %) | 1,303,755 B of 3,145,728 (41.4 %) | calibration page + endpoints |
| `esp32dev_tvamb` (Phase 6) | success | 95,360 B (29.1 %) | 1,361,227 B of 1,572,864 (86.5 %) | same (before the label-position fix) |
| `esp32s3_n16r8_tvamb` (Phase 7, main target) | success | 58,676 B (17.9 %) | 1,305,039 B of 3,145,728 (41.5 %) | review fixes + diagnostics |
| `esp32dev_tvamb` (Phase 7) | success | 95,376 B (29.1 %) | 1,362,647 B of 1,572,864 (86.6 %) | same |
| `esp32cam_tvamb` (AI-Thinker ESP32-CAM) | success | 62,656 B (19.1 %) | 1,369,655 B of 1,572,864 (87.1 %) | flags verified in compile commands: `TVAMB_BOARD_AITHINKER`, `DATA_PINS=13`, `BTNPIN=-1`, `BOARD_HAS_PSRAM`, PSRAM cache fix; S3 build unchanged |

The +9.5 KB static RAM on classic ESP32 versus the baseline is explained in `performance.md` (mostly register tables of unused camera sensors in the precompiled driver).

## Code review (Phase 7)

Read-through of all usermod files. Fixed:

| # | Finding | Fix |
|---|---|---|
| R1 | A camera that stops delivering frames (loose wire, hung sensor) kept failing one 4 s driver timeout at a time, forever | task stops after 5 consecutive failed frames with `ESP_ERR_TIMEOUT`; the supervisor restarts it after the 30 s backoff |
| R2 | Zones were cleared on stop with a 5 ms lock; on timeout the effect kept showing stale colours | 50 ms bounded wait |
| R3 | `/ambilight-frame.jpg` (a camera picture of the room) was readable by anyone who can reach WLED and kept the camera on | same rules as settings: local network + settings PIN; page explains a refusal |
| R4 | "could not start camera task" was sticky until a settings change | retried after the 30 s backoff |
| R5 | A failed LED-map allocation was never retried | retried by the supervisor |
| R6 | Camera errors were shown as hex only | Info adds a short reason and the retry hint |

Added diagnostics for hardware benchmarking: capture→zones latency (driver frame timestamp), camera task stack high-water mark, effect render time.

## Hardware tests (to do)

| # | Test | Pass criterion | Record |
|---|---|---|---|
| H1 | Boot with usermod disabled | WLED behaves as stock; no TV Ambilight pins in *Settings → Pin info* | |
| H2 | Enable camera | Info: state `running`, sensor detected, frames counting, 0 decode errors over 5 min | heap/DMA before & after |
| H3 | Frame timing | Info: FPS ≈ target (5), capture/decode ms | decode ms avg/max |
| H4 | Colour sanity | Full-screen red/green/blue/white test images on the TV → zone colours dominated by the right channel (checks R,G,B byte order) | zone hex values |
| H5 | Geometry | Show a 4-quadrant test image; set corners; each zone shows its quadrant colour | corner values |
| H6 | Start/stop | Toggle *enabled* 50× | no crash, free heap returns to the same level, largest DMA block ≥ 32 KB each time |
| H7 | OTA | OTA update while camera runs | update succeeds, camera restarts after reboot |
| H8 | Wi-Fi loss | Switch off the AP for 2 min | camera keeps running, WLED reconnects |
| H9 | WLED features | Effects, presets, playlists, segments, official mobile app while camera runs | unchanged behaviour, no LED flicker |
| H10 | Soak | 24 h with camera running | no reboot (check uptime), min free heap stable |
| H11 | Pin conflict | Configure LED output on a camera GPIO | WLED refuses / usermod reports "camera pin already in use" |
| H12 | Edge order: effect "TV Ambilight", test image with a distinct colour on each screen edge | each physical edge shows its own colour (adjust start corner / direction / offset / reverse until it does) | layout settings used |
| H13 | Smoothness: slow colour sweep across the screen | no visible steps between neighbouring LEDs; Smoothing slider changes the fade time | |
| H14 | App / presets: select the effect in the official app, save a preset, use it in a playlist with other effects | sliders labelled Smoothing/Saturation/Gain/Min brightness; preset and playlist switch cleanly | |
| H15 | Calibration page: open `/ambilight`, drag corners, save, reboot | picture shown, saved corners survive reboot, zones match screen areas; with a settings PIN set, save is refused until unlocked | |
| H16 | Settings persistence: change every usermod setting group, reboot | all values restored; invalid values (bad pins, > 2048 LEDs, degenerate corners) are rejected or clamped with an Info message | |

## WLED compatibility checklist (Phase 5)

"Code" = established by reading WLED and usermod source; "HW" = must be confirmed on the device. Nothing below has been confirmed on hardware yet.

| Feature | How the usermod interacts | Evidence | HW result |
|---|---|---|---|
| WLED core files | none modified; usermod pulled in via git-ignored `platformio_override.ini` | `git status` in `WLED/` is clean | — |
| Official mobile app | effect appears in the effect list with labelled sliders (from the effect metadata string); app is unchanged | code: `strip.addEffect`, metadata `_data_FX_MODE_TV_AMBILIGHT` | |
| Web UI | same effect list; usermod settings page and Info rows are standard usermod hooks | code | |
| JSON API | all existing endpoints untouched; adds `"TVAmbilight":{"on":…,"fx":…}` to `/json/state` and rows under `/json/info` → `u` | code: `addToJsonState`, `readFromJsonState`, `addToJsonInfo` | |
| Other effects | unaffected; camera stops `idle-timeout` s after no visible segment uses the effect | code: `effectInUse()` in `supervise()` | |
| Presets / playlists | effect stored like any effect (`fx` = numeric ID). ID-independent alternative: an API-command preset `{"TVAmbilight":{"on":true}}` | code | |
| Segments | effect renders per segment; each segment has its own smoothing state and sliders; segment reverse/mirror/grouping apply as for any effect | code: state in `SEGENV.data` | |
| Brightness / power | WLED master brightness and on/off apply after the effect; with brightness 0 or the segment off the camera is not needed | code: `bri`, `seg.on` checks | |
| Transitions | standard WLED transitions between effects | code (no override) | |
| Realtime (E1.31/DDP/UDP/Hyperion) | while realtime owns the LEDs (no override) the effect is not rendered and the camera is released after the idle timeout | code: `realtimeMode`, `realtimeOverride` | |
| OTA | camera stopped during OTA | code: `onUpdateBegin` | |
| Wi-Fi loss | camera task independent of networking | code | |
| Pins | camera GPIOs claimed in PinManager; LED/button settings cannot reuse them | code | |
| LEDC (PWM LEDs) | XCLK reserves two LEDC indices (S3: 6, 7; classic: 14, 15) | code | |
| S3 parallel LED driver | **not compatible while the camera runs** (resets LCD_CAM); keep LEDs on RMT (≤ 4 outputs) | code: `WLEDpixelBus_I2S.cpp:82-83` | |
| audioreactive | S3: no peripheral conflict (untested); classic ESP32: refused (I2S0) | code | |
