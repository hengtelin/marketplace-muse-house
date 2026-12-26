#!/usr/bin/env python3
"""Convert an author PNG to a .mspr sprite (host_api v2 phase 3).

Firmware has no PNG decoder by design: authors draw PNGs, this
repo tool converts them to the one format the gadget decodes.

.mspr format v1 (all integers little-endian):
  16-byte header: "MSPR", u8 version=1, u8 palette_count (1..64),
  u8 frames (1..16), u8 reserved=0, u16 frame width (1..128),
  u16 frame height (1..128), u32 reserved=0.
  Palette: palette_count x u16 RGB565 (the framebuffer format).
  Rows: frames stacked vertically (frame 1 rows first, then
  frame 2, ...), each row a sequence of RLE runs
  (u8 count 1..width, u8 index) whose counts sum to exactly the
  width. Index 0..palette_count-1 is a palette color; index 255
  is transparent (1-bit alpha: a pixel is opaque or invisible,
  there is no blending). The file ends exactly after the last row.

Conversion rules (deterministic: same PNG + options -> same
bytes, palette in first-appearance row-major order):
  - PNG alpha < 128 -> transparent; alpha >= 128 -> opaque.
    Semi-transparent pixels are NOT blended; draw hard edges.
  - Opaque colors are quantized to RGB565; colors that collapse
    to the same RGB565 value share a palette entry. More than
    64 distinct RGB565 colors is an error (reduce colors in the
    source; this tool never dithers or silently requantizes).
  - Multi-frame sheets are vertical: image height must be
    frame_height * frames. Pass --frames N or --frame-height H.

Caps (firmware): frame <=128x128, <=16 frames, total assets
<=512 KiB per app on SD, decoded resident <=256 KiB PSRAM/app.

Usage:
  python3 apps/tools/make_sprite.py house.png apps/farm/assets/house.mspr
  python3 apps/tools/make_sprite.py crop.png apps/farm/assets/crop.mspr --frames 4
  python3 apps/tools/make_sprite.py --info apps/farm/assets/crop.mspr
"""
import hashlib
import struct
import sys
from pathlib import Path

SPRITE_MAX_W = 128
SPRITE_MAX_H = 128
SPRITE_MAX_FRAMES = 16
SPRITE_MAX_PALETTE = 64
SPRITE_DECODED_MAX = 256 * 1024
TRANSPARENT = 255


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def encode_mspr(width, height, frames, palette, pixels):
    """pixels: width*height*frames indices (255 = transparent),
    frame-major, row-major. palette: list of RGB565 ints."""
    if not (1 <= width <= SPRITE_MAX_W and 1 <= height <= SPRITE_MAX_H):
        raise ValueError(f"frame {width}x{height} outside "
                         f"1..{SPRITE_MAX_W} x 1..{SPRITE_MAX_H}")
    if not 1 <= frames <= SPRITE_MAX_FRAMES:
        raise ValueError(f"frames {frames} outside 1..{SPRITE_MAX_FRAMES}")
    if not 1 <= len(palette) <= SPRITE_MAX_PALETTE:
        raise ValueError(f"palette {len(palette)} outside "
                         f"1..{SPRITE_MAX_PALETTE} colors")
    if len(pixels) != width * height * frames:
        raise ValueError("pixel count does not match dimensions")
    out = bytearray()
    out += b"MSPR" + bytes([1, len(palette), frames, 0])
    out += struct.pack("<HHI", width, height, 0)
    for c in palette:
        out += struct.pack("<H", c)
    for row in range(height * frames):
        base = row * width
        x = 0
        while x < width:
            idx = pixels[base + x]
            if idx != TRANSPARENT and idx >= len(palette):
                raise ValueError(f"pixel index {idx} outside palette")
            run = 1
            while x + run < width and pixels[base + x + run] == idx:
                run += 1
            out += bytes([run, idx])
            x += run
    return bytes(out)


