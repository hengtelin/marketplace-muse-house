#!/usr/bin/env python3
"""Validate Lua apps in apps/<id>/ and (re)generate apps/catalog.json.

This is the PR gate for the repo apps/ folder: an app that fails here
never reaches the catalog the gadget downloads from. It is a lint, not
a proof -- the real gate is human review of the readable Lua source
(see ../README.md and ../../docs/design/lua-apps.md). The firmware
sandbox (no io/os/package/debug libraries loaded at all, host table
whitelist) is what enforces these rules on device.

Rules (host_api 1 and 2 phases 1-4 plus the beta.28 avatar
action pack; no permissions exist yet):
  - folder name == manifest id (lowercase [a-z0-9-], <= 32 chars),
    entry is main.lua, host_api is 1 or 2 (the minimum API the app
    needs; v1 apps run unchanged on v2 firmware), version is X.Y.Z
  - permissions must be [] (neither v1 nor v2 has a network / file /
    settings / send-to-Muse host API, so there is nothing to grant)
  - v2-only calls (host.touch / host.tap / host.clock /
    host.text2 / host.text_width / host.sprite /
    host.sprite_size / host.avatar / host.avatar_list /
    host.avatar_actions) in a host_api 1 manifest are
    rejected: declare host_api 2 instead of
    guarding with `if host.touch` (the beta.23 host.swipe guard is
    frozen history, not a pattern to repeat). Old firmware then
    refuses a v2 app plainly instead of half-running it.
  - optional features[] must declare a superset of the features the
    code actually uses (touch/tap -> "touch", clock -> "clock",
    text2/text_width -> "text2", sprite/sprite_size ->
    "sprites", avatar/avatar_list/avatar_actions ->
    "avatar"). Declaring a known feature without calling
    it is a warning. Warnings do
    not fail validation and are not written to the catalog.
  - exactly manifest.json + main.lua + assets/: the optional
    phase-2 assets/glyphs.mgly plus flat sprite files
    assets/<name>.mspr (phase 3). No other files, no nested
    directories, no PNGs in the app folder (author PNGs live
    outside it; convert with apps/tools/make_sprite.py).
  - sprites (beta.26): manifest "assets" declares the sprite
    ids ([a-z0-9_-]{1,24}, <=24, no duplicates; ids are never
    paths) and must match the .mspr files exactly -- declared
    but missing, or present but undeclared, is an error. The
    "sprites" feature and a non-empty "assets" list require
    each other. Each .mspr must parse (palette <=64 RGB565,
    frame <=128x128, <=16 frames, RLE rows, 1-bit alpha);
    total assets (glyphs + sprites) <=512 KiB per app.
    Literal host.sprite("name", ...) / host.sprite_size("name")
    names must be declared; a dynamic name cannot be checked
    here and warns (the firmware still only resolves declared
    ids).
  - avatar (beta.27, action pack beta.28): manifest
    "avatar_cast" optionally declares who may appear (<=4 ids: "player", a built-in id
    mapupu/girl/ana/sketchy, or an SD character id
    [a-z0-9_-]{1,31}; no duplicates; non-empty only with the
    "avatar" feature). The cast is validated at app open on
    device and a missing cast character refuses the open
    plainly, so a catalog sample must cast player + built-ins
    only -- never assume a user's SD characters. Without a
    cast, who resolves per call (avatar_list-driven villagers)
    and validation warns. Literal host.avatar("who", ...,
    "action") calls are checked: action must be in the
    22-action whitelist (beta.27 idle/tiptoe/walk/wave/cheer/
    paw/point/sidehop/dance/sleep plus beta.28 water/pick/
    plant/shake/bonk/throw/stir/cast/fish/sit/carry/talk --
    additive under host_api 2, same "avatar" feature, no
    host_api 3; still no lie-down and no leg articulation, so
    sleep is a droop and sit is faked), and a literal who must
    be in the declared cast. The optional 9th prop argument
    is literal-checked too: a core catalog name (can/hammer/
    rod/bucket/spoon/seed/crop/item), "" for empty paws, or
    "sprite:<name>" naming a declared manifest asset (which
    also needs the "sprites" feature); anything else is an
    error, a dynamic prop warns. Firmware <=beta.27 has no
    host.avatar_actions and returns nil,"bad action" (drawing
    nothing) for a beta.28 action, so a literal beta.28 action
    with no host.avatar_actions reference in the source warns:
    guard once and fall back (e.g. water -> paw) or the player
    is invisible on old firmware. Dynamic who/action warns
    (the firmware still returns nil + err for a bad one).
    The Store
    row for an avatar app carries the "uses your characters"
    chip: avatar_list exposes built-in + SD id/name/kind.
  - glyph coverage (beta.25): every non-ASCII codepoint in a
    main.lua string literal or the manifest "strings" list
    (extra text composed at runtime) must be in the app's
    glyph atlas; a missing glyph is an error here, not a '?'
    on device. Generate/refresh the atlas with
    apps/tools/make_glyphs.py apps/<id>. Atlas format v1:
    16-byte "MGLY" header + sorted {u32 codepoint, 32-byte
    16x16 1bpp bitmap} entries, <= 64 KiB resident cap.
    Non-ASCII text with no "text2" feature declared is an
    error (host.text would draw '?').
  - main.lua <= 256 KiB, plain-text source (never bytecode)
  - no forbidden globals: io, os, package, debug, load, loadstring,
    loadfile, require, dofile, _G, getfenv, setfenv, getmetatable,
    setmetatable, rawget, rawset
  - only host.* calls from the whitelist for the declared host_api,
    and no dynamic host[...] indexing (which would dodge the scan)

Catalog: catalog_version 2. Each entry carries host_api, features,
and files: [{path, size, sha256}] for manifest.json + main.lua
(+ every asset file when present),
plus the v1 size/sha256 fields (of main.lua) so an old Store's
list rendering does not break on a v2 catalog.

Usage:
  python3 apps/tools/validate_apps.py           # validate + write catalog
  python3 apps/tools/validate_apps.py --check   # validate; fail if the
                                                # committed catalog is stale
"""
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_sprite import parse_mspr  # noqa: E402

