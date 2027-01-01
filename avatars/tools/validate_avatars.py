#!/usr/bin/env python3
"""Validate the avatar pool and (re)generate avatars/catalog-v2.json.

catalog.json (v1) is FROZEN: shipped firmware before beta.43 fetches
it and cannot gate version-limited entries, so it must never change
(its sha256 is pinned below). Beta.43+ firmware fetches
catalog-v2.json, whose entries declare min_firmware / requires /
render_path and whose .mchar files carry the matching in-file
0x8007 MIN_FIRMWARE declaration. The v2 catalog is generated, never
hand-edited; CI / reviewers run this with --check so a stale catalog
fails. Stdlib only; parses .mchar the way the firmware mchar.c does
(header, CRC32, TLV walk, caps, figure minima, landmark relations)
plus the skippable 0x8004 rigid-bone, 0x8006 multi-layer and
0x8007 minimum-firmware sections.

Usage:
  python3 avatars/tools/validate_avatars.py           # rewrite catalog
  python3 avatars/tools/validate_avatars.py --check   # fail if stale
"""
import binascii
import hashlib
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
AVATARS = os.path.dirname(HERE)
MAX_FILE = 65536
MAX_LAYERS = 12
MAX_LAYER_PIXELS = 49152
# Frozen v1 catalog (pre-beta.43 firmware). Changing it needs a
# deliberate edit here and a design-doc update; see avatar-pool.md.
FROZEN_V1_CATALOG_SHA256 = (
    "e0d10a6c8aa0eeb9a123b64b432314af80f6bd08dff9d0488df7e575d56c93eb")
CAPABILITY_FLAGS = {"multi_layer_render": 0x01}


class AvatarError(Exception):
    pass


def rle_decode(data, expect, what):
    out = bytearray()
    i = 0
    while i < len(data):
        c = data[i]
        i += 1
        if c < 128:
            out += data[i:i + c + 1]
            i += c + 1
        else:
            if i >= len(data):
                raise AvatarError(f"{what}: truncated RLE repeat")
            out += bytes([data[i]]) * (c - 128 + 3)
            i += 1
    if len(out) != expect:
        raise AvatarError(f"{what}: decoded {len(out)} != expected {expect}")
    return bytes(out)


