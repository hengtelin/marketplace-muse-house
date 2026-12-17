# Hardware — FNK0104B / ES3C28P board

Everyone in the group runs the same board, so this page is the shared
reference: what the board is, which pin does what, what battery and SD
card to use, how to flash it, and the quirks already paid for in
debugging time. Pin numbers below come from the board support code in
this repo (`firmware/sdk-overlay/esp32/components/muse/boards/board_lcdwiki_es3c28p.c`
and `.../components/muse/muse_sdplay.c`), not from a datasheet guess.

## Board identity

- **Board:** Freenove FNK0104B / LCDWiki ES3C28P class — a generic
  2.8" ESP32-S3 display board (also sold under other names). The
  firmware treats them as the same hardware.
- **SoC:** ESP32-S3 (N16R8 variant): **16 MB flash, 8 MB octal PSRAM**.
- **Display:** ILI9341, 240×320 native portrait, driven over SPI and
  rotated to **320×240 landscape** in the UI.
- **Touch:** FT6336G capacitive touch, on the shared I2C bus.
- **Audio:** ES8311 codec (one microphone + speaker) with an FM8002E
  speaker amplifier.
- **Storage:** microSD slot on the SDMMC peripheral (4-bit).
- **Button:** one user button, **BOOT** (GPIO0). It is push-to-talk
  and the pairing-confirmation button; on the Settings/Radio tiles a
  BOOT press returns to the face without recording. Settings are
  touch-only. Holding BOOT at power-on enters the ROM download mode —
  that is not counted as a press.
- **USB-C:** power, charging, flashing, and serial console (native
  USB Serial/JTAG; no USB-UART bridge chip).
- **LED:** a WS2812 is present on the board but unused by this
  firmware (status is shown on screen); its GPIO is not referenced in
  the board file, so it is not listed in the pin map below.
- **Battery sensing:** battery voltage is read through a ×2 divider
  on GPIO9 (ADC1 channel 8). The charger status drives only an LED,
  so "charging" is inferred (on USB with the battery below full).

Not this board: the cheap yellow-board "CYD" (ESP32-2432S028 class,
classic ESP32, resistive touch, ~$17) looks similar and **cannot run
this firmware**. Check for ESP32-S3 + capacitive touch before buying.

## Pin map

Exact GPIOs from the board file. Do not reassign these in code or
wiring without checking the whole table — several are strapping pins
or share buses.

| Function | GPIO | Notes |
|---|---|---|
| LCD SCLK | 12 | SPI2 host |
| LCD MOSI | 11 | |
| LCD MISO | 13 | |
| LCD CS | 10 | |
| LCD DC | 46 | strapping pin; driven as output after boot |
| LCD backlight | 45 | strapping pin; active high, LEDC PWM 20 kHz |
| LCD reset | — | tied to board EN; driver uses software reset |
| I2C SDA | 16 | shared bus: codec + touch |
| I2C SCL | 15 | |
| Touch INT | 17 | FT6336G, I2C address 0x38 |
| Touch RST | 18 | pulsed in code with a 300 ms settle (see quirks) |
| I2S MCLK | 4 | ES8311, I2C address 0x18 (0x19 strap probed as fallback) |
| I2S BCLK | 5 | |
| I2S WS | 7 | |
| I2S DIN | 6 | codec ADC out → ESP in (microphone) |
| I2S DOUT | 8 | ESP out → codec DAC in (speaker) |
| Speaker amp enable | 1 | FM8002E, **active low**, driven directly |
| BOOT button | 0 | push-to-talk / pairing confirm; download-mode strap |
| Battery ADC | 9 | ADC1 channel 8, through a ×2 divider |
| microSD CLK | 38 | SDMMC, 4-bit |
| microSD CMD | 40 | |
| microSD D0 | 39 | |
| microSD D1 | 41 | |
| microSD D2 | 48 | |
| microSD D3 | 47 | |

## Display and touch notes

- The UI is landscape 320×240. The character stage inside it is a
  **128×80 grid on a 320×200 canvas** (Rig2 characters are captured
  at 256×160 and composited 2:1 into the grid).
- Panel setup: colour inversion on, `swap_xy` on, BGR element order
  with byte-swapped RGB565.
- Touch mapping: native touch coordinates are 240×320 portrait, and
  `esp_lcd_touch` applies mirrors **before** `swap_xy` (despite its
  header wording). Current mapping is `swap_xy=1, mirror_x=1,
  mirror_y=0` with `x_max=239, y_max=319`, matching the 180°-rotated
  display. If touch ever lands rotated after a panel change, this is
  the transform to revisit — raw points are logged in serial.
- Touch tuning: the driver hard-codes a touch threshold of 128 and a
  point rate of 14, which missed light taps on hardware. Firmware
  overwrites both after creation: **threshold 40, point rate 20**.
- The FT6336G needs a long settle after reset (firmware pulses RST
  and waits 300 ms); with the driver's own short reset its registers
  read back as 0x00 and init is rejected.

## Battery

- **3.7 V single-cell LiPo, JST 1.25 mm 2-pin connector.**
- **Not JST-PH 2.0 mm** — the common Adafruit/Micro Center style
  battery connector does not fit this board. Check the connector
  pitch in listing photos before ordering.