APPS = Path(__file__).resolve().parent.parent
CATALOG = APPS / "catalog.json"
RESERVED = {"tools"}  # non-app directories under apps/
MAX_CODE = 256 * 1024
FORBIDDEN = ["io", "os", "package", "debug", "load", "loadstring",
             "loadfile", "require", "dofile", "_G", "getfenv", "setfenv",
             "getmetatable", "setmetatable", "rawget", "rawset"]
HOST_V1 = {"clear", "rect", "circle", "line", "text", "buttons",
           "swipe", "tone", "kv_get", "kv_set", "rand", "now_ms",
           "now", "width", "height"}
# host_api 2 phase 1: touch + clock. Phase 2 (beta.25): text2.
# Phase 3 (beta.26): sprites. Phase 4 (beta.27): avatar.
# Beta.28 avatar action pack adds avatar_actions (additive,
# same host_api 2 / "avatar" feature; whitelist is 25 names).
HOST_V2_ONLY = {"touch", "tap", "clock", "text2", "text_width",
                "sprite", "sprite_size", "avatar", "avatar_list",
                "avatar_actions", "avatar_current", "muse_trigger",
                "muse_result", "state_report"}
HOST_OK = {1: HOST_V1, 2: HOST_V1 | HOST_V2_ONLY}
# Canonical feature order (also the catalog order).
FEATURES = ["touch", "clock", "text2", "sprites", "avatar",
            "muse_trigger", "state_report"]
FEATURE_OF_CALL = {"touch": "touch", "tap": "touch", "clock": "clock",
                   "text2": "text2", "text_width": "text2",
                   "sprite": "sprites", "sprite_size": "sprites",
                   "avatar": "avatar", "avatar_list": "avatar",
                   "avatar_actions": "avatar", "avatar_current": "avatar",
                   "muse_trigger": "muse_trigger",
                   "muse_result": "muse_trigger",
                   "state_report": "state_report"}
AVATAR_ACTIONS_BETA28 = {"water", "pick", "plant", "shake",
                         "bonk", "throw", "stir", "cast",
                         "fish", "sit", "carry", "talk"}
AVATAR_ACTIONS = {"idle", "tiptoe", "walk", "wave", "cheer",
                  "paw", "point", "sidehop", "dance",
                  "sleep", "eat", "drink", "give"} | AVATAR_ACTIONS_BETA28
# Core prop catalog for host.avatar's 9th argument (fixed
# colours); "" = empty paws, "sprite:<name>" = app sprite.
AVATAR_PROPS = {"can", "hammer", "rod", "bucket", "spoon",
                "seed", "crop", "item", "snack", "drink", "cup"}
AVATAR_BUILTINS = {"player", "mapupu", "girl", "ana", "sketchy"}
AVATAR_CAST_MAX = 4          # player + up to 3 villagers
AVATAR_ID_RE = re.compile(r"^[a-z0-9_-]{1,31}$")
GLYPH_PATH = "assets/glyphs.mgly"
GLYPH_ATLAS_MAX = 64 * 1024  # resident cap, PSRAM (firmware)
ASSETS_TOTAL_MAX = 512 * 1024  # glyphs + sprites on SD, per app
SPRITES_MAX = 24             # declared sprite ids per app
ASSET_ID_RE = re.compile(r"^[a-z0-9_-]{1,24}$")
MANIFEST_MAX = 4096          # firmware manifest cap, bytes
ID_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,31}$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")


