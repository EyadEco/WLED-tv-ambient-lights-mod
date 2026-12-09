# Troubleshooting

Start with the WLED **Info** page: the "TV Ambilight" rows show the camera state and most problems below.
For more detail flash the `_debug` build (classic ESP32: `esp32dev_tvamb_debug`) and watch the serial log; usermod lines start with `TVAmb:`.

## Info page messages

| Message | Cause | Fix |
|---|---|---|
| `disabled` | usermod master switch off | *Settings → Usermods → TVAmbilight → enabled* |
| `standby (effect not in use)` | normal: no visible segment uses the TV Ambilight effect, the camera is off | select the effect, or open `/ambilight`, or set `always-on` |
| `camera pin already in use, GPIO n` | another WLED function (LED output, button, IR, relay, I2C/SPI) owns that GPIO | move that function or the camera pin. **S3: WLED's default LED pin 16 is camera D7 — move the LED output to GPIO 14** |
| `invalid or duplicate camera pins, GPIO n` | pin not usable for its direction on this chip (e.g. flash/PSRAM pins, input-only pin used for XCLK/SDA/SCL), or used twice | see `docs/wiring.md` |
| `LEDC channel for XCLK in use` | analog (PWM) LED outputs use all LEDC channels | use at most 6 (S3) / 14 (classic) PWM channels |
| `audioreactive usermod uses I2S0` | classic ESP32 only; both need I2S0 | build `esp32dev_tvamb` (without audioreactive) or use the S3 |
| `could not start camera task` | not enough RAM for the task stack | retried automatically after 30 s; check heap on the Info page |
| `camera error 0x20001: sensor not detected` | SCCB (I2C) to the sensor fails | check SDA/SCL wiring and pull-ups, 3.3 V supply, PWDN must be low (tie to GND or set `pwdn-pin`), RESET high |
| `camera error 0x101: not enough RAM` | classic ESP32: no contiguous 32 KB DMA block | reduce other memory users (fewer LEDs/segments, disable features), reboot; the S3 does not have this limit |
| `camera error 0x107: no frames` | 5 frames in a row failed: XCLK/PCLK/VSYNC/data wiring, loose jumper | check wiring, shorten wires, lower `xclk-mhz` to 10; the camera restarts automatically every 30 s |
| `layout invalid (0 or > 2048 LEDs)` | LED counts per edge add up to 0 or more than 2048 | fix *leds* settings |
| `Ambilight zones: invalid grid/corner settings` | corners do not form a valid quadrilateral | re-do corners on `/ambilight` |

## ESP32-CAM specific

| Symptom | Check |
|---|---|
| Reboots when the camera starts ("Brownout detector was triggered" in the serial log) | stronger 5 V supply (≥ 1 A), short thick power wires, capacitor (e.g. 470 µF) across 5V/GND near the board |
| `camera pin already in use, GPIO 0` | WLED button 0 still on GPIO 0 from older settings: set it to −1 in *LED Preferences* |
| `camera pin already in use, GPIO 25` | LED output still on WLED's PSRAM default 25: move it to GPIO 13 |
| Upload fails | IO0 must be at GND during reset to enter download mode (adapter button or wire) |

## LEDs

| Symptom | Check |
|---|---|
| LEDs show one flat colour | that is the effect's **Fallback** (colour 1): the camera is not delivering — see Info |
| Colours on the wrong edge / mirrored | *leds*: `start-corner`, `clockwise`, `offset`, `reverse-*` (all "as seen from the front"). Test with a picture whose four edges have different colours |
| Whole picture mirrored left/right or upside down | camera mounting: `sensor:hmirror` / `sensor:vflip`, or `grid:mirror-x/y`, `grid:rotation` |
| Only part of the strip reacts / pattern stretched | Info "Ambilight LEDs: N in layout (strip M)": the segment length should equal the layout total, otherwise the layout is stretched over the segment |
| Flicker, random colours on the strip | data line: level shifter, 330 Ω resistor, common ground, power injection. **S3: keep LEDs on the RMT driver** — the parallel (I2S/LCD) LED driver resets the camera's LCD_CAM peripheral |
| Colours too pale / too strong | effect sliders Saturation and Gain; `color:gamma` 18–24 often looks better; disable camera auto white balance and set `wb-mode` |
| Colours lag or jump | effect slider Smoothing (higher = calmer, slower); Info "Ambilight latency" shows capture → zones time |
| LEDs never go dark | effect slider Min brightness; `color:black-threshold` decides what counts as a black screen |
| Black bars of films tint edges dark | `grid:dark-threshold` (e.g. 16) ignores dark pixels in zones that also contain picture |

## Camera picture

| Symptom | Check |
|---|---|
| `/ambilight` shows no picture | "The camera picture needs …" message: unlock settings (PIN) and use a device on the local network; otherwise wait a few seconds after the camera starts |
| Picture dark/bright/pumping with the TV content | turn off `auto-exposure` and set `exposure`; turn off `auto-gain` |
| Colour cast | set `auto-wb` off and pick `wb-mode`, then fine-tune `color:gain-r/g/b` with a white test picture |
| Moving horizontal bands | TV backlight PWM against camera exposure: try a different `exposure` value |
| Garbled/corrupted picture, many decode errors | signal integrity of the parallel camera bus: shorter wires, solid ground, `xclk-mhz` 10 |

## WLED behaviour

| Symptom | Check |
|---|---|
| Preset with TV Ambilight now shows another effect | effect IDs are assigned at boot; after changing the set of compiled usermods, re-save the preset — or use an *API command* preset `{"TVAmbilight":{"on":true}}`, which does not depend on the ID |
| TV mode "off" goes to Solid | the previous effect is remembered in RAM only; after a reboot "off" uses Solid |
| Camera keeps running after switching effect | by design for `idle-timeout` seconds (default 10), and while `/ambilight` is open (15 s after the last poll) |
| Settings change ignored | pin and camera changes are applied after the camera task has stopped (up to a few seconds); check Info for faults |

## Build

| Symptom | Fix |
|---|---|
| `'xtensa-esp32-elf-g++' is not recognized`, `MSys/Mingw is not supported` | build from PowerShell or cmd, not Git Bash |
| `Couldn't locate module tv_ambilight` | `WLED/platformio_override.ini` missing — copy `platformio_override.ini.example` |
| `expected unqualified-id before numeric constant` near `MAX_LEDS` | name clash with WLED's `MAX_LEDS` macro: do not use that identifier in usermod code |
