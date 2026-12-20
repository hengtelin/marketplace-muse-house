# SD-card custom home backgrounds

Status: shipped in v1.5 (2026-12-16) + host-tested (manifest
parser, registry, built-in background actions); floor/foot and
persistence board checks pending. Remote + hotspot background
push with hot-load and dance-move action kinds shipped in
v1.6.0 (2026-12-19), board check owed. Trial (2026-12-19, not
published, board check owed): background picker takes the
character picker's double-tap UX (below); not in v1.6.0.

Drop a background pack on the microSD card, reboot, and it appears
as a card after the built-ins (Classic / Seaside Day / Cozy Room /
Office) in Settings → Background. Muse can also push one over
Wi-Fi (`file.put_url` with `kind:"background"`, see
[unit-control-push.md](unit-control-push.md)) or the user can
upload a background pack zip on the hotspot File Transfer page —
both hot-load (or replace in place) with no reboot. A pack can also declare
background-specific actions that play after the normal idle cycle
while that background is selected. Built-ins: Cozy Room appends
`ddr` 10 s after the cycle; Office replaces the idle cycle with
only `effortless`, `sweating`, `soul` 20 s each (60 s total, then
muted idle autopilot).

## Pack layout

```
/backgrounds/<id>/bg.json
/backgrounds/<id>/bg.rgb565
```

- `<id>` is the pack id: a slug matching `[a-z0-9-]{1,24}`.
- `bg.rgb565` is the picture: raw little-endian RGB565, exactly
  320×240 pixels (153600 bytes), row-major, no header.
- `bg.json` is the manifest (at most 4096 bytes):

```json
{
  "id": "sakura-room",
  "name": "Sakura Room",
  "light": true,
  "actions": [
    {"kind": "ddr", "seconds": 10},
    {"kind": "effortless", "seconds": 10}
  ]
}
```

| Field | Rules |
|---|---|
| `id` | Required. Slug `[a-z0-9-]{1,24}`, must equal the folder name. Reserved ids are rejected: `classic`, `seaside`, `seaside-day`, `cozy`, `cozy-room`, `office`. |
| `name` | Required. Display name, 1–24 characters (write UTF-8 directly; `\uXXXX` escapes are not supported). |
| `light` | Optional, default `true`. `true` = dark chrome text (clock, state) on top, like the built-in light themes; `false` for dark artwork that needs light text. |
| `actions` | Optional, at most 6. See below. |

## Drawing the picture

The image is authored in 320×240 reference space and nearest-sampled
to the screen, the same space the built-in themes use.

- **Floor horizon at or above y=168.** The avatar's feet sit at
  about y=185, so the floor plane must start above them or the
  character looks like it is wading/floating. Put the wall/floor
  boundary at y=168 (the built-ins do) and the feet land on the
  floor, rug, sand, or carpet.
- **Keep the top-left corner calm** — the Home clock lives there.
- **Keep the centre readable** — the avatar stands in the middle;
  busy detail behind it fights the character. Decorate the sides.
- Pick `light` to match the artwork's overall brightness so the
  clock and state text stay readable.

Convert any PNG (resize/crop to 320×240 first) with Python + Pillow:

```python
import struct
from PIL import Image

img = Image.open("my-room.png").convert("RGB").resize((320, 240))
raw = bytearray()
for r, g, b in img.getdata():
    raw += struct.pack("<H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
assert len(raw) == 153600
open("bg.rgb565", "wb").write(raw)
```

## Appended actions

`actions` lists extra idle actions for this background. They append
**after** the existing idle cycle, in listed order, and only while
this background is selected. Each entry is
`{"kind": "<kind>", "seconds": <3..30>}`:

| `kind` | Action |
|---|---|
| `ddr` | Dance-dance-revolution stepping |
| `effortless` | Effortless/working pose |
| `sweating` | Sweating under pressure |
| `soul` | Soul leaving the body |
| `uma` / `paw` / `point` / `cheer` / `spin` / `bangboo` / `sidehop` / `wave` | The existing dance moves (same vocabulary as the Taiko dancer). Each is a 4 s phrase looped for the declared seconds; `wave` plays once then holds neutral. Rig2/SD characters render the exact pose; the SDF character approximates it. Example: a Sixth Street pack declaring `{"kind":"bangboo","seconds":10}` stands the character on that street doing the Bangboo wiggle after the idle cycle. |