def _no_duplicate_keys(pairs):
    obj = {}
    for k, v in pairs:
        if k in obj:
            raise ValueError(f"duplicate key {k!r}")
        obj[k] = v
    return obj



_LUA_ESCAPES = {"a": 7, "b": 8, "f": 12, "n": 10, "r": 13, "t": 9,
                "v": 11, "\\": 92, '"': 34, "'": 39}


def _long_bracket(text, i):
    """If text[i:] opens a Lua long bracket [=*[ , return
    (level, content_start); else None."""
    if i >= len(text) or text[i] != "[":
        return None
    j = i + 1
    while j < len(text) and text[j] == "=":
        j += 1
    if j < len(text) and text[j] == "[":
        return j - i - 1, j + 1
    return None


def lua_string_literals(text):
    """Scan Lua source: return (literal_strings, stripped_source).

    literal_strings are the decoded contents of every short and
    long string literal (escapes resolved, including \\u{...},
    \\xXX and \\ddd byte escapes, so a glyph spelled any way is
    found). stripped_source has comments and string contents
    removed (strings become ""), so the forbidden-global and
    host.* scans cannot false-positive on words inside them --
    and a host.* call hidden in a comment does not count as
    used. Unterminated strings/comments run to end of file;
    the firmware's Lua loader is the syntax gate, this scan
    only needs the glyph set and the call set.
    """
    literals = []
    out = []
    i, n = 0, len(text)
    while i < n:
        if text.startswith("--", i):
            lb = _long_bracket(text, i + 2)
            if lb:  # long comment
                level, start = lb
                end = text.find("]" + "=" * level + "]", start)
                i = n if end < 0 else end + level + 2
            else:   # line comment
                end = text.find("\n", i)
                i = n if end < 0 else end
            out.append(" ")
        elif text[i] in "\"'":
            quote = text[i]
            i += 1
            buf = bytearray()
            while i < n and text[i] != quote:
                c = text[i]
                if c == "\n":
                    break  # unterminated; loader will refuse it
                if c != "\\":
                    buf += c.encode("utf-8")
                    i += 1
                    continue
                i += 1
                if i >= n:
                    break
                e = text[i]
                i += 1
                if e in _LUA_ESCAPES:
                    buf.append(_LUA_ESCAPES[e])
                elif e == "\n":
                    buf.append(10)
                elif e == "x":
                    try:
                        buf.append(int(text[i:i + 2], 16))
                        i += 2
                    except ValueError:
                        buf += b"x"
                elif e == "u" and i < n and text[i] == "{":
                    end = text.find("}", i)
                    try:
                        cp = int(text[i + 1:end], 16)
                        buf += chr(cp).encode("utf-8")
                    except (ValueError, OverflowError):
                        pass
                    i = n if end < 0 else end + 1
                elif e == "z":
                    while i < n and text[i] in " \t\n\r\v\f":
                        i += 1
                elif e.isdigit():
                    digits = e
                    while (len(digits) < 3 and i < n
                           and text[i].isdigit()):
                        digits += text[i]
                        i += 1
                    buf.append(int(digits) % 256)
                else:
                    buf += e.encode("utf-8")
            i += 1  # closing quote (or past the newline/EOF)
            literals.append(bytes(buf).decode("utf-8",
                                              errors="replace"))
            out.append('""')
        else:
            lb = _long_bracket(text, i)
            if lb:
                level, start = lb
                if start < n and text[start] == "\n":
                    start += 1  # Lua skips the first newline
                end = text.find("]" + "=" * level + "]", start)
                if end < 0:
                    literals.append(text[start:])
                    i = n
                else:
                    literals.append(text[start:end])
                    i = end + level + 2
                out.append('""')
            else:
                out.append(text[i])
                i += 1
    return literals, "".join(out)


def glyph_codepoints(strings):
    """Non-ASCII codepoints a set of strings needs glyphs for."""
    return {ord(c) for s in strings for c in s if ord(c) >= 0x80}