def parse_mspr(data):
    """Validate .mspr v1 (the firmware rules in
    muse_lua_sprite_valid). Return (info, error): exactly one is
    meaningful. info has width/height/frames/palette/decoded."""
    if len(data) < 16:
        return None, f"sprite {len(data)} B shorter than 16 B header"
    if data[:4] != b"MSPR" or data[4] != 1 or data[7] != 0:
        return None, "sprite header is not MSPR v1"
    palette_count, frames = data[5], data[6]
    width, height, reserved = struct.unpack_from("<HHI", data, 8)
    if reserved != 0:
        return None, "sprite reserved header bytes nonzero"
    if not 1 <= palette_count <= SPRITE_MAX_PALETTE:
        return None, f"sprite palette {palette_count} outside 1..64"
    if not 1 <= frames <= SPRITE_MAX_FRAMES:
        return None, f"sprite frames {frames} outside 1..16"
    if not (1 <= width <= SPRITE_MAX_W and 1 <= height <= SPRITE_MAX_H):
        return None, f"sprite frame {width}x{height} over 128x128 cap"
    decoded = width * height * frames
    if decoded > SPRITE_DECODED_MAX:
        return None, f"sprite decoded {decoded} B over 256 KiB cap"
    pos = 16 + palette_count * 2
    if len(data) < pos:
        return None, "sprite truncated inside palette"
    palette = [struct.unpack_from("<H", data, 16 + i * 2)[0]
               for i in range(palette_count)]
    for _row in range(height * frames):
        filled = 0
        while filled < width:
            if pos + 2 > len(data):
                return None, "sprite truncated inside RLE rows"
            count, idx = data[pos], data[pos + 1]
            pos += 2
            if count == 0 or filled + count > width:
                return None, "sprite RLE run overruns its row"
            if idx != TRANSPARENT and idx >= palette_count:
                return None, f"sprite index {idx} outside palette"
            filled += count
    if pos != len(data):
        return None, f"sprite has {len(data) - pos} trailing byte(s)"
    return {"width": width, "height": height, "frames": frames,
            "palette": palette, "decoded": decoded,
            "size": len(data)}, None


def decode_mspr(data):
    """Return (info, pixels) or raise ValueError. pixels are
    palette indices, 255 = transparent, frame-major row-major."""
    info, err = parse_mspr(data)
    if err:
        raise ValueError(err)
    width = info["width"]
    pos = 16 + len(info["palette"]) * 2
    pixels = []
    for _row in range(info["height"] * info["frames"]):
        filled = 0
        while filled < width:
            count, idx = data[pos], data[pos + 1]
            pos += 2
            pixels.extend([idx] * count)
            filled += count
    return info, pixels


def png_to_mspr(path, frames=1, frame_height=None):
    """Convert one PNG. Returns (mspr_bytes, info_dict)."""
    from PIL import Image  # lazy: validator imports parse only

    img = Image.open(path).convert("RGBA")
    width, total_h = img.size
    if frame_height is not None:
        if total_h % frame_height != 0:
            raise ValueError(
                f"image height {total_h} is not a multiple of "
                f"--frame-height {frame_height}")
        frames = total_h // frame_height
    if total_h % frames != 0:
        raise ValueError(
            f"image height {total_h} does not split into "
            f"{frames} equal frames")
    height = total_h // frames
    palette = []
    palette_index = {}
    pixels = []
    for r, g, b, a in img.getdata():
        if a < 128:
            pixels.append(TRANSPARENT)
            continue
        c = rgb565(r, g, b)
        if c not in palette_index:
            if len(palette) >= SPRITE_MAX_PALETTE:
                raise ValueError(
                    "more than 64 distinct RGB565 colors; reduce "
                    "colors in the source PNG (no dithering here)")
            palette_index[c] = len(palette)
            palette.append(c)
        pixels.append(palette_index[c])
    if not palette:
        # Fully transparent sprite: still needs a palette entry.
        palette = [0]
    data = encode_mspr(width, height, frames, palette, pixels)
    info, err = parse_mspr(data)
    if err:  # encode/parse disagreement is a tool bug
        raise ValueError(f"internal: encoded sprite invalid: {err}")
    return data, info


def main(argv):
    args = []
    frames, frame_height = 1, None
    i = 0
    while i < len(argv):
        if argv[i] == "--frames" and i + 1 < len(argv):
            frames = int(argv[i + 1]); i += 2
        elif argv[i] == "--frame-height" and i + 1 < len(argv):
            frame_height = int(argv[i + 1]); i += 2
        elif argv[i] == "--info":
            i += 1
        elif argv[i].startswith("--"):
            print(f"make_sprite: unknown option {argv[i]}")
            return 2
        else:
            args.append(argv[i]); i += 1
    if "--info" in argv:
        if len(args) != 1:
            print(__doc__)
            return 2
        data = Path(args[0]).read_bytes()
        info, err = parse_mspr(data)
        if err:
            print(f"{args[0]}: INVALID {err}")
            return 1
        print(f"{args[0]}: {info['width']}x{info['height']} "
              f"frames={info['frames']} "
              f"palette={len(info['palette'])} "
              f"size={info['size']} B decoded={info['decoded']} B "
              f"sha256={hashlib.sha256(data).hexdigest()}")
        return 0
    if len(args) != 2:
        print(__doc__)
        return 2
    try:
        data, info = png_to_mspr(args[0], frames=frames,
                                 frame_height=frame_height)
    except (ValueError, OSError) as e:
        print(f"make_sprite: {e}")
        return 1
    out = Path(args[1])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    print(f"{out}: {info['width']}x{info['height']} "
          f"frames={info['frames']} palette={len(info['palette'])} "
          f"size={info['size']} B decoded={info['decoded']} B "
          f"sha256={hashlib.sha256(data).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