At most 6 actions. An entry with an unknown `kind`, a missing
`seconds`, or `seconds` outside 3–30 is skipped on its own (the
pack still loads; the boot log notes skipped actions), as are
entries past the sixth.

Built-ins: Cozy Room appends `ddr` 10 s after the full cycle;
Office replaces the cycle (20 s each, 60 s total); Classic and
Seaside Day → none. SD packs always append — there is no
replace-the-cycle mode in `bg.json`.

## Loading, caps, and validation

- Packs are scanned once at boot, in the same SD mount as SD
  characters, before Settings resolves the saved selection.
  Changing packs directly on the card needs a reboot; packs pushed
  by Muse or uploaded via the hotspot hot-load instead (below).
- At most 32 entries in `/backgrounds/` are examined; pack folders
  are validated in byte-wise folder-name order and at most **8
  packs** load. Extra packs are skipped with a note.
- A pack is skipped (boot continues, Settings → Background shows a
  "skipped" note with the last reason) when: the folder name is not
  a valid slug or does not match `id`; `bg.json` is missing,
  oversized, or invalid (missing `id`/`name`, bad slug, name over
  24 chars, malformed `light`/`actions`); `bg.rgb565` is missing or
  not exactly 153600 bytes; the id is reserved or duplicates an
  earlier pack; or memory runs out.
- No `/backgrounds/` folder (or no card) is normal and silent.

## Remote / hotspot install (hot-load)

Two paths install a pack without removing the card or rebooting:

- **Muse push**: `file.put_url` with `kind:"background"` downloads
  a pack zip (≤256 KiB, HTTPS, optional SHA-256) containing
  `bg.json` + `bg.rgb565` at the root, in `<id>/`, or in
  `backgrounds/<id>/`. Any other file in the zip rejects it.
- **Hotspot File Transfer**: upload a zip containing
  `backgrounds/<id>/bg.json` + `backgrounds/<id>/bg.rgb565`
  (the same tree form as the SD example zip; a bare
  `<id>/bg.rgb565` stays a Taiko stage image, so the pair form
  matters). Background packs can ride in a zip alongside song
  packs / characters / songs.

Both validate before storing (manifest parses, folder matches id,
not reserved, image exactly 153600 bytes, 8-pack cap for new ids),
store atomically to `/backgrounds/<id>/` (both files via tmp +
backup hop; a failure restores the previous pair and installs
nothing), then hot-load: a new pack appears in Settings →
Background immediately; a pack whose id is already loaded is
replaced in place (same slot, new picture/actions, Home repaints
even if it is the selected background). Muse push with
`select:true` also selects + persists it; hotspot upload does not
auto-select. Neither path runs while SD music is playing.

## Picker UX (shipped v1.6.1)

Settings → Background now matches the character picker
([sd-characters.md](sd-characters.md) R3/I3); previously a
single tap selected and stayed on the page. Single tap only
highlights (green border); double-tap selects and returns
Home; the page carries a "Double-tap to choose" note. Done
selects the highlighted card, or keeps the current selection
writing nothing — so a retained missing-SD-pack record (below)
is preserved, not cleared. Scrolling/dragging cancels a
pending tap, not the highlight. The selected card is distinct
from the highlighted one: accent border + pressed background.

## Selection persistence

The choice is saved by pack **id**, never by boot-local position:
NVS `home_bg` = 255 (SD sentinel) plus `home_bg_id` (and
`home_bg_name` for the missing-pack note), written in one commit.
Picking a built-in clears the SD record in the same commit, so an
old selection cannot resurrect. If the saved pack is absent or
invalid on a later boot, Home shows Classic, the record is kept,
Settings names the missing pack, and the background returns when
the pack does. The selection also applies to the Clock / Timer app
and (trial R8 in [clock-and-timer.md](clock-and-timer.md)) the
resident Clock pager page, like the built-ins.

## Example

`sakura-room` (above): a cream-and-pink room, window and sakura
branch on the right, floor horizon at y=168, rug under the avatar's
feet, appending `ddr` 10 s then `effortless` 10 s. Copy the
`backgrounds/` folder to the SD card root and reboot; it appears in
Settings → Background as "Sakura Room".

## Tests

- HARDWARE-GATED (trial picker UX): single tap highlights only
  (green border, no selection change), double-tap selects +
  returns Home, Done selects highlighted / keeps current
  writing nothing (missing-pack record preserved),
  scroll/drag cancels the pending tap but keeps the highlight,
  selected (accent + pressed) vs highlighted stay distinct.