def sprite_literal_names(text):
    """(literal_names, has_dynamic) for host.sprite[_size] calls.

    Scans the original source (comments skipped, strings kept)
    so host.sprite("house", ...) yields "house"; a call whose
    first argument is not a plain string literal sets
    has_dynamic. Escaped spellings do not match the id pattern
    and count as dynamic -- authors write plain ids."""
    names = set()
    dynamic = False
    # Blank comments (long + line) but keep string contents.
    cleaned = []
    i, n = 0, len(text)
    while i < n:
        if text.startswith("--", i):
            lb = _long_bracket(text, i + 2)
            if lb:
                level, start = lb
                end = text.find("]" + "=" * level + "]", start)
                i = n if end < 0 else end + level + 2
            else:
                end = text.find("\n", i)
                i = n if end < 0 else end
            cleaned.append(" ")
        elif text[i] in "\"'":
            quote = text[i]
            j = i + 1
            while j < n and text[j] != quote and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            cleaned.append(text[i:j + 1])
            i = j + 1
        else:
            lb = _long_bracket(text, i)
            if lb:
                level, start = lb
                end = text.find("]" + "=" * level + "]", start)
                stop = n if end < 0 else end + level + 2
                cleaned.append(text[i:stop])
                i = stop
            else:
                cleaned.append(text[i])
                i += 1
    src = "".join(cleaned)
    for m in re.finditer(r"host\.(?:sprite_size|sprite)\s*\(\s*"
                         r"(?:\"([a-z0-9_-]{1,24})\"|'([a-z0-9_-]{1,24})')?",
                         src):
        name = m.group(1) or m.group(2)
        if name:
            names.add(name)
        else:
            dynamic = True
    return names, dynamic


def _split_lua_args(src, start):
    """Split a Lua call argument list starting just after '('.

    Returns (args, end_index) with args as raw source strings,
    splitting on top-level commas (strings and nested brackets
    respected), or (None, start) when unbalanced."""
    args, depth, i, n = [], 0, start, len(src)
    arg_start = i
    while i < n:
        c = src[i]
        if c in "\"'":
            i += 1
            while i < n and src[i] != c and src[i] != "\n":
                i += 2 if src[i] == "\\" else 1
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                if c != ")":
                    return None, start
                args.append(src[arg_start:i])
                return args, i + 1
            depth -= 1
        elif c == "," and depth == 0:
            args.append(src[arg_start:i])
            arg_start = i + 1
        i += 1
    return None, start


def _literal_str(arg):
    """Plain string-literal argument value, or None if dynamic.
    Escaped spellings count as dynamic (authors write plain ids)."""
    m = re.fullmatch(r"""\s*(?:"([a-z0-9_-]+)"|'([a-z0-9_-]+)')\s*""",
                     arg or "")
    return (m.group(1) or m.group(2)) if m else None


def _literal_prop(arg):
    """(value, dynamic) for host.avatar's 9th prop argument.

    value is the literal string (core name, "" or
    "sprite:<name>"), or None when the argument is absent /
    literal nil (action default prop). dynamic is True when a
    non-literal expression is passed (cannot be checked here).
    Escaped spellings count as dynamic, as elsewhere."""
    if arg is None or arg.strip() == "nil":
        return None, False
    m = re.fullmatch(
        r"""\s*(?:"([a-z0-9_:\-]*)"|'([a-z0-9_:\-]*)')\s*""",
        arg)
    if m:
        return (m.group(1) if m.group(1) is not None
                else m.group(2)), False
    return None, True


def avatar_literal_calls(text):
    """[(who, action, prop, prop_dynamic)] for host.avatar
    calls; who/action/prop are the literal string or None when
    dynamic (prop also None when absent/nil: action default).
    Comments are blanked first (same cleaning as
    sprite_literal_names)."""
    cleaned = []
    i, n = 0, len(text)
    while i < n:
        if text.startswith("--", i):
            lb = _long_bracket(text, i + 2)
            if lb:
                level, start = lb
                end = text.find("]" + "=" * level + "]", start)
                i = n if end < 0 else end + level + 2
            else:
                end = text.find("\n", i)
                i = n if end < 0 else end
            cleaned.append(" ")
        elif text[i] in "\"'":
            quote = text[i]
            j = i + 1
            while j < n and text[j] != quote and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            cleaned.append(text[i:j + 1])
            i = j + 1
        else:
            lb = _long_bracket(text, i)
            if lb:
                level, start = lb
                end = text.find("]" + "=" * level + "]", start)
                stop = n if end < 0 else end + level + 2
                cleaned.append(text[i:stop])
                i = stop
            else:
                cleaned.append(text[i])
                i += 1
    src = "".join(cleaned)
    calls = []
    for m in re.finditer(r"host\.avatar\s*\(", src):
        args, _ = _split_lua_args(src, m.end())
        if not args:
            calls.append((None, None, None, False))
            continue
        who = _literal_str(args[0]) if len(args) >= 1 else None
        action = _literal_str(args[4]) if len(args) >= 5 else None
        prop, prop_dynamic = _literal_prop(
            args[8] if len(args) >= 9 else None)
        calls.append((who, action, prop, prop_dynamic))
    return calls