def parse_mchar(data, what="character.mchar"):
    """Return dict of parsed facts; raise AvatarError on any reject
    the on-device parser (mchar.c) or the layer contract would make."""
    if len(data) > MAX_FILE:
        raise AvatarError(f"{what}: {len(data)} bytes > {MAX_FILE} cap")
    if len(data) < 64 or data[:8] != b"MCHAR1\0\0":
        raise AvatarError(f"{what}: bad magic")
    version, header_len, total = struct.unpack_from("<HHI", data, 8)
    flags, = struct.unpack_from("<I", data, 16)
    frame_id, palette_count = data[20], data[21]
    rest_w, rest_h = struct.unpack_from("<HH", data, 22)
    display_len, id_len = data[26], data[27]
    crc_stored, = struct.unpack_from("<I", data, 56)
    crc_actual = binascii.crc32(data[:56] + b"\0\0\0\0" + data[60:]) & 0xFFFFFFFF
    if version != 1 or header_len != 64 or total != len(data):
        raise AvatarError(f"{what}: version/header_len/total_len mismatch")
    if crc_stored != crc_actual:
        raise AvatarError(f"{what}: CRC32 mismatch")
    if palette_count != 32:
        raise AvatarError(f"{what}: palette_count {palette_count} != 32")
    if not (16 <= rest_w <= 192 and 16 <= rest_h <= 160):
        raise AvatarError(f"{what}: rest {rest_w}x{rest_h} outside caps")
    if rest_w * rest_h > 24576:
        raise AvatarError(f"{what}: rest pixels {rest_w * rest_h} > 24576")
    if not (1 <= id_len <= 31 and 1 <= display_len <= 31):
        raise AvatarError(f"{what}: id/display length out of range")
    cid = data[64:64 + id_len].decode("utf-8", "strict")
    display = data[64 + id_len:64 + id_len + display_len].decode("utf-8", "strict")

    secs = {}
    pos = 64 + id_len + display_len
    n_sections = 0
    while pos < len(data):
        if len(data) - pos < 6:
            raise AvatarError(f"{what}: trailing bytes")
        typ, slen = struct.unpack_from("<HI", data, pos)
        pos += 6
        if slen > len(data) - pos:
            raise AvatarError(f"{what}: section 0x{typ:04x} overruns file")
        n_sections += 1
        if n_sections > 16:
            raise AvatarError(f"{what}: more than 16 sections")
        if typ in secs:
            raise AvatarError(f"{what}: duplicate section 0x{typ:04x}")
        if not (1 <= typ <= 7 or typ & 0x8000):
            raise AvatarError(f"{what}: unknown non-skippable section 0x{typ:04x}")
        secs[typ] = data[pos:pos + slen]
        pos += slen
    for required in (1, 2, 4, 5, 6):
        if required not in secs:
            raise AvatarError(f"{what}: missing required section {required}")
    if flags & 0x1:
        if 3 not in secs or 7 not in secs:
            raise AvatarError(f"{what}: cycle flag without cycle sections")
    elif 3 in secs or 7 in secs:
        raise AvatarError(f"{what}: cycle sections without cycle flag")
    if len(secs[1]) != 136 or len(secs[2]) != 128 or len(secs[6]) != 84:
        raise AvatarError(f"{what}: META/palette/prop length wrong")

    accent, = struct.unpack_from("<I", secs[1], 0)
    fields = [struct.unpack_from("<i", secs[1], 4 + 4 * i)[0] / 1000.0
              for i in range(31)]
    (rest_ox, rest_oy, floor_y, gx, gy, pelx, pely, chx, chy, nkx, nky,
     shlx, shly, shrx, shry, nublx, nubly, nubrx, nubry,
     eyelx, eyely, eyerx, eyery, mouthx, mouthy) = fields[:25]
    bands = fields[25:31]
    if not (0 <= rest_ox and rest_ox + rest_w <= 256
            and 0 <= rest_oy and rest_oy + rest_h <= 160):
        raise AvatarError(f"{what}: rest bbox outside 256x160 stage")
    if not (120 <= floor_y <= 160):
        raise AvatarError(f"{what}: floor_y {floor_y} outside [120,160]")
    if floor_y < rest_oy + rest_h - 8:
        raise AvatarError(f"{what}: floor_y above rest bottom - 8")
    if bands != sorted(bands) or not all(0 <= b <= 160 for b in bands):
        raise AvatarError(f"{what}: skin bands not nondecreasing in [0,160]")
    if bands[1] - bands[0] < 1 or bands[3] - bands[2] < 1 or bands[5] - bands[4] < 1:
        raise AvatarError(f"{what}: skin band blend denominator < 1")
    if not (eyelx < eyerx and shlx < shrx and nublx < nubrx):
        raise AvatarError(f"{what}: left/right landmark order wrong")
    if not (nky < chy < pely < gy):
        raise AvatarError(f"{what}: neck<chest<pelvis<ground order wrong")

    rest_idx = rle_decode(secs[4], rest_w * rest_h, f"{what} REST_IDX")
    rest_msk = rle_decode(secs[5], rest_w * rest_h, f"{what} REST_MSK")
    n_nonzero = n_body = n_face = 0
    for ix, mk in zip(rest_idx, rest_msk):
        if ix >= 32 or mk > 5 or (mk != 0 and ix == 0):
            raise AvatarError(f"{what}: pixel invariant idx={ix} msk={mk}")
        if mk:
            n_nonzero += 1
            n_body += mk == 1
            n_face += mk == 4
    if n_nonzero < 500 or n_body < 100 or n_face < 50:
        raise AvatarError(
            f"{what}: figure minima nonzero={n_nonzero} body={n_body} face={n_face}")

    face_profile = None
    if 0x8003 in secs:
        payload = secs[0x8003]
        if len(payload) < 4 or payload[0] != 1:
            raise AvatarError(f"{what}: FACE_PROFILE version != 1")
        face_profile = payload[1]
    rigid = []
    if 0x8004 in secs:
        payload = secs[0x8004]
        if len(payload) < 4 or payload[0] != 1:
            raise AvatarError(f"{what}: RIGID_BONES version != 1")
        count = payload[1]
        if len(payload) != 4 + 28 * count:
            raise AvatarError(f"{what}: RIGID_BONES length wrong")
        for k in range(count):
            rec = struct.unpack_from("<BbbBbBhHHi i4h".replace(" ", ""),
                                     payload, 4 + 28 * k)
            rigid.append(dict(kind=rec[0], mask=rec[1], side=rec[2],
                              parent=rec[3], z=rec[4],
                              gain=rec[6] / 1000.0,
                              pivot=[rec[9] / 1000.0, rec[10] / 1000.0],
                              bbox=list(rec[11:15])))
    layers = []
    if 0x8006 in secs:
        payload = secs[0x8006]
        if len(payload) < 8 or payload[0] != 1:
            raise AvatarError(f"{what}: LAYERS version != 1")
        count = payload[1]
        if not (1 <= count <= MAX_LAYERS):
            raise AvatarError(f"{what}: layer count {count} outside 1..{MAX_LAYERS}")
        head_len = 8 + 24 * count
        if len(payload) < head_len:
            raise AvatarError(f"{what}: LAYERS header truncated")
        blobs = payload[head_len:]
        offset = 0
        total_px = 0
        for k in range(count):
            bone, z, _r1, _r2, ox, oy, w, h, len_i, len_m, _r3 = \
                struct.unpack_from("<BbBBhhHHIII", payload, 8 + 24 * k)
            if not (1 <= w <= 192 and 1 <= h <= 160):
                raise AvatarError(f"{what}: layer {k} dims {w}x{h}")
            if not (-4 <= z <= 4):
                raise AvatarError(f"{what}: layer {k} z {z}")
            if not (0 <= bone <= 8 or 16 <= bone < 20):
                raise AvatarError(f"{what}: layer {k} bone {bone}")
            if bone >= 16 and bone - 16 >= len(rigid):
                raise AvatarError(f"{what}: layer {k} rigid bone {bone} undefined")
            total_px += w * h
            idx = rle_decode(blobs[offset:offset + len_i], w * h,
                             f"{what} layer{k} idx")
            offset += len_i
            msk = rle_decode(blobs[offset:offset + len_m], w * h,
                             f"{what} layer{k} msk")
            offset += len_m
            for ix, mk in zip(idx, msk):
                if ix >= 32 or mk > 5 or (mk == 0) != (ix == 0):
                    raise AvatarError(f"{what}: layer {k} pixel invariant")
            layers.append(dict(bone=bone, z=z, ox=ox, oy=oy, w=w, h=h,
                               idx=idx, msk=msk))
        if offset != len(blobs):
            raise AvatarError(f"{what}: LAYERS blob length mismatch")
        if total_px > MAX_LAYER_PIXELS:
            raise AvatarError(f"{what}: sum layer px {total_px} > {MAX_LAYER_PIXELS}")
        # Layer composite must reproduce the flattened rest fallback
        # exactly (old firmware renders the flattened sections).
        flat_i = bytearray(256 * 160)
        flat_m = bytearray(256 * 160)
        for layer in sorted(layers, key=lambda l: l["z"]):
            for y in range(layer["h"]):
                for x in range(layer["w"]):
                    src = y * layer["w"] + x
                    if layer["msk"][src]:
                        dst = (layer["oy"] + y) * 256 + layer["ox"] + x
                        flat_i[dst] = layer["idx"][src]
                        flat_m[dst] = layer["msk"][src]
        crop_i = b"".join(bytes(flat_i[(int(rest_oy) + y) * 256 + int(rest_ox):
                                       (int(rest_oy) + y) * 256 + int(rest_ox) + rest_w])
                          for y in range(rest_h))
        crop_m = b"".join(bytes(flat_m[(int(rest_oy) + y) * 256 + int(rest_ox):
                                       (int(rest_oy) + y) * 256 + int(rest_ox) + rest_w])
                          for y in range(rest_h))
        if crop_i != rest_idx or crop_m != rest_msk:
            raise AvatarError(f"{what}: layer composite != flattened rest")

    min_firmware = ""
    requires_flags = 0
    if 0x8007 in secs:
        payload = secs[0x8007]
        if not (4 <= len(payload) <= 35) or payload[0] != 1 or \
                payload[2] or payload[3]:
            raise AvatarError(f"{what}: MIN_FIRMWARE malformed")
        requires_flags = payload[1]
        try:
            min_firmware = payload[4:].decode("ascii")
        except UnicodeDecodeError:
            raise AvatarError(f"{what}: MIN_FIRMWARE not ASCII")
        if min_firmware and (not min_firmware[0].isalnum() or
                             any(not (c.isalnum() or c in ".-")
                                 for c in min_firmware)):
            raise AvatarError(f"{what}: MIN_FIRMWARE bad version string")
    return dict(id=cid, display=display, frame_id=frame_id, flags=flags,
                min_firmware=min_firmware, requires_flags=requires_flags,
                size=len(data), rest_w=rest_w, rest_h=rest_h,
                rest_ox=rest_ox, rest_oy=rest_oy, accent=accent,
                face_profile=face_profile, rigid=rigid,
                layers=[{k: v for k, v in l.items() if k not in ("idx", "msk")}
                        for l in layers],
                sections=[hex(t) for t in sorted(secs)])


