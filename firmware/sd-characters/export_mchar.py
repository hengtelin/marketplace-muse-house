#!/usr/bin/env python3
"""Export a Rig2 character (C sources) to a .mchar v1 package.

Accepts the current source layout:
  --rig-char    char_<name>.c          (palette, landmarks, prop)
  --rest-shape  chars/<name>/rest_shape.h (REST_W/H/OX/OY, REST_IDX/MSK)
  --cycle-char  char_<name>_cycle.c    (cycle palette, flags, minis,
                                        floor item) — optional
or a contributed folder with that same layout:
  --contrib-dir DIR --name NAME
    -> DIR/char_NAME.c, DIR/chars/NAME/rest_shape.h,
       DIR/char_NAME_cycle.c (used if present)

Defaults export the Sketchy Mapupu sample (id sketchy_sd — the
built-in id sketchy is reserved) to ./sketchy_sd.mchar.

The exporter mirrors the parser's limits and refuses to emit a
package the parser would reject. See mchar.h / README.md for the
format. Data-only: nothing in the package is executable.

SAFETY: this exporter NEVER compiles or executes contributed C.
Extraction is restricted parsing of declarative data only
(palette designated initializers, scalar fields, string grids,
rest arrays, and the prop_ch char->role mapping in its if-chain /
ternary forms). A contributed package is untrusted input; do not
"fix" a parse failure by building or running its code.

Palette remap: when a cycle palette is present the exporter
computes the rig-index -> cycle-index remap exactly as
rig2_select_character() does (first RGB match in the cycle
palette, falling back to the same index when there is no match)
and warns loudly (stderr) when a rig index actually used by the
rest capture or prop lands on a live-overwritten cycle role
(C_G0..C_G3, C_ACC, C_RIM, C_AURA1, C_AURA2, C_SPK -- overwritten
in update_palette()), a scene-overridden role (C_BD/C_BL/C_BH),
or C_BG. --remap-report prints the full 32-entry table to stderr.
Role indices/names are rig.h / cycle_char.h order (C_BG=0 ..
C_WHITE=31).
"""
import argparse
import binascii
import re
import struct
import sys
from pathlib import Path

ROLES = [
    "C_BG", "C_OUT", "C_OUT2", "C_BD", "C_BM", "C_BL", "C_BH", "C_RIM",
    "C_SKIND", "C_SKIN", "C_SKINL", "C_IRIS", "C_IRISB", "C_SHINE",
    "C_BROW", "C_BLUSH", "C_BLUSHD", "C_MOUTH", "C_TONGUE", "C_NOSE",
    "C_LEAF", "C_G0", "C_G1", "C_G2", "C_G3", "C_AURA1", "C_AURA2",
    "C_SPK", "C_ACC", "C_SHADOW", "C_HEART", "C_WHITE",
]
ROLE_IDX = {r: i for i, r in enumerate(ROLES)}

# META milliunit fields in wire order -> rig_char_t field names.
# rest_ox/rest_oy come from rest_shape.h (REST_OX/REST_OY).
META_FIELDS = [
    "rest_ox", "rest_oy", "floor_y",
    "piv_ground_x", "piv_ground_y", "piv_pelvis_x", "piv_pelvis_y",
    "piv_chest_x", "piv_chest_y", "piv_neck_x", "piv_neck_y",
    "piv_shl_x", "piv_shl_y", "piv_shr_x", "piv_shr_y",
    "nub_l_x", "nub_l_y", "nub_r_x", "nub_r_y",
    "eye_l_x", "eye_l_y", "eye_r_x", "eye_r_y",
    "mouth_x", "mouth_y",
    "band_head_end", "band_chest_head_end", "band_chest_end",
    "band_pelvis_blend_end", "band_pelvis_end", "band_root_blend_end",
]

# CYCLE sprite alphabet: spr_ch() in firmware-cycle-template/
# muse_pixel_template.c, plus '.' (transparent). Anything else
# falls through spr_ch() to C_BG on device and erases art.
CYCLE_ALPHABET = ".BDEFGHKNOTWY"

# Remap danger roles (indices via ROLE_IDX; names from rig.h /
# cycle_char.h). Live-overwritten in update_palette(); scene-
# overridden in the Mario/Slug scenes; C_BG is background.
LIVE_OVERWRITTEN = ["C_G0", "C_G1", "C_G2", "C_G3", "C_ACC",
                    "C_RIM", "C_AURA1", "C_AURA2", "C_SPK"]