def parse_glyph_atlas(data):
    """Validate assets/glyphs.mgly format v1 (the firmware rules
    in muse_lua_glyph_atlas_valid). Return (codepoints, error):
    exactly one is meaningful."""
    if len(data) < 16 or len(data) > GLYPH_ATLAS_MAX:
        return None, (f"glyph atlas {len(data)} B outside "
                      f"16..{GLYPH_ATLAS_MAX} B cap")
    if data[:4] != b"MGLY" or data[4] != 1 or data[5] != 16 \
            or data[6] != 16 or data[7] != 0:
        return None, "glyph atlas header is not MGLY v1 16x16"
    count = struct.unpack_from("<H", data, 8)[0]
    if data[10:16] != b"\0" * 6:
        return None, "glyph atlas reserved header bytes nonzero"
    if len(data) != 16 + count * 36:
        return None, (f"glyph atlas size {len(data)} != "
                      f"16 + {count} glyphs * 36")
    cps = []
    for k in range(count):
        cp = struct.unpack_from("<I", data, 16 + k * 36)[0]
        if cp < 0x80 or cp > 0x10FFFF or 0xD800 <= cp <= 0xDFFF:
            return None, f"glyph atlas codepoint U+{cp:04X} invalid"
        if cps and cp <= cps[-1]:
            return None, "glyph atlas codepoints not strictly sorted"
        cps.append(cp)
    return set(cps), None


