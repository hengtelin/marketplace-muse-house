# SD-card-loaded characters (.mchar v1)

Drop a character file on the microSD card and it appears as a card in
Settings → Character (and in the setup wizard) after a reboot — no
firmware rebuild. Data only: no code, scripts, or callbacks in the
file, and the device validates structure and renderer safety, not
artistic quality (host gates/review still apply to contributions).

## Use

1. Export a contributed character package to one `.mchar` file:
   `python3 export_mchar.py --contrib-dir <folder> --name <name>
   --id <id> --display "<Display Name>" --out <id>.mchar`
   (the exporter parses the declarative package data; it never
   compiles or executes contributed C). With no arguments it
   re-exports the sample `sketchy_sd.mchar` from this repo.
2. Copy it to **`/characters/<id>.mchar`** on the card. The filename
   stem must equal the file's internal `id` — a mismatch is skipped
   with a note in Settings → Character.
3. Reboot. Valid files appear after the five built-in cards, ordered
   byte-wise by filename. **Double-tap a card to choose it** (single
   tap only highlights; Done chooses the highlighted card, and Done
   with no highlight writes nothing and keeps the current
   character). Scrolling cancels a pending double-tap but the
   highlight persists for Done. This applies to built-ins too.
4. Caps: at most **8** SD characters load; only the first **64**
   directory entries are examined, in readdir order (candidates
   are sorted by filename afterwards); each file at most
   **64 KiB**. Invalid files are skipped with a Settings note;
   boot never blocks on them. Built-in ids (`mapupu`, `chubby`,
   `girl`, `ana`, `sketchy`, …) are reserved and reject.
5. If the selected SD character is missing or invalid at a later
   boot, the gadget shows Mapupu and Settings → Character says so
   (with the character's name). The selection is remembered:
   reinsert the card and reboot to restore it. Choosing any built-in
   clears the saved SD selection; unpair/reset does **not** (only
   erase-flash does). Card removal while running is not
   hot-swap; loaded characters stay until reboot.

Sample: `sketchy_sd.mchar` (3,937 B, id `sketchy_sd`, display
"Sketchy Mapupu (SD)") loads as an extra Sketchy card — copy it to
`/characters/sketchy_sd.mchar` to try the path. Preview memory is
a fixed 248,768 B PSRAM reservation (13 cards) regardless of SD
count; worst case with 8 maximal SD characters is ~707 kB.

## Format (frozen v1)

Binary, little-endian, CRC32-protected. Header 64 bytes: magic
`MCHAR1\0\0`, version u16 = 1, header_len u16 = 64, total_len u32
(= file length), flags u32 (bit 0: cycle present, required by the
firmware loader in v1; other bits reject), frame_id u8 (0 custom,
1 Chubby, 2 Girl/Ana), palette_count u8 = 32, rest_w/rest_h u16
(16..192 × 16..160, ≤ 24,576 px), display_name_len/id_len u8
(1..31), reserved zero, CRC32 IEEE at offset 56 (computed with that
field zeroed), reserved u32 zero. Then id bytes (slug `[a-z0-9_-]`),
display-name bytes (valid UTF-8, no controls), then TLV sections
(type u16, len u32, data) to EOF:

| Type | Name | Length |
|---:|---|---|
| 1 | META | 136 |
| 2 | RIG_PALETTE | 128 (32 × u32 RGB888) |
| 3 | CYCLE_PALETTE | 128 |
| 4 | REST_IDX_RLE | variable, decodes to rest_w×rest_h |
| 5 | REST_MSK_RLE | variable, decodes to rest_w×rest_h |
| 6 | PROP | 84 (14×6 palette indices, 255 = empty) |
| 7 | CYCLE | 372 (mini A 168 + mini B 168 + floor item 36) |

All seven sections are required by the firmware loader (the parser
also accepts no-cycle packages for host tooling; the loader rejects
them with a Settings note). Unknown types with the 0x8000 bit are
skipped; duplicates reject; at most 16 sections; no trailing bytes.
Parse order: size cap → magic → header → total_len → CRC → strings →
TLV walk.

META (136 B): accent u32; 31 i32 milliunit geometry values in
`mchar.h` field order (rest origin, floor, pivots, nubs, eyes,
mouth, skin bands); big_happy_eyes u8; head_style u8 (0 ears,
1 bob); cycle_flags u16 (badge/sprout/nose/afro/hat_skip_ear/
scene_flat); floor_item_kind u8 (0 generic, 1 flower, 2 honey,
3 marker); 3 reserved zero bytes.

RLE is PackBits-like: control 0..127 = literal run of control+1
bytes; 128..255 = repeat next byte (control−128+3) times. Decoded
length is exactly rest_w×rest_h.

Validation limits (parser-enforced): rest bbox inside the 256×160
stage; palette top byte zero and entry 0 == 0; indices < 32; mask
≤ 5 and mask nonzero ⇒ index nonzero; ≥500 mask-nonzero, ≥100 body,
≥50 face pixels; landmarks x ∈ [−32, 288], y ∈ [−32, 192] with
relational ordering (eyes/shoulders/nubs left<right, neck<chest<
pelvis<ground); floor_y ∈ [120, 160]; skin bands nondecreasing in
[0, 160] with the three blend denominators ≥ 1 stage unit. CYCLE
bytes are restricted to the `spr_ch` alphabet plus `.`.

`mchar.h`/`mchar.c` here are the reference parser (shared with the
firmware); `character_tap.h`/`.c` is the double-tap gesture machine.
Contribution flow: contributed folder (see `../../CONTRIBUTING.md`)
→ export → copy to `/characters/` → reboot → double-tap.


## Prebuilt firmware for character creators

No ESP-IDF needed: flash the prebuilt tokenless BIN once
(`muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin`, 2,953,216 bytes, SHA256 `53b715e8c5fc1c51bfeb461ee2bcd96164a351ebeaea0662968f4212bbf8db24`), published by the
maintainer as a GitHub Release asset on this repository (not in the
git tree; if absent, ask the maintainer or build from source).
Verify the SHA256, check your serial port, and flash with
`python -m esptool --chip esp32s3 --port COM4 --baud 460800 write_flash -z 0x0 muse-gadget-fnk0104b-tokenless-rig2-charpage-ana-sketchy-setup-step1-tokenpage-20261210-merged.bin`
(no `erase-flash` for updates). Then drop `.mchar` files in
`/characters/` on the microSD card and reboot to iterate.
