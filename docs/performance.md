# Performance and memory

**Only build-time numbers below are measured. Everything at runtime is still to be measured on hardware**; until then the
estimates from `01-phase1-architecture-analysis.md` §3 apply and are marked as estimates.

## Measured at build time (2026-12-08, final Phase 7 code)

| Env | Static RAM (`.data`+`.bss`) | Flash (app partition) |
|---|---|---|
| `esp32dev` stock WLED (with audioreactive) | 85,848 B | 1,331,135 B of 1,572,864 (84.6 %) |
| `esp32dev_tvamb` | 95,376 B | 1,362,647 B of 1,572,864 (86.6 %) |
| `esp32s3_n16r8_tvamb` (main) | 58,676 B | 1,305,039 B of 3,145,728 (41.5 %) |

### Where the +9.5 KB static RAM on classic ESP32 comes from

Diff of the two link maps (`WLED/build_output/map/esp32dev.map` vs `esp32dev_tvamb.map`), internal RAM sections only:

| | Baseline | TV Ambilight | Difference |
|---|---|---|---|
| `.dram0.data` | 21,378 B | 28,173 B | +6,795 B |
| `.dram0.bss` | 64,171 B | 66,873 B | +2,702 B |

| Contributor | Bytes |
|---|---|
| `libespressif__esp32-camera.a` (precompiled in the framework) | **+9,074** |
| — register tables of sensors we do not use (HM1055 2,072; HM0360 ~1,860; OV3660 ~900; OV5640 ~650) | ~5,500 |
| — SCCB device table (`sccb-ng.c`, `.bss.devices`) | 2,032 |
| — OV2640 tables + driver state | ~600 |
| WLED + usermod code (LTO objects), net of removing audioreactive | ≈ +450 |

The unused sensor tables are linked because the driver's auto-detection references every sensor enabled in the framework's
`sdkconfig`. Removing them would require rebuilding the Arduino framework libraries with those sensors disabled; not worth
it for ~5.5 KB, and irrelevant on the S3.

## Runtime memory (estimates until measured)

| Item | Classic ESP32 | ESP32-S3 N16R8 |
|---|---|---|
| Camera DMA ring | 32 KB internal, contiguous | driver-managed, PSRAM-DMA capable |
| JPEG frame buffers | 1 × 3.8 KB DRAM | 2 × 3.8 KB PSRAM |
| Decoded image (1/4 scale, 40×30 RGB) + zone lookup | 3.6 KB + 1.2 KB | same (DRAM preferred) |
| JPEG decoder work buffer | 3.1 KB | 3.1 KB |
| Camera task stack (ours) / driver task stack | 6 KB / 4 KB | same |
| LED map (12 B per LED) | 0.7 KB for 60 LEDs | same |
| Effect state per segment | ~0.6 KB | same |
| Calibration snapshot (only while `/ambilight` is open) | JPEG size + 1 KB | PSRAM |
| **Total while running** | **≈ 55–60 KB** | **≈ 20 KB internal + PSRAM** |

## What to measure on hardware

The Info page and `/ambilight-status` show all of these live. Record them in the table below.

| # | Measurement | Where | How |
|---|---|---|---|
| P1 | Free heap / min free heap / largest DMA block — camera off | Info: "Ambilight heap", "Largest DMA block" | effect not selected, `/ambilight` closed, wait 30 s |
| P2 | Same — camera running | same | effect selected |
| P3 | Same after 50 start/stop cycles | same | toggle `enabled` or switch effects; min free heap must not keep falling |
| P4 | Frame rate | Info: "Ambilight FPS" | target 5; then try 10, 15 |
| P5 | Capture / decode time (avg, max) | Info: "Ambilight capture/decode" | |
| P6 | Capture → zones latency (last, max) | Info: "Ambilight latency" | measured from the driver's frame timestamp |
| P7 | Effect render time (last, max) | Info: "Ambilight latency … render" | with your real LED count |
| P8 | Camera task stack headroom | Info: "Ambilight task stack" | should stay above ~1 KB; if not, raise `TASK_STACK` |
| P9 | WLED main-loop responsiveness | WLED Info "Loops/sec" (if shown) or UI responsiveness | compare camera off/on |
| P10 | End-to-end latency (screen change → LEDs) | slow-motion phone video of a black→white switch | includes smoothing; set Smoothing 0 for this test |
| P11 | 24 h stability | Info uptime, min free heap | |

| # | Classic ESP32 | ESP32-S3 N16R8 | Notes |
|---|---|---|---|
| P1 | | | |
| P2 | | | |
| P3 | | | |
| P4 | | | |
| P5 | | | |
| P6 | | | |
| P7 | | | |
| P8 | | | |
| P9 | | | |
| P10 | | | |
| P11 | | | |

## Tuning knobs (in order of impact)

1. `fps` — camera task work scales linearly; 5 is plenty for ambience when Smoothing is on.
2. `decode-scale` — 1/8 roughly halves decode cost vs 1/4 at the price of coarser corner calibration.
3. `fb-count` = 2 — lower latency (no stale buffered frame), one more JPEG buffer.
4. `jpeg-quality` — higher number = smaller JPEG = faster decode; colour averages are insensitive to JPEG artefacts (try 20–30).
5. `xclk-mhz` — lower for signal integrity; does not change decode cost.

If the classic ESP32 cannot hold the frame rate while WLED stays responsive, the migration path is the ESP32-S3 build
(already the main target): same code, camera on LCD_CAM, buffers in PSRAM.
