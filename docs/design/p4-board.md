# ESP32-P4 board (Guition JC4880P443)

Status: SPIKE REBUILT 2026-12-13 with pin fixes (tokenless,
rev <3.0 image) — board confirmed JC4880P443C_I_W, pins
confirmed against the vendor schematic and vendor xiaozhi
config.h. Fixes vs first spike: DSI lane rate 550→500 Mbps, C6
SDIO pins pinned explicitly in the overlay (were esp_hosted
defaults). Touch RST GPIO22 / INT GPIO21 were already correct per
schematic (an external BSP's GPIO3 reset claim is unreliable).
Verified correct: DPI 34 MHz, timings h 12/42/42 v 2/8/166, LCD
RST GPIO5, BL GPIO23, LDO3 2.5 V, GT911 I2C SDA7/SCL8,
ES8311+NS4150B I2S MCLK13/BCLK12/LRCK10/DOUT9/DIN48, PA GPIO11,
BOOT GPIO35, C6 SDIO slot 1 CLK18/CMD19/D0–D3 14–17/reset54,
SD 43/44/39–42 + LDO4. Nothing hardware-verified yet; check
P4 silicon rev (chip-id) before first flash. The Waveshare
ESP32-P4 4.3" board is a different pinout; do not mix.

Goal: the full Marketplace House gadget — character stage, radio/SD
music, character server, GitHub OTA, BLE pairing, Wi-Fi hotspot
setup — on the Guition JC4880P443: ESP32-P4 (no radio) + ESP32-C6
coprocessor, 4.3" 480×800 ST7701S MIPI-DSI, GT911 touch, ES8311
codec, microSD, BOOT on GPIO35.

## User steps (once hardware-verified)

1. Board confirmed `JC4880P443C_I_W`; check P4 silicon revision
   (esptool chip-id). Guition ships rev v1.3; the spike overlay
   targets rev <3.0.
2. Flash the merged tokenless image once over USB-C (no
   erase-flash on updates).
3. First boot runs the same wizard as the FNK0104B: BLE pairing,
   Wi-Fi hotspot QR or `wifi.txt`, character choice. BOOT
   (GPIO35) is push-to-talk.
4. Characters arrive the same ways: microSD `/characters/*.mchar`,
   phone hotspot upload, character server. Updates via Settings →
   Software update.

## Design choices

- **Hand-driven board file, not the vendor BSP.**
  `guition/guition_boards` (MIT) carries the pin map, timings and
  ST7701 init table, but every published version requires
  ESP-IDF ≥6.1 + `esp_board_manager`; this firmware builds on
  IDF v6.0.1. `board_guition_jc4880p443.c` hand-drives esp_lcd
  like the ES3C28P board, reusing Guition's init table (the panel
  does not come up on the ST7701 driver's default table) and
  timings. Revisit the BSP if/when the SDK moves to IDF 6.1.
- **Radio via esp_hosted.** Wi-Fi and the BLE controller live on
  the C6, reached over 4-bit SDIO slot 1 (D0–D3 GPIO14–17,
  CLK 18, CMD 19, C6 reset GPIO54 — esp_hosted's P4 defaults,
  matching the BSP). `esp_wifi_remote` (hosted library) keeps the
  existing `esp_wifi_*` calls working, including APSTA for the
  setup hotspot; NimBLE host runs on the P4 with the C6 as
  controller (`esp_hosted_bt_host_stack_setup()` before
  `nimble_port_init()`, per Espressif's `bleprph_wifi_coex`
  example). Pinned: `esp_hosted` 3.0.10, `esp_wifi_remote` 1.6.5.
- **C6 coprocessor firmware is a pairing of versions.** Host and
  coprocessor esp_hosted versions must agree, or Wi-Fi/BLE fail
  silently. What Guition ships on the C6 is unknown until the
  board arrives; updating it is over-SDIO OTA from the host or
  direct flashing. This is the spike's biggest unknown.
- **Silicon revision is a build-time fork.** P4 rev <3.0 and
  ≥3.0 are mutually exclusive in IDF
  (`CONFIG_ESP32P4_SELECTS_REV_LESS_V3`). The overlay selects
  <3.0 with min rev v1.0 (Guition ships v1.3). A rev ≥3.0 board
  needs those two lines dropped and a rebuild; a <3.0 binary
  will not boot on ≥3.0 and vice versa. OTA images must never
  cross this fork — release assets need the revision in the name
  before this board joins any update channel.
- **Portrait UI reuses the shared layout.** 480×800 is not
  "small" by the UI's rules, so the full layout runs with the
  character stage scaled to the 480 width. Settings/radio/SD
  pages are untested at this geometry until hardware.
- **SD pins are per-board, one header.** `muse_sd_pins.h` holds
  the slot wiring + host setup for every `CONFIG_MUSE_HAS_SD`
  board (ES3C28P, JC4880P443); SD music, boot import and
  character install all mount through it. JC4880P443 card IO is
  powered by on-chip LDO4; the DSI PHY by LDO3 at 2.5 V.
- **No battery gauge.** IP5306 charger, no documented battery
  ADC; `read_power` is NULL until a sense pin is confirmed.

## Requirements

- R1. One board target (`jc4880p443`, `esp32p4`) builds the full
  gadget tokenless; ES3C28P build unchanged.
- R2. Display: ST7701S DSI with Guition init table, LDO3 PHY
  power, backlight PWM GPIO23, splash first (boot-and-memory).
- R3. Touch: GT911 on shared I2C (SDA 7/SCL 8, RST GPIO22,
  INT GPIO21 per vendor schematic), address probed
  0x5D then 0x14, failure degrades to no-touch, never blocks boot.
- R4. Audio: ES8311 duplex I2S (MCLK 13/BCLK 12/WS 10/DOUT 9/
  DIN 48), amp GPIO11 active high, init retry + degrade.
- R5. Wi-Fi STA + APSTA hotspot and BLE pairing work through the
  C6 with no changes above `wifi_mgr`/`ble_server` init.
- R6. microSD mounts (SDMMC 43/44/39–42 + LDO4) for music,
  token/wifi import, SD characters, character-server install.
- R7. Character stage, char server client and GitHub OTA reuse
  unchanged (HTTPS over hosted Wi-Fi).

## Invariants

- I1. Never flash a <3.0-rev binary on ≥3.0 silicon or the
  reverse; revision is in the image name and release asset name.
  Origin: IDF mutually-exclusive rev support; Guition ships
  v1.3 while newer P4 boards ship 3.x.
- I2. Host and C6 coprocessor esp_hosted versions stay in
  agreement; a mismatch is diagnosed from the boot log, not by
  swapping Wi-Fi code. Origin: esp_hosted version-pairing
  failures are silent on the radio.
- I3. The ST7701 init table is Guition's, verbatim; do not
  "simplify" to the driver default. Origin: panel stays black
  on the default table (vendor/community reports).
- I4. SD mount sites share `muse_sd_pins.h`; no board pin
  literals at mount sites. Origin: three mount sites previously
  hard-coded ES3C28P pins.
- I5. Touch/audio/display failures degrade plainly (log +
  caption/no-touch), never a silent black screen. Origin:
  Step 0c black-screen incident (boot-and-memory).

## Tests

| Item | Coverage |
|---|---|
| R1 | Build: `tools/muse/board.sh build jc4880p443` (IDF v6.0.1, tokenless) + ES3C28P rebuild regression |
| R2–R4 | HARDWARE-GATED: first flash — splash, touch raw-point log, codec probe ACK, radio/SD playback |
| R5 | HARDWARE-GATED: BLE advertises `MuseGadget-XXXXXX`, pairing, hotspot QR join, home Wi-Fi join; C6 firmware version from boot log |
| R6 | HARDWARE-GATED: SD mount + `/characters` scan + music list |
| R7 | HARDWARE-GATED: char server connect/claim/pull; OTA check (no install across rev fork, I1) |
| I1 | Overlay rev lines + image naming; chip-id before first flash |
| I2 | GAP: log host + coprocessor esp_hosted versions at boot |