- Before first plug-in, verify red/black polarity against the BAT
  markings on the board; JST leads are not universally wired the
  same way.
- Charge rate is ~290 mA, so large cells charge slowly.
- Runtime estimates (labelled estimates, not measurements):
  1100 mAh ≈ 3.5 h, 3000 mAh ≈ 9 h. The gadget usually runs on
  USB-C at a desk, so the smaller cell is a reasonable default.

## microSD card

- **FAT32, Class 10; 16 GB cards are known-good.** Format each card
  and spot-check playback after copying files — cheap bulk cards
  occasionally contain duds.
- Card root:
  - `token.txt` — your own SDK token, imported at boot (see
    `firmware/SD-TOKEN-HOWTO.md`).
  - `wifi.txt` — line 1: 2.4 GHz SSID, line 2: password; reboot to
    import. The reliable Wi-Fi path (see quirks).
- `/characters/*.mchar` — SD-loaded characters (see
  `firmware/sd-characters/`); reboot after copying, then
  double-tap the card in Settings → Character to choose it.
- `/music/` — MP3 files for the Music tile (card root is scanned
  too). MP3 only; the decoder does not play other formats.
- Files stay on the card and re-import every boot. Because
  `token.txt` stays on the card, **the card is a credential** —
  treat it like one and never commit `token.txt`/`wifi.txt`.

## Memory budget (the expensive lesson)

The board has **8 MB PSRAM but only ~512 KB of internal SRAM**, and
they are not interchangeable:

- DMA buffers (audio I2S, display SPI) and various driver/Wi-Fi/BLE
  allocations must live in internal RAM. Audio DMA is internal-only.
- Plain static arrays land in internal RAM by default. The sdkconfig
  PSRAM flags alone do **not** move them; large buffers need an
  explicit `EXT_RAM_BSS_ATTR` annotation (or a PSRAM allocation).
- This bit us for real: ~58 KB of avatar/SD static buffers sitting in
  internal RAM starved audio init ("Audio unavailable: out of
  memory") and broke QR rendering. Moving them to PSRAM returned
  exactly **57,760 B** of internal heap and fixed both.
- Character previews (248,768 B), the radio ring buffer (512 KB),
  and LVGL objects already live in PSRAM — keep new large buffers
  there, and check the linker map (`.dram0.bss`) when adding statics.

## Flashing

Builds are **tokenless**; each person supplies their own token via
`token.txt` on SD. Never flash a binary with someone else's token
baked in.

For an update that keeps Wi-Fi, token, pairing and settings, use
the **segmented four-file flash** from the release (filenames below
are v1.5; substitute the version you downloaded):

```
python -m esptool --chip esp32s3 -p <PORT> -b 460800 --before default-reset --after hard-reset write-flash 0x0 muse-gadget-fnk0104b-v1.5-bootloader.bin 0x10000 muse-gadget-fnk0104b-v1.5-partition-table.bin 0x1d000 muse-gadget-fnk0104b-v1.5-ota-data.bin 0x20000 muse-gadget-fnk0104b-v1.5-ota.bin
```

These segments skip the NVS partition (`0x11000`–`0x1d000`, where
Wi-Fi, token, pairing and settings live), so nothing there is
erased. GitHub OTA (v1.2 or newer) likewise preserves them.

- **Check the port every time** (Windows `COMx`, `/dev/cu.usbmodem*`
  on Mac) — it changes between sessions and cables. Flashing the
  wrong port is the classic self-own.
- The **merged image is first-flash / recovery only**: writing
  `<merged.bin>` at `0x0` spans the NVS partition and **erases
  Wi-Fi, token, pairing and settings** — a merged reflash does
  *not* preserve them. **`erase-flash` wipes all of that** too —
  only use either when deliberately starting over (e.g. verifying
  first-boot setup).
- If the chip won't enter the bootloader: hold BOOT, tap RESET,
  release BOOT, flash again.
- Use a distinct, versioned `.bin` filename per build and verify
  size/SHA256 before flashing; reused names have flashed old builds.

## Known quirks

- **Wi-Fi is 2.4 GHz only.** A 5 GHz-only SSID will never join.
- **Wi-Fi setup:** the hotspot QR page and phone join are verified
  working; termination of the "Joining…" step after credential
  submit is still pending (Step 1). Until it lands, `wifi.txt` +
  reboot is the reliable path.
- **Radio:** internet radio has a ~0.5 s gap roughly every 30 s
  (ring-buffer underrun/rebuffer). It is a firmware issue, not a
  board defect. Streams must be direct MP3; the decoder is MP3-only.
- **Audio init races boot:** audio competes with Wi-Fi/BLE bring-up
  for internal heap. Firmware retries and degrades with an on-screen
  reason instead of a bare error page; if you see "Audio
  unavailable", capture serial from boot — the heap lines name the
  stage.
- **Touch init is fragile** without the long reset settle above;
  firmware boots without touch rather than failing entirely, so a
  dead-touch unit still shows the face and BOOT still works.
- **First-boot wizard** runs once (pair if a token is found → Wi-Fi
  → character), is skippable, and can be re-run from
  Settings → Setup guide.
