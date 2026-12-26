#!/usr/bin/env python3
"""Generate an app's per-app glyph subset atlas (assets/glyphs.mgly).

host.text2 (host_api 2, beta.25) draws non-ASCII text from a
glyph subset generated at authoring time -- no CJK font in
firmware, no optional font pack. This tool scans the app's
main.lua string literals plus its manifest "strings" list
(extra text composed at runtime), extracts the exact
non-ASCII glyph set, rasterizes 16x16 1bpp glyphs, and writes
assets/glyphs.mgly in the format the firmware loads (see
validate_apps.py parse_glyph_atlas / muse_lua_app.h). The
validator then fails the PR if any needed glyph is missing,
so a '?' on device means composed text that was never
declared, not a stale atlas.

Font: an OFL CJK font, pinned by path + index + SHA-256 in
the tool output. Default search: $MUSE_GLYPH_FONT, then the
system Noto Sans CJK (SC face, index 2 of the .ttc) at the
usual distro paths. Override with --font PATH [--font-index N]
(e.g. a repo-pinned font file). Noto Sans CJK is OFL-1.1;
generated atlases are app assets, hash-covered in the catalog.
Requires Pillow (pip install pillow); fontTools, when present,
verifies every codepoint exists in the font's cmap so a
missing glyph is an error here, not a .notdef box on device.

Raster: 15 px em, bbox-centered in the 16x16 cell (low CJK
punctuation bottom-aligned), threshold 110/255. Deterministic
for a given font file + Pillow version; regenerate and commit
the atlas whenever the app's strings change.

Usage:
  python3 apps/tools/make_glyphs.py apps/<id> [--font PATH]
"""
import hashlib
import json
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from validate_apps import (GLYPH_ATLAS_MAX, glyph_codepoints,  # noqa: E402
                           lua_string_literals)

FONT_CANDIDATES = [
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 2),
    ("/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc", 2),
    ("/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", 2),
    ("/System/Library/Fonts/PingFang.ttc", 0),
]
# CJK punctuation that sits on the baseline, not mid-cell.
LOW_PUNCT = {0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF1B, 0xFF1A,
             0x00B7, 0x2026, 0x2025, 0x30FB}


def find_font(cli_font, cli_index):
    if cli_font:
        return Path(cli_font), cli_index or 0
    env = os.environ.get("MUSE_GLYPH_FONT")
    if env:
        return Path(env), cli_index or 0
    for path, index in FONT_CANDIDATES:
        if Path(path).exists():
            return Path(path), index
    return None, 0


def rasterize(font_path, index, codepoints):
    from PIL import Image, ImageDraw, ImageFont
    # Missing-glyph check via cmap when fontTools is available:
    # Pillow would silently draw the .notdef box otherwise.
    try:
        from fontTools.ttLib import TTFont
        tt = TTFont(str(font_path), fontNumber=index, lazy=True)
        cmap = tt.getBestCmap()
        missing = [cp for cp in codepoints if cp not in cmap]
        if missing:
            shown = " ".join(f"U+{cp:04X}({chr(cp)})"
                             for cp in missing[:12])
            raise SystemExit(
                f"font {font_path} has no glyph for "
                f"{len(missing)} codepoint(s): {shown}")
    except ImportError:
        print("warning: fontTools not installed; cannot verify "
              "the font covers every glyph", file=sys.stderr)
    entries = []
    for cp in sorted(codepoints):
        ch = chr(cp)
        img = None
        for size in (15, 14, 13, 12):
            font = ImageFont.truetype(str(font_path), size,
                                      index=index)
            probe = ImageDraw.Draw(Image.new("L", (32, 32), 0))
            bbox = probe.textbbox((0, 0), ch, font=font)
            w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
            if w > 16 or h > 16:
                continue
            img = Image.new("L", (16, 16), 0)
            draw = ImageDraw.Draw(img)
            x = (16 - w) // 2 - bbox[0]
            if cp in LOW_PUNCT:
                y = 15 - h - bbox[1]  # sit on the baseline
            else:
                y = (16 - h) // 2 - bbox[1]
            draw.text((x, y), ch, font=font, fill=255)
            break
        if img is None:
            raise SystemExit(f"glyph U+{cp:04X}({ch}) does not "
                             f"fit a 16x16 cell")
        img = img.point(lambda v: 255 if v >= 110 else 0)
        bitmap = bytearray()
        px = img.load()
        for row in range(16):
            bits = 0
            for col in range(16):
                if px[col, row]:
                    bits |= 0x8000 >> col
            bitmap += struct.pack(">H", bits)
        entries.append(struct.pack("<I", cp) + bytes(bitmap))
    header = (b"MGLY" + bytes([1, 16, 16, 0])
              + struct.pack("<H", len(entries)) + b"\0" * 6)
    return header + b"".join(entries)


def main(argv):
    args = [a for a in argv[1:] if not a.startswith("--")]
    cli_font = None
    cli_index = None
    for i, a in enumerate(argv):
        if a == "--font" and i + 1 < len(argv):
            cli_font = argv[i + 1]
        if a == "--font-index" and i + 1 < len(argv):
            cli_index = int(argv[i + 1])
    if len(args) != 1:
        print(__doc__)
        return 2
    app_dir = Path(args[0])
    manifest = json.loads((app_dir / "manifest.json").read_text())
    code = (app_dir / "main.lua").read_text(encoding="utf-8")
    literals, _ = lua_string_literals(code)
    needed = glyph_codepoints(literals + manifest.get("strings", []))
    if not needed:
        print(f"{app_dir.name}: no non-ASCII glyphs needed; "
              f"no atlas written")
        return 0
    if "text2" not in manifest.get("features", []):
        print(f"{app_dir.name}: manifest does not declare the "
              f"text2 feature", file=sys.stderr)
        return 1
    size = 16 + len(needed) * 36
    if size > GLYPH_ATLAS_MAX:
        print(f"{app_dir.name}: {len(needed)} glyphs = {size} B "
              f"over the {GLYPH_ATLAS_MAX} B resident cap",
              file=sys.stderr)
        return 1
    font_path, index = find_font(cli_font, cli_index)
    if font_path is None or not font_path.exists():
        print("no CJK font found; pass --font PATH to an OFL "
              "CJK font (e.g. NotoSansCJK-Regular.ttc) or set "
              "MUSE_GLYPH_FONT", file=sys.stderr)
        return 1
    atlas = rasterize(font_path, index, needed)
    out = app_dir / "assets" / "glyphs.mgly"
    out.parent.mkdir(exist_ok=True)
    out.write_bytes(atlas)
    font_sha = hashlib.sha256(font_path.read_bytes()).hexdigest()
    print(f"{app_dir.name}: {len(needed)} glyphs, {len(atlas)} B "
          f"-> {out}")
    print(f"font: {font_path} index {index} sha256 {font_sha}")
    print(f"atlas sha256 {hashlib.sha256(atlas).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