SCENE_OVERRIDDEN = ["C_BD", "C_BL", "C_BH"]

SEC_META, SEC_RIG_PAL, SEC_CYCLE_PAL = 1, 2, 3
SEC_IDX, SEC_MSK, SEC_PROP, SEC_CYCLE = 4, 5, 6, 7
FRAMES = {"custom": 0, "chubby": 1, "girl_ana": 2}


class ExportError(Exception):
    pass


def strip_comments(src: str) -> str:
    """Remove /* */ and // comments, preserving string/char literals."""
    out, i, n = [], 0, len(src)
    while i < n:
        c = src[i]
        if c in "\"'":
            j = i + 1
            while j < n and src[j] != c:
                if src[j] == "\\":
                    j += 1
                j += 1
            out.append(src[i:j + 1])
            i = j + 1
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            if j < 0:
                raise ExportError("unterminated /* comment")
            out.append(" ")
            i = j + 2
        elif src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def read_src(path: Path) -> str:
    return strip_comments(path.read_text(encoding="utf-8"))


def parse_palette(src: str, what: str) -> list:
    """32 RGB888 values from the first `.palette = { ... }` block.
    Roles not listed default to 0 (cycle palettes omit the glow
    ramp etc.); a warning names them."""
    m = re.search(r"\.palette\s*=\s*\{", src)
    if not m:
        raise ExportError(f"{what}: no .palette block")
    depth, i = 1, m.end()
    while i < len(src) and depth:
        depth += {"{": 1, "}": -1}.get(src[i], 0)
        i += 1
    block = src[m.end():i - 1]
    pal = [0] * 32
    seen = set()
    for role, val in re.findall(r"\[(C_\w+)\]\s*=\s*(0[xX][0-9a-fA-F]+|\d+)", block):
        if role not in ROLE_IDX:
            raise ExportError(f"{what}: unknown palette role {role}")
        if role in seen:
            raise ExportError(f"{what}: duplicate palette role {role}")
        seen.add(role)
        v = int(val, 0)
        if v >> 24:
            raise ExportError(f"{what}: {role}={val} is not RGB888")
        pal[ROLE_IDX[role]] = v
    missing = [r for r in ROLES if r not in seen]
    if missing:
        print(f"warning: {what} palette omits {', '.join(missing)}; "
              f"exporting as 0", file=sys.stderr)
    if pal[0] != 0:
        raise ExportError(f"{what}: C_BG must be 0")
    return pal


def parse_scalar(src: str, field: str, what: str) -> float:
    m = re.search(rf"\.{field}\s*=\s*(-?\d+(?:\.\d+)?)f?\b", src)
    if not m:
        raise ExportError(f"{what}: missing .{field}")
    return float(m.group(1))


def parse_int_field(src: str, field: str, what: str) -> int:
    m = re.search(rf"\.{field}\s*=\s*(-?\d+)\b", src)
    if not m:
        raise ExportError(f"{what}: missing .{field}")
    return int(m.group(1))


def parse_bool_field(src: str, field: str, what: str, default=None) -> bool:
    m = re.search(rf"\.{field}\s*=\s*(true|false)\b", src)
    if not m:
        if default is not None:
            return default
        raise ExportError(f"{what}: missing .{field}")
    return m.group(1) == "true"


def parse_string_array(src: str, name: str, what: str) -> list:
    m = re.search(rf"\b{name}\s*\[\s*\]\s*=\s*\{{(.*?)\}};", src, re.S)
    if not m:
        raise ExportError(f"{what}: string array {name} not found")
    rows = re.findall(r'"([^"]*)"', m.group(1))
    if not rows:
        raise ExportError(f"{what}: string array {name} is empty")
    return rows