def sha256_hex(data):
    return hashlib.sha256(data).hexdigest()


def build_catalog_v2():
    entries = []
    for name in sorted(os.listdir(AVATARS)):
        folder = os.path.join(AVATARS, name)
        meta_path = os.path.join(folder, "metadata.json")
        if not os.path.isdir(folder) or not os.path.isfile(meta_path):
            continue
        with open(meta_path, encoding="utf-8") as f:
            meta = json.load(f)
        for field in ("id", "label", "version", "author", "description",
                      "status", "mouth_mode", "missing_actions",
                      "min_firmware", "requires", "render_path"):
            if field not in meta:
                raise AvatarError(f"{name}/metadata.json: missing {field}")
        if meta["id"] != name:
            raise AvatarError(f"{name}: metadata id {meta['id']} != folder")
        if meta["mouth_mode"] not in ("system", "fixed"):
            raise AvatarError(f"{name}: mouth_mode must be system|fixed")
        # The beta.43 Store parser accepts missing_actions only as a
        # short list of action-id strings; anything else hides the
        # entry. Keep fallback prose in metadata "note", not here.
        ma = meta["missing_actions"]
        if not isinstance(ma, list) or len(ma) > 16 or any(
                not isinstance(a, str) or not a or len(a) > 24 or
                any(not (c.islower() or c.isdigit() or c in "_-")
                    for c in a) for a in ma):
            raise AvatarError(
                f"{name}: missing_actions must be action-id strings")
        if meta["render_path"] not in ("layered", "flattened"):
            raise AvatarError(f"{name}: render_path must be layered|flattened")
        if not isinstance(meta["requires"], list) or any(
                r not in CAPABILITY_FLAGS for r in meta["requires"]):
            raise AvatarError(f"{name}: requires has unknown capability")
        if meta["render_path"] == "layered" and \
                "multi_layer_render" not in meta["requires"]:
            raise AvatarError(
                f"{name}: layered entry must require multi_layer_render")
        mchar_path = os.path.join(folder, "character.mchar")
        with open(mchar_path, "rb") as f:
            data = f.read()
        parsed = parse_mchar(data, f"{name}/character.mchar")
        if parsed["id"] != meta["id"] or parsed["display"] != meta["label"]:
            raise AvatarError(
                f"{name}: .mchar id/display {parsed['id']}/{parsed['display']}"
                f" != metadata {meta['id']}/{meta['label']}")
        # In-file 0x8007 must match the catalog declaration exactly;
        # the Store refuses the install on any mismatch.
        want_flags = 0
        for r in meta["requires"]:
            want_flags |= CAPABILITY_FLAGS[r]
        if parsed["min_firmware"] != meta["min_firmware"] or \
                parsed["requires_flags"] != want_flags:
            raise AvatarError(
                f"{name}: 0x8007 {parsed['min_firmware']}/"
                f"{parsed['requires_flags']} != metadata "
                f"{meta['min_firmware']}/{want_flags}")
        if meta["render_path"] == "layered" and not parsed["layers"]:
            raise AvatarError(f"{name}: layered entry has no layers")
        digest = sha256_hex(data)
        if meta.get("sha256") not in (None, digest) or \
                meta.get("size") not in (None, len(data)):
            raise AvatarError(f"{name}: metadata sha256/size stale vs .mchar")
        for preview, magic in (("preview.png", b"\x89PNG"),
                               ("dance.gif", b"GIF8")):
            with open(os.path.join(folder, preview), "rb") as f:
                if not f.read(8).startswith(magic):
                    raise AvatarError(f"{name}/{preview}: bad magic")
        entries.append({
            "id": meta["id"],
            "label": meta["label"],
            "version": meta["version"],
            "author": meta["author"],
            "description": meta["description"],
            "status": meta["status"],
            "mouth_mode": meta["mouth_mode"],
            "missing_actions": meta["missing_actions"],
            # size/sha256/download describe character.mchar: the one
            # file the Store downloads, verifies and installs to
            # SD /characters/<id>.mchar (same contract as
            # file.put_url kind:"character").
            "size": len(data),
            "sha256": digest,
            "download": f"{name}/character.mchar",
            # Repo/web previews only; the gadget has no PNG decoder
            # and must not download these.
            "preview": f"{name}/preview.png",
            "dance": f"{name}/dance.gif",
            "files": [{"path": "character.mchar", "size": len(data),
                       "sha256": digest}],
            "min_firmware": meta["min_firmware"],
            "requires": meta["requires"],
            "render_path": meta["render_path"],
        })
    return {"catalog_version": 2, "avatars": entries}


def check_frozen_v1():
    path = os.path.join(AVATARS, "catalog.json")
    with open(path, "rb") as f:
        digest = sha256_hex(f.read())
    if digest != FROZEN_V1_CATALOG_SHA256:
        raise AvatarError(
            "avatars/catalog.json changed; the v1 catalog is frozen "
            "for pre-beta.43 firmware (see avatar-pool.md)")


def main():
    check_frozen_v1()
    catalog = build_catalog_v2()
    text = json.dumps(catalog, indent=2, ensure_ascii=False) + "\n"
    path = os.path.join(AVATARS, "catalog-v2.json")
    if "--check" in sys.argv[1:]:
        try:
            with open(path, encoding="utf-8") as f:
                current = f.read()
        except OSError:
            current = ""
        if current != text:
            print("avatars/catalog-v2.json is stale; run "
                  "python3 avatars/tools/validate_avatars.py")
            return 1
        print(f"catalog-v2 ok: {len(catalog['avatars'])} avatars, "
              "v1 catalog frozen")
        return 0
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    for entry in catalog["avatars"]:
        print(entry["id"], entry["version"], entry["size"], entry["sha256"])
    print(f"wrote {path}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AvatarError as e:
        print(f"FAIL: {e}")
        sys.exit(1)