def check(app_dir: Path) -> dict:
    errors = []
    warnings = []
    rel_files = sorted(
        str(p.relative_to(app_dir))
        for p in app_dir.rglob("*") if p.is_file())
    rel_dirs = sorted(
        str(p.relative_to(app_dir))
        for p in app_dir.rglob("*") if p.is_dir())
    if rel_dirs not in ([], ["assets"]):
        errors.append(f"app dir may contain only an assets/ "
                      f"directory (flat, no nesting), found "
                      f"directories {rel_dirs}")
    sprite_files = {}  # id -> bytes, assets/<id>.mspr
    for rel in rel_files:
        m = re.fullmatch(r"assets/([a-z0-9_-]{1,24})\.mspr", rel)
        if m:
            sprite_files[m.group(1)] = (app_dir / rel).read_bytes()
    allowed = {"main.lua", "manifest.json", GLYPH_PATH} | {
        f"assets/{name}.mspr" for name in sprite_files}
    if not {"main.lua", "manifest.json"} <= set(rel_files) or \
            not set(rel_files) <= allowed:
        errors.append(f"app dir must contain exactly main.lua + "
                      f"manifest.json + assets/ ({GLYPH_PATH} and/or "
                      f"flat assets/<name>.mspr), found {rel_files}")
    glyph_path = app_dir / "assets" / "glyphs.mgly"
    glyph_bytes = glyph_path.read_bytes() if glyph_path.exists() \
        else None
    manifest_path = app_dir / "manifest.json"
    if not manifest_path.exists():
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors + ["missing manifest.json"]}
    manifest_bytes = manifest_path.read_bytes()
    if len(manifest_bytes) > MANIFEST_MAX:
        errors.append(f"manifest.json {len(manifest_bytes)} B > "
                      f"{MANIFEST_MAX} B firmware cap")
    try:
        m = json.loads(manifest_bytes,
                       object_pairs_hook=_no_duplicate_keys)
    except (json.JSONDecodeError, ValueError) as e:
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors + [f"manifest.json: {e}"]}
    if not isinstance(m, dict):
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors + ["manifest.json must be a JSON object"]}
    if m.get("id") != app_dir.name:
        errors.append(f"id {m.get('id')!r} != folder {app_dir.name!r}")
    if not ID_RE.match(app_dir.name):
        errors.append("id must be lowercase [a-z0-9-], <= 32 chars")
    host_api = m.get("host_api")
    if isinstance(host_api, bool) or host_api not in (1, 2):
        errors.append("host_api must be 1 or 2")
        host_api = 1  # scan against the v1 whitelist for other errors
    if m.get("entry") != "main.lua":
        errors.append("entry must be main.lua")
    if m.get("permissions") != []:
        errors.append("apps must declare no permissions "
                      "(host_api 1 and 2 grant none)")
    declared = m.get("features", [])
    if (not isinstance(declared, list)
            or any(not isinstance(f, str) for f in declared)):
        errors.append("features must be a list of strings")
        declared = []
    else:
        if len(set(declared)) != len(declared):
            errors.append("features must not contain duplicates")
        for f in declared:
            if f not in FEATURES:
                errors.append(f"unknown feature {f!r} "
                              f"(known: {', '.join(FEATURES)})")
        if declared and host_api == 1:
            errors.append("features require host_api 2")
    extra_strings = m.get("strings", [])
    if (not isinstance(extra_strings, list)
            or len(extra_strings) > 64
            or any(not isinstance(s, str)
                   or len(s.encode("utf-8")) > 512
                   for s in extra_strings)):
        errors.append("strings must be a list of <=64 strings, "
                      "each <=512 UTF-8 bytes (glyph-subset input)")
        extra_strings = []
    elif extra_strings and "text2" not in declared:
        errors.append("manifest strings need the text2 feature "
                      "declared")
    declared_assets = m.get("assets", [])
    if (not isinstance(declared_assets, list)
            or len(declared_assets) > SPRITES_MAX
            or any(not isinstance(a, str) or not ASSET_ID_RE.match(a)
                   for a in declared_assets)):
        errors.append(f"assets must be a list of <={SPRITES_MAX} "
                      f"sprite ids [a-z0-9_-]{{1,24}} (ids, never paths)")
        declared_assets = []
    else:
        if len(set(declared_assets)) != len(declared_assets):
            errors.append("assets must not contain duplicates")
        if declared_assets and "sprites" not in declared:
            errors.append("manifest assets need the sprites "
                          "feature declared")
        if "sprites" in declared and not declared_assets:
            errors.append("sprites feature declared but manifest "
                          "assets is empty/missing")
        missing_files = sorted(set(declared_assets) - set(sprite_files))
        undeclared = sorted(set(sprite_files) - set(declared_assets))
        if missing_files:
            errors.append(f"declared sprite(s) missing files: "
                          f"{missing_files} (assets/<name>.mspr)")
        if undeclared:
            errors.append(f"sprite file(s) not declared in "
                          f"manifest assets: {undeclared}")
    declared_cast = m.get("avatar_cast", [])
    if (not isinstance(declared_cast, list)
            or len(declared_cast) > AVATAR_CAST_MAX
            or any(not isinstance(c, str)
                   or not AVATAR_ID_RE.match(c)
                   for c in declared_cast)):
        errors.append(f"avatar_cast must be a list of "
                      f"<={AVATAR_CAST_MAX} character ids "
                      f"[a-z0-9_-]{{1,31}} (player + villagers)")
        declared_cast = []
    else:
        if len(set(declared_cast)) != len(declared_cast):
            errors.append("avatar_cast must not contain duplicates")
        if declared_cast and "avatar" not in declared:
            errors.append("manifest avatar_cast needs the avatar "
                          "feature declared")
        if "avatar" in declared and not declared_cast:
            warnings.append("avatar feature declared but no "
                            "avatar_cast; who resolves per call "
                            "(declare a cast so review sees who "
                            "appears)")
    if sprite_files and "sprites" not in declared:
        errors.append("sprite files present but sprites feature "
                      "not declared")
    total_assets = (len(glyph_bytes) if glyph_bytes else 0) + \
        sum(len(b) for b in sprite_files.values())
    if total_assets > ASSETS_TOTAL_MAX:
        errors.append(f"total assets {total_assets} B > "
                      f"{ASSETS_TOTAL_MAX} B cap (glyphs + sprites)")
    for name in sorted(sprite_files):
        _info, sprite_err = parse_mspr(sprite_files[name])
        if sprite_err:
            errors.append(f"assets/{name}.mspr: {sprite_err}")
    if glyph_bytes is not None and "text2" not in declared:
        errors.append(f"{GLYPH_PATH} present but text2 feature "
                      f"not declared")
    if not VERSION_RE.match(str(m.get("version", ""))):
        errors.append("version must be X.Y.Z")
    ins = m.get("instructions")
    if ins is not None and (not isinstance(ins, str) or len(ins) > 240
                            or ins.count("\n") > 4):
        errors.append("instructions must be a string <=240 chars, "
                      "<=5 lines (How-to-play page)")
    for field, cap in (("name", 32), ("author", 64), ("description", 140)):
        v = m.get(field)
        if not v or not isinstance(v, str):
            errors.append(f"missing {field}")
        elif len(v) > cap:
            errors.append(f"{field} longer than {cap} chars")
    code_path = app_dir / "main.lua"
    if not code_path.exists():
        errors.append("missing main.lua")
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors}
    code = code_path.read_bytes()
    if len(code) > MAX_CODE:
        errors.append(f"main.lua {len(code)} B > {MAX_CODE} B cap")
    if code.startswith(b"\x1bLua"):
        errors.append("bytecode not allowed, source only")
    try:
        text = code.decode("utf-8")
    except UnicodeDecodeError:
        errors.append("main.lua is not UTF-8 text")
        text = code.decode("utf-8", errors="replace")
    # Scan literals (glyph set) and strip comments/strings so
    # words inside them don't false-positive the scans below.
    literals, stripped = lua_string_literals(text)
    for name in FORBIDDEN:
        if re.search(rf"(?<![\w.]){re.escape(name)}(?![\w])", stripped):
            errors.append(f"forbidden global: {name}")
    if re.search(r"\bhost\s*\[", stripped):
        errors.append("dynamic host[...] access not allowed")
    calls = set(re.findall(r"host\.(\w+)", stripped))
    for call in sorted(calls):
        if call in HOST_V2_ONLY and host_api == 1:
            errors.append(f"host.{call} is host_api 2; manifest "
                          f"declares host_api 1 (declare 2, do not "
                          f"guard with `if host.{call}`)")
        elif call not in HOST_OK[host_api]:
            errors.append(f"host.{call} not in whitelist")
    used = {FEATURE_OF_CALL[c] for c in calls if c in FEATURE_OF_CALL}
    for f in FEATURES:
        if f in used and f not in declared and host_api == 2:
            calls_for = "/".join(f"host.{c}" for c in sorted(calls)
                                  if FEATURE_OF_CALL.get(c) == f)
            errors.append(f"{calls_for} used but feature {f!r} not "
                          f"declared in manifest features[]")
        elif f in declared and f not in used:
            warnings.append(f"feature {f!r} declared but not used")
    # Glyph coverage: every non-ASCII codepoint the app can draw
    # (literals + manifest strings) must be in its atlas.
    needed = glyph_codepoints(literals + extra_strings)
    if needed and "text2" not in declared:
        errors.append(
            f"{len(needed)} non-ASCII glyph(s) in strings but "
            f"text2 feature not declared (host.text draws '?'); "
            f"declare text2 and run apps/tools/make_glyphs.py")
    if glyph_bytes is not None:
        have, atlas_err = parse_glyph_atlas(glyph_bytes)
        if atlas_err:
            errors.append(atlas_err)
        else:
            missing = sorted(needed - have)
            if missing:
                shown = " ".join(
                    f"U+{cp:04X}({chr(cp)})" for cp in missing[:12])
                errors.append(
                    f"glyph atlas missing {len(missing)} glyph(s): "
                    f"{shown}; run apps/tools/make_glyphs.py "
                    f"apps/{app_dir.name}")
            extra = sorted(have - needed)
            if extra:
                warnings.append(
                    f"glyph atlas carries {len(extra)} unused "
                    f"glyph(s); regenerate to shrink it")
    elif needed and "text2" in declared:
        errors.append(
            f"{len(needed)} non-ASCII glyph(s) need {GLYPH_PATH}; "
            f"run apps/tools/make_glyphs.py apps/{app_dir.name}")
    literal_sprites, dynamic_sprites = sprite_literal_names(text)
    undeclared_calls = sorted(literal_sprites - set(declared_assets))
    if undeclared_calls:
        errors.append(f"host.sprite name(s) not declared in "
                      f"manifest assets: {undeclared_calls}")
    if dynamic_sprites and "sprites" in declared:
        warnings.append("host.sprite called with a dynamic name; "
                        "validator cannot check it (firmware "
                        "resolves declared ids only)")
    avatar_calls = avatar_literal_calls(text)
    prop_sprites = {prop[len("sprite:"):] for _w, _a, prop, _d
                    in avatar_calls
                    if prop and prop.startswith("sprite:")}
    if not dynamic_sprites:
        for name in sorted(set(declared_assets) - literal_sprites
                           - prop_sprites):
            if literal_sprites or "sprites" in declared:
                warnings.append(f"sprite {name!r} declared but "
                                f"never drawn by a literal call")
    beta28_used = set()
    for who, action, prop, prop_dynamic in avatar_calls:
        if action is not None and action not in AVATAR_ACTIONS:
            errors.append(f"host.avatar action {action!r} not in "
                          f"the whitelist "
                          f"({', '.join(sorted(AVATAR_ACTIONS))})")
        if who is not None and declared_cast \
                and who not in declared_cast:
            errors.append(f"host.avatar who {who!r} not in "
                          f"manifest avatar_cast {declared_cast}")
        if who is not None and not declared_cast \
                and who not in AVATAR_BUILTINS \
                and "avatar" in declared:
            warnings.append(f"host.avatar who {who!r} is not a "
                            f"built-in; it must be an SD "
                            f"character id on the user's gadget "
                            f"(declare avatar_cast)")
        if action in AVATAR_ACTIONS_BETA28:
            beta28_used.add(action)
        if prop is not None and prop != "" \
                and prop not in AVATAR_PROPS:
            if prop.startswith("sprite:") and ASSET_ID_RE.match(
                    prop[len("sprite:"):]):
                name = prop[len("sprite:"):]
                if "sprites" not in declared:
                    errors.append(
                        f"host.avatar prop {prop!r} needs the "
                        f"sprites feature declared (and {name!r} "
                        f"in manifest assets)")
                elif name not in declared_assets:
                    errors.append(
                        f"host.avatar prop {prop!r} sprite not "
                        f"declared in manifest assets: "
                        f"{declared_assets}")
            else:
                errors.append(
                    f"host.avatar prop {prop!r} not in the core "
                    f"catalog ({', '.join(sorted(AVATAR_PROPS))}), "
                    f'"" for empty paws, or "sprite:<name>" '
                    f"for a declared sprite")
    if beta28_used and "avatar_actions" not in calls:
        warnings.append(
            f"beta.28 avatar action(s) "
            f"{', '.join(sorted(beta28_used))} used with no "
            f"host.avatar_actions guard; firmware <=beta.27 "
            f"returns nil + 'bad action' and draws nothing "
            f"(invisible player) -- query host.avatar_actions "
            f"once and fall back (e.g. water -> paw)")
    if "avatar" in declared and any(
            prop_dynamic for _w, _a, _p, prop_dynamic
            in avatar_calls):
        warnings.append("host.avatar called with a dynamic "
                        "prop; validator cannot check it "
                        "(firmware returns nil + 'bad prop' "
                        "for an unknown one)")
    if "avatar" in declared and any(
            who is None or action is None
            for who, action, _p, _d in avatar_calls):
        warnings.append("host.avatar called with a dynamic who "
                        "or action; validator cannot check it "
                        "(firmware returns nil + err for a bad "
                        "one, cast still enforced)")
    for field in ("name", "description", "instructions"):
        v = m.get(field)
        if isinstance(v, str) and any(ord(c) >= 0x80 for c in v):
            warnings.append(
                f"manifest {field} has non-ASCII text; core UI "
                f"fonts are ASCII and will draw '?' there")
    catalog_files = [("main.lua", code),
                     ("manifest.json", manifest_bytes)]
    if glyph_bytes is not None:
        catalog_files.append((GLYPH_PATH, glyph_bytes))
    for name in sorted(sprite_files):
        catalog_files.append((f"assets/{name}.mspr",
                              sprite_files[name]))
    file_entries = [
        {"path": path, "size": len(data),
         "sha256": hashlib.sha256(data).hexdigest()}
        for path, data in sorted(catalog_files)
    ]
    return {
        "id": m.get("id"), "name": m.get("name"),
        "version": m.get("version"), "author": m.get("author"),
        "description": m.get("description"), "host_api": m.get("host_api"),
        "features": [f for f in FEATURES if f in declared],
        **({"avatar_cast": declared_cast} if declared_cast else {}),
        **({"min_firmware": m["min_firmware"]}
           if m.get("min_firmware") else {}),
        "permissions": m.get("permissions"),
        # v1 fields, kept so an old Store renders a v2 catalog:
        "size": len(code),
        "sha256": hashlib.sha256(code).hexdigest(),
        "files": file_entries,
        "warnings": warnings,
        "errors": errors,
    }


def main() -> int:
    check_only = "--check" in sys.argv[1:]
    dirs = [d for d in sorted(APPS.iterdir())
            if d.is_dir() and d.name not in RESERVED
            and not d.name.startswith(".")]
    results = [check(d) for d in dirs]
    failed = [r for r in results if r["errors"]]
    for r in results:
        status = "FAIL " + "; ".join(r["errors"]) if r["errors"] else "OK"
        print(f"{r['id']}: {status} ({r.get('size', 0)} B)")
        for w in r.get("warnings", []):
            print(f"{r['id']}: WARN {w}")
    if failed:
        return 1
    catalog = {"catalog_version": 2,
               "apps": [{k: v for k, v in r.items()
                         if k not in ("errors", "warnings")}
                        for r in results]}
    rendered = json.dumps(catalog, indent=2) + "\n"
    if check_only:
        if not CATALOG.exists() or CATALOG.read_text() != rendered:
            print("catalog.json is stale; run validate_apps.py and commit it")
            return 1
        print(f"catalog.json up to date: {len(results)} apps")
        return 0
    CATALOG.write_text(rendered)
    print(f"catalog.json written: {len(results)} apps")
    return 0


if __name__ == "__main__":
    sys.exit(main())