def parse_prop(src: str, what: str) -> bytes:
    """14x6 prop template -> 84 palette indices (255 = empty),
    resolving the prop_ch() char->role mapping."""
    rows = parse_string_array(src, "PROP_ROWS", what)
    if len(rows) != 6 or any(len(r) != 14 for r in rows):
        raise ExportError(f"{what}: PROP_ROWS must be 6 rows of 14 chars, "
                          f"got {[len(r) for r in rows]}")
    mapping = {}
    # if (c == 'X') return (uint8_t)C_ROLE;
    for ch, role in re.findall(
            r"c\s*==\s*'(.)'\s*\)\s*return\s*(?:\(uint8_t\))?\s*(C_\w+)", src):
        mapping[ch] = ROLE_IDX[role]
    # ternary form: return c == 'X' ? (uint8_t)C_A : (uint8_t)C_B;
    default = None
    m = re.search(r"c\s*==\s*'(.)'\s*\?\s*(?:\(uint8_t\))?\s*(C_\w+)\s*:"
                  r"\s*(?:\(uint8_t\))?\s*(C_\w+)", src)
    if m:
        mapping[m.group(1)] = ROLE_IDX[m.group(2)]
        default = ROLE_IDX[m.group(3)]
    if default is None:
        # last bare `return (uint8_t)C_ROLE;` in prop_ch is the default
        fn = re.search(r"prop_ch\s*\(char c\)\s*\{(.*?)\n\}", src, re.S)
        if fn:
            rets = re.findall(r"return\s*(?:\(uint8_t\))?\s*(C_\w+)\s*;",
                              fn.group(1))
            if rets:
                default = ROLE_IDX[rets[-1]]
    if default is None:
        raise ExportError(f"{what}: cannot determine prop_ch default role")
    out = bytearray()
    for row in rows:
        for ch in row:
            out.append(255 if ch == "." else mapping.get(ch, default))
    return bytes(out)


def parse_rest_shape(path: Path):
    src = read_src(path)
    def define(name, cast):
        m = re.search(rf"#define\s+{name}\s+(-?[\d.]+)f?\b", src)
        if not m:
            raise ExportError(f"{path}: missing #define {name}")
        return cast(float(m.group(1))) if cast is int else float(m.group(1))
    w, h = define("REST_W", int), define("REST_H", int)
    ox, oy = define("REST_OX", float), define("REST_OY", float)
    arrays = {}
    for name in ("REST_IDX", "REST_MSK"):
        m = re.search(rf"\b{name}\s*\[[^\]]*\]\s*=\s*\{{([^}}]*)\}}", src)
        if not m:
            raise ExportError(f"{path}: array {name} not found")
        vals = [int(t) for t in re.findall(r"-?\d+", m.group(1))]
        if len(vals) != w * h:
            raise ExportError(f"{path}: {name} has {len(vals)} values, "
                              f"expected {w * h}")
        if any(v < 0 or v > 255 for v in vals):
            raise ExportError(f"{path}: {name} value out of byte range")
        arrays[name] = bytes(vals)
    return w, h, ox, oy, arrays["REST_IDX"], arrays["REST_MSK"]


def parse_cycle(path: Path):
    src = read_src(path)
    pal = parse_palette(src, str(path))
    m = re.search(r"\.head\s*=\s*(HEAD_EARS|HEAD_BOB)\b", src)
    if not m:
        raise ExportError(f"{path}: missing .head")
    head_style = 0 if m.group(1) == "HEAD_EARS" else 1
    flags = 0
    for bit, field in enumerate(
            ["badge", "sprout", "nose", "afro", "hat_skip_ear", "scene_flat"]):
        if parse_bool_field(src, field, str(path)):
            flags |= 1 << bit
    kinds = [parse_bool_field(src, f"floor_item_is_{k}", str(path),
                              default=False)
             for k in ("flower", "honey", "marker")]
    if sum(kinds) > 1:
        raise ExportError(f"{path}: multiple floor_item_is_* set")
    floor_kind = kinds.index(True) + 1 if any(kinds) else 0

    def grid(name, rows, cols):
        r = parse_string_array(src, name, str(path))
        if len(r) != rows or any(len(x) != cols for x in r):
            raise ExportError(f"{path}: {name} must be {rows}x{cols}, "
                              f"got {[len(x) for x in r]}")
        data = "".join(r).encode("ascii")
        bad = sorted({chr(b) for b in data
                      if chr(b) not in CYCLE_ALPHABET})
        if bad:
            raise ExportError(
                f"{path}: {name} has bytes outside the spr_ch "
                f"alphabet {CYCLE_ALPHABET!r}: {''.join(bad)!r}")
        return data

    mini_a = grid("MINI_A", 14, 12)
    mini_b = grid("MINI_B", 14, 12)
    m = re.search(r"\.floor_item\s*=\s*(\w+)", src)
    if not m:
        raise ExportError(f"{path}: missing .floor_item")
    floor_item = grid(m.group(1), 4, 9)
    return pal, head_style, flags, floor_kind, mini_a + mini_b + floor_item


