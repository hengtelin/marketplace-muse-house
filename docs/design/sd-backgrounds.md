# SD-card custom home backgrounds

Status: shipped in v1.5 (2026-12-16) + host-tested (manifest
parser, registry, built-in background actions); floor/foot and
persistence board checks pending.

Drop a background pack on the microSD card, reboot, and it appears
as a card after the built-ins (Classic / Seaside Day / Cozy Room /
Office) in Settings → Background. A pack can also declare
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
  Changing packs on the card needs a reboot.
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

## Selection persistence

The choice is saved by pack **id**, never by boot-local position:
NVS `home_bg` = 255 (SD sentinel) plus `home_bg_id` (and
`home_bg_name` for the missing-pack note), written in one commit.
Picking a built-in clears the SD record in the same commit, so an
old selection cannot resurrect. If the saved pack is absent or
invalid on a later boot, Home shows Classic, the record is kept,
Settings names the missing pack, and the background returns when
the pack does. The selection also applies to the Clock / Timer app,
like the built-ins.

## Example

`sakura-room` (above): a cream-and-pink room, window and sakura
branch on the right, floor horizon at y=168, rug under the avatar's
feet, appending `ddr` 10 s then `effortless` 10 s. Copy the
`backgrounds/` folder to the SD card root and reboot; it appears in
Settings → Background as "Sakura Room".