def rle_encode(data: bytes) -> bytes:
    out = bytearray()
    i, n = 0, len(data)

    def run_len(j):
        k = j + 1
        while k < n and data[k] == data[j] and k - j < 130:
            k += 1
        return k - j

    while i < n:
        if run_len(i) >= 3:
            r = run_len(i)
            out.append(128 + r - 3)
            out.append(data[i])
            i += r
        else:
            start = i
            while i < n and i - start < 128 and run_len(i) < 3:
                i += 1
            out.append(i - start - 1)
            out += data[start:i]
    return bytes(out)


def section(stype: int, payload: bytes) -> bytes:
    return struct.pack("<HI", stype, len(payload)) + payload


def palette_remap(rig_pal, cycle_pal):
    """rig index -> cycle index, as rig2_select_character()
    computes it: first cycle-palette entry with identical RGB;
    no match falls back to the same index. Returns a list of
    (rig_idx, cycle_idx, matched) for all 32 indices."""
    out = []
    for c in range(32):
        m = next((d for d in range(32) if cycle_pal[d] == rig_pal[c]),
                 None)
        out.append((c, m if m is not None else c, m is not None))
    return out


def remap_warnings(remap, rig_pal, used):
    """Loud warnings for used rig indices landing on dangerous
    cycle roles. `used` = rig indices present in the rest
    capture or prop (C_BG excluded by the caller: 0->0 is the
    identity background, not a landing). Unused palette entries
    are in the table but never warn -- Sketchy's hand-crafted
    cycle palette is clean precisely for its used indices."""
    live = {ROLE_IDX[r] for r in LIVE_OVERWRITTEN}
    scene = {ROLE_IDX[r] for r in SCENE_OVERRIDDEN}
    warnings = []
    for c, d, matched in remap:
        if c not in used:
            continue
        if d in live:
            kind = "live-overwritten in update_palette()"
        elif d in scene:
            kind = "scene-overridden (Mario/Slug scenes)"
        elif d == ROLE_IDX["C_BG"]:
            kind = "C_BG (background; pixels would vanish)"
        else:
            continue
        how = "first RGB match" if matched else \
            "NO RGB match, same-index fallback"
        warnings.append(
            f"WARNING REMAP: rig {ROLES[c]} ({c}, #{rig_pal[c]:06x}) "
            f"-> cycle {ROLES[d]} ({d}) [{kind}; {how}] -- used by "
            f"rest capture/prop, colour will not stay fixed")
    return warnings


def format_remap_report(remap, rig_pal, cycle_pal, used):
    lines = ["palette remap (rig -> cycle, first RGB match; "
             "* = used by rest/prop):"]
    for c, d, matched in remap:
        lines.append(
            f"  {'*' if c in used else ' '} {c:2} {ROLES[c]:9} "
            f"#{rig_pal[c]:06x} -> {d:2} {ROLES[d]:9} "
            f"#{cycle_pal[d]:06x} "
            f"{'match' if matched else 'FALLBACK (no RGB match)'}")
    return "\n".join(lines)


def build_package(*, char_id, display, frame, rig_src, rest, cycle,
                  warn_stream=None, remap_report_stream=None) -> bytes:
    w, h, ox, oy, idx, msk = rest
    if not re.fullmatch(r"[a-z0-9_-]{1,31}", char_id):
        raise ExportError(f"bad id {char_id!r} (slug [a-z0-9_-], 1..31)")
    disp = display.encode("utf-8")
    if not (1 <= len(disp) <= 31) or any(b < 0x20 or b == 0x7F for b in disp):
        raise ExportError("display name must be 1..31 bytes, no controls")
    if not (16 <= w <= 192 and 16 <= h <= 160 and w * h <= 24576):
        raise ExportError(f"rest dims {w}x{h} outside limits")
    if ox < 0 or oy < 0 or ox + w > 256 or oy + h > 160:
        raise ExportError(f"rest bbox ({ox},{oy}) {w}x{h} outside 256x160")
    for j, (a, b) in enumerate(zip(idx, msk)):
        if a >= 32 or b > 5 or (b and not a):
            raise ExportError(f"rest pixel {j}: idx={a} mask={b} invalid")
    # Figure minima (parser: MCHAR_ERR_PIXEL). Mask 1=M_BODY, 4=M_FACE.
    n_nonzero = sum(1 for b in msk if b)
    n_body = sum(1 for b in msk if b == 1)
    n_face = sum(1 for b in msk if b == 4)
    if n_nonzero < 500 or n_body < 100 or n_face < 50:
        raise ExportError(
            f"figure minima not met: mask-nonzero={n_nonzero} (>=500), "
            f"M_BODY={n_body} (>=100), M_FACE={n_face} (>=50)")

    rig_pal = parse_palette(rig_src, "rig char")
    m = re.search(r"\.accent\s*=\s*(0[xX][0-9a-fA-F]+|\d+)", rig_src)
    if not m:
        raise ExportError("rig char: missing .accent")
    accent = int(m.group(1), 0)
    if accent >> 24:
        raise ExportError("accent is not RGB888")
    values = {"rest_ox": ox, "rest_oy": oy}
    for f in META_FIELDS[2:]:
        values[f] = parse_scalar(rig_src, f, "rig char")
    big_happy = parse_int_field(rig_src, "big_happy_eyes", "rig char")
    if big_happy not in (0, 1):
        raise ExportError("big_happy_eyes must be 0 or 1")
    prop = parse_prop(rig_src, "rig char")

    if cycle is not None:
        cycle_pal, head_style, cycle_flags, floor_kind, cycle_data = cycle
        bad = sorted({chr(b) for b in cycle_data
                      if chr(b) not in CYCLE_ALPHABET})
        if bad:
            raise ExportError(
                f"cycle sprites have bytes outside the spr_ch "
                f"alphabet {CYCLE_ALPHABET!r}: {''.join(bad)!r}")
    else:
        cycle_pal = head_style = cycle_flags = floor_kind = cycle_data = None

    # Semantic landmark/band validation on the milliunit values
    # the parser will see (parser: MCHAR_ERR_LANDMARK).
    milli = {f: round(values[f] * 1000) for f in META_FIELDS}
    bands = [milli[f] for f in META_FIELDS if f.startswith("band_")]
    if any(b < 0 or b > 160000 for b in bands) or \
            bands != sorted(bands):
        raise ExportError(f"skin bands not nondecreasing in [0,160]: "
                          f"{[b / 1000 for b in bands]}")
    for hi, lo in [("band_chest_head_end", "band_head_end"),
                   ("band_pelvis_blend_end", "band_chest_end"),
                   ("band_root_blend_end", "band_pelvis_end")]:
        if milli[hi] - milli[lo] < 1000:
            raise ExportError(
                f"blend denominator {hi}-{lo} = "
                f"{(milli[hi] - milli[lo]) / 1000} stage units (< 1)")
    for lft, rgt in [("eye_l_x", "eye_r_x"),
                     ("piv_shl_x", "piv_shr_x"),
                     ("nub_l_x", "nub_r_x")]:
        if not milli[lft] < milli[rgt]:
            raise ExportError(f"landmark order: {lft} !< {rgt}")
    piv_y = [milli[f] for f in ("piv_neck_y", "piv_chest_y",
                                "piv_pelvis_y", "piv_ground_y")]
    if not (piv_y[0] < piv_y[1] < piv_y[2] < piv_y[3]):
        raise ExportError(f"pivot vertical order neck<chest<pelvis<"
                          f"ground violated: {[v / 1000 for v in piv_y]}")
    if not 120000 <= milli["floor_y"] <= 160000:
        raise ExportError("floor_y outside [120,160]")
    if milli["floor_y"] < milli["rest_oy"] + h * 1000 - 8000:
        raise ExportError(
            f"floor_y {milli['floor_y'] / 1000} < rest bottom - 8 "
            f"({(milli['rest_oy'] + h * 1000 - 8000) / 1000})")

    # Palette-remap table + loud warnings (cycle packages only).
    if cycle is not None:
        used = (set(idx) | {b for b in prop if b != 255}) - {0}
        remap = palette_remap(rig_pal, cycle_pal)
        warn_out = warn_stream if warn_stream is not None else sys.stderr
        for wmsg in remap_warnings(remap, rig_pal, used):
            print(wmsg, file=warn_out)
        if remap_report_stream is not None:
            print(format_remap_report(remap, rig_pal, cycle_pal, used),
                  file=remap_report_stream)

    meta = struct.pack("<I", accent)
    meta += b"".join(struct.pack("<i", milli[f]) for f in META_FIELDS)
    meta += struct.pack("<BBHB3x", big_happy, head_style or 0,
                        cycle_flags or 0, floor_kind or 0)
    assert len(meta) == 136, len(meta)

    body = char_id.encode("ascii") + disp
    body += section(SEC_META, meta)
    body += section(SEC_RIG_PAL, struct.pack("<32I", *rig_pal))
    if cycle is not None:
        body += section(SEC_CYCLE_PAL, struct.pack("<32I", *cycle_pal))
    body += section(SEC_IDX, rle_encode(idx))
    body += section(SEC_MSK, rle_encode(msk))
    body += section(SEC_PROP, prop)
    if cycle is not None:
        body += section(SEC_CYCLE, cycle_data)

    total = 64 + len(body)
    if total > 65536:
        raise ExportError(f"package would be {total} bytes (> 65536)")
    header = bytearray(64)
    header[0:8] = b"MCHAR1\0\0"
    struct.pack_into("<HHII", header, 8, 1, 64, total,
                     1 if cycle is not None else 0)
    header[20] = frame
    header[21] = 32
    struct.pack_into("<HHBB", header, 22, w, h, len(disp), len(char_id))
    pkg = bytes(header) + body
    crc = binascii.crc32(pkg) & 0xFFFFFFFF  # crc field still zero here
    pkg = pkg[:56] + struct.pack("<I", crc) + pkg[60:]
    return pkg


def main(argv=None):
    here = Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--rig-char", type=Path,
                    default=here / "../../engine/char_sketchy.c")
    ap.add_argument("--rest-shape", type=Path,
                    default=here / "../../engine/chars/sketchy/rest_shape.h")
    ap.add_argument("--cycle-char", type=Path,
                    default=here / "../../cycle/char_sketchy_cycle.c",
                    help="cycle source; pass '' / --no-cycle to omit")
    ap.add_argument("--no-cycle", action="store_true")
    ap.add_argument("--remap-report", action="store_true",
                    help="print the full rig->cycle palette remap "
                         "table to stderr (dangerous-landing "
                         "warnings are always printed)")
    ap.add_argument("--contrib-dir", type=Path,
                    help="contributed folder with char_<name>.c, "
                         "chars/<name>/rest_shape.h, char_<name>_cycle.c")
    ap.add_argument("--name", help="character name for --contrib-dir")
    ap.add_argument("--id", default="sketchy_sd")
    ap.add_argument("--display", default="Sketchy Mapupu (SD)")
    ap.add_argument("--frame", default="chubby",
                    choices=list(FRAMES) + ["0", "1", "2"])
    ap.add_argument("--out", type=Path, default=here / "sketchy_sd.mchar")
    args = ap.parse_args(argv)

    rig_char, rest_shape, cycle_char = args.rig_char, args.rest_shape, args.cycle_char
    if args.contrib_dir:
        if not args.name:
            ap.error("--contrib-dir requires --name")
        rig_char = args.contrib_dir / f"char_{args.name}.c"
        rest_shape = args.contrib_dir / "chars" / args.name / "rest_shape.h"
        cyc = args.contrib_dir / f"char_{args.name}_cycle.c"
        cycle_char = cyc if cyc.exists() else None
    if args.no_cycle:
        cycle_char = None

    try:
        rig_src = read_src(rig_char)
        rest = parse_rest_shape(rest_shape)
        cycle = parse_cycle(cycle_char) if cycle_char else None
        frame = FRAMES.get(args.frame, None)
        if frame is None:
            frame = int(args.frame)
        pkg = build_package(
            char_id=args.id, display=args.display, frame=frame,
            rig_src=rig_src, rest=rest, cycle=cycle,
            remap_report_stream=sys.stderr if args.remap_report else None)
    except (ExportError, OSError) as e:
        print(f"export_mchar: {e}", file=sys.stderr)
        return 1
    args.out.write_bytes(pkg)
    print(f"wrote {args.out} ({len(pkg)} bytes, id={args.id!r}, "
          f"display={args.display!r}, frame={frame}, "
          f"cycle={'yes' if cycle else 'no'})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
