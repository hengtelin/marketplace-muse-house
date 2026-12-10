"""v25 (review round 2 fix, D1-D5): ear/arm-nub interiors tinted
inside a ~2 px ring (frame ears/nubs are only 6-7 px wide, so the
3 px ring solid-filled them); grin redrawn as thin-stroke rounded
U-scallops (38 px = 0.73x face) below a curved chord; toe claws
grouped 3+3 with a centre gap; sprout leaves 16 px = 0.25x hood
(stem stays 3 px: a 2 px stem toggled, toggle p95 40 vs 21); arm
claw separation ticks. v26 = v25 with the 3 px stem restored. Prop redesign in
char_sketchy.c. Frame silhouette/skeleton unchanged.

Draw Sketchy Mapupu at rest on the 256x160 rig stage, then emit
chars/sketchy/rest_shape.h + landmarks.json + rest_preview.png.

v22 (2026-12-08, brief sketchy_fix/frame_brief_v21.md): FRAME REUSE.
(v21 first render failed two gates — loop seam 518 rig px from the
half-pixel REST_OY, and lean hip-edge px at y153-154 below the
floor; v22 fixes both, see below and char_sketchy.c.)
the owner's direction: most characters reuse a standard body frame (Chubby
Mapupu or Little Girl/Ana Bear), changing only details and art style.
Sketchy is literally Mapupu drawn in blue whiteboard marker, so this
generator loads the Chubby Mapupu frame capture
(chars/mapupu/rest_shape.h: palette indices + part mask from the
t=24.2s walk-home frame), keeps its silhouette/skeleton/mask part
structure, and restyles the indices with the v20 art-style machinery
(one pale tint #eef2fb for all fill roles, torso on C_BM, 3 px
distance-transform silhouette ring in royal blue #1e40b8, baked
7-scallop grin, mouth stamp parked in forehead fill at (128,63)
with C_MOUTH = tint, marker prop, big_happy_eyes=1). v20 (custom
wide pear body, wing arms) passed review but is superseded; its
sources are archived in sketchy_fix/v20_archive/ and its GIF is
byte-untouched.

Inherited: proportions, silhouette, pivots (ground 128,152.5 pelvis
128,116 chest 128,101.5 neck 128,93.5 shoulders 103/153,105.5),
nubs (96.3/159.3,107.5), skin bands 90/102/110/122/128/146,
floor_y 152, mask layout M_BODY/M_ARM/M_FOOT/M_FACE/M_EAR.

Changed (details + art style only): blue marker ring + one tint
fill; frame centre sprout removed, green two-leaf sprout on a stem
from the left side of the head (outline style, C_LEAF, mask M_EAR
added px); wide oval face outline ~2 px inside the hood (52x32,
mask M_FACE extended over the oval interior); dot eyes/nose in
blue (eyes at (115,82)/(141,82) — wider/higher than frame eye
landmarks 118.5/136.5,89, demanded by the wide face; landmarks set
to the dots); HUGE baked scalloped-tooth grin (7 scallops, 40 px);
storefront badge outlined on the belly (scalloped awning + door
arch, ~2 px strokes); claw toe ticks on the feet (mask M_FOOT,
foot cap band y>=147 set M_FOOT so stepping lifts cap+ticks);
claw ticks inside the arm nubs (M_ARM); v20 marker prop unchanged.

Stated trims (deviation register F5/F6 in the brief): one stray
disconnected frame px at (149,148.5) dropped; bottom two capture
rows trimmed (frame feet render at row 153, below the y152 floor
line) so the figure bottom renders at row 151.

Stage grid: frame local (i,j) is placed at integer stage
(94+i, 44+j) and the emitted REST_OY is the integer crop_y0, so
the engine splat reproduces this grid exactly at rest. (v21 kept
the frame's half-pixel oy=29.5; every capture px then sat on an
iround boundary and the loop seam flipped 518 rig px on the
epsilon pose change at t=13.96 — Mapupu's own GIF has the same
seam diff. Integer oy shifts the capture +0.5 px vs the frame
capture position; proportions/silhouette unchanged.)

Palette indices follow the generic rig enum; masks 0 NONE,
1 BODY, 2 ARM, 3 FOOT, 4 FACE, 5 EAR (ears/hood/sprout, head bone).
"""
import json
import math
import re

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

W, H = 256, 160
BG, OUT, OUT2, BD, BM, BL, BH, RIM = 0, 1, 2, 3, 4, 5, 6, 7
SKIND, SKIN, SKINL, IRIS, IRISB, SHINE, BROW = 8, 9, 10, 11, 12, 13, 14
BLUSH, BLUSHD, MOUTH, TONGUE, NOSE, LEAF = 15, 16, 17, 18, 19, 20
G0, G1, G2, G3, AURA1, AURA2, SPK, ACC, SHADOW, HEART, WHITE = \
    21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
M_NONE, M_BODY, M_ARM, M_FOOT, M_FACE, M_EAR = 0, 1, 2, 3, 4, 5

TINT = (0xEE, 0xF2, 0xFB)
ROYAL = (0x1E, 0x40, 0xB8)
GREEN = (0x15, 0x99, 0x47)
PAL = {
    BG: (0, 0, 0), OUT: ROYAL, OUT2: (0x3A, 0x63, 0xC8),
    BD: TINT, BM: TINT, BL: TINT, BH: TINT,
    RIM: (0xA7, 0x7D, 0xFF), SKIND: TINT, SKIN: TINT, SKINL: TINT,
    IRIS: ROYAL, IRISB: (0x2F, 0x7D, 0xE1), SHINE: (255, 255, 255),
    BROW: ROYAL, BLUSH: (0xF6, 0xA4, 0x9B), BLUSHD: (0xEF, 0x8A, 0x80),
    MOUTH: TINT, TONGUE: (0xEF, 0x71, 0x86), NOSE: ROYAL, LEAF: GREEN,
    G0: (0x14, 0x2A, 0x7A), G1: (0x3A, 0x63, 0xC8), G2: (0x8F, 0xB0, 0xE8),
    G3: ROYAL, AURA1: (0x2A, 0x20, 0x60), AURA2: (0x1A, 0x14, 0x40),
    SPK: (0xF2, 0xC0, 0x20), ACC: GREEN, SHADOW: (0x0A, 0x0A, 0x18),
    HEART: ROYAL, WHITE: (255, 255, 255),
}


def leaf_pts(cx, cy, length, width, deg, n=32):
    a = math.radians(deg)
    pts = []
    for side in (1, -1):
        rng = range(n + 1) if side > 0 else range(n, -1, -1)
        for i in rng:
            u = i / n
            x = (u - 0.5) * length
            y = side * (width / 2) * (math.sin(math.pi * u) ** 0.7)
            pts.append((cx + x * math.cos(a) - y * math.sin(a),
                        cy + x * math.sin(a) + y * math.cos(a)))
    return pts


def smooth_closed(pts, samples=10):
    """Catmull-Rom through closed control points."""
    out = []
    n = len(pts)
    for i in range(n):
        p0, p1, p2, p3 = pts[i - 1], pts[i], pts[(i + 1) % n], pts[(i + 2) % n]
        for j in range(samples):
            u = j / samples
            out.append(tuple(
                0.5 * ((2 * p1[k]) + (-p0[k] + p2[k]) * u +
                       (2 * p0[k] - 5 * p1[k] + 4 * p2[k] - p3[k]) * u * u +
                       (-p0[k] + 3 * p1[k] - 3 * p2[k] + p3[k]) * u ** 3)
                for k in (0, 1)))
    return out


# ---- load the Chubby Mapupu frame capture ----
_src = open("chars/mapupu/rest_shape.h").read()
_fw = int(re.search(r"REST_W (\d+)", _src).group(1))
_fh = int(re.search(r"REST_H (\d+)", _src).group(1))
_fox = float(re.search(r"REST_OX ([\d.]+)", _src).group(1))
_foy = float(re.search(r"REST_OY ([\d.]+)", _src).group(1))
_arrs = re.findall(r"\{([\d,]+)\}", _src)
_fidx = np.array([int(x) for x in _arrs[0].split(",")]).reshape(_fh, _fw)
_fmsk = np.array([int(x) for x in _arrs[1].split(",")]).reshape(_fh, _fw)
assert (_fox, _foy) == (94.0, 43.5), (_fox, _foy)
print(f"frame capture {_fw}x{_fh} ox={_fox} oy={_foy} "
      f"figure px={int((_fmsk != 0).sum())}")

pxa = np.zeros((H, W), np.uint8)
pma = np.zeros((H, W), np.uint8)
# local (i,j) -> stage grid (94+i, 44+j); emitted oy carries the -0.5
pma[44:44 + _fh, 94:94 + _fw] = _fmsk
frame_idx = np.zeros((H, W), np.uint8)
frame_idx[44:44 + _fh, 94:94 + _fw] = _fidx

# stated trims: frame centre sprout (C_LEAF px between the ears),
# one stray disconnected px, bottom two rows (render below floor)
_sprout = frame_idx == LEAF
print(f"removing frame centre sprout: {int(_sprout.sum())} px")
pma[_sprout] = M_NONE
_lab, _n = ndimage.label(pma != M_NONE, structure=np.ones((3, 3), int))
_sizes = ndimage.sum(pma != M_NONE, _lab, range(1, _n + 1))
for _k in range(1, _n + 1):
    if _sizes[_k - 1] < 10:
        _ys, _xs = np.nonzero(_lab == _k)
        print(f"dropping stray component {int(_sizes[_k-1])} px at "
              f"x{_xs.min()}..{_xs.max()} y{_ys.min()}..{_ys.max()}")
        pma[_lab == _k] = M_NONE
_trim = int((pma[152:, :] != M_NONE).sum())
print(f"trimming bottom rows y>=152: {_trim} px")
pma[152:, :] = M_NONE

union = pma != M_NONE
frame_ear = pma == M_EAR   # frame ears only (sprout added later)
frame_arm = pma == M_ARM   # frame arm nubs
_lab, _n = ndimage.label(union, structure=np.ones((3, 3), int))
print(f"frame silhouette after trims: {int(union.sum())} px, "
      f"components {_n}")
assert _n == 1

# ---- restyle: one pale tint fill everywhere; 3 px outline ring of
# the frame silhouette, thickened to 3.4 on the lower body (v20 lean
# machinery). Torso index C_BM so the arm-notch column fill applies.
yy_grid = np.arange(H)[:, None]
pxa[union] = BM
dist = ndimage.distance_transform_edt(union)
pxa[union & (dist <= 3.0)] = OUT
pxa[union & (dist <= 3.4) & (yy_grid >= 108)] = OUT
# v25 D3/D5: frame ears and arm nubs are only 6-7 px wide, so the
# 3 px ring solid-filled them (ears read as blue pegs with a white
# slit; solid arm nubs speckled the jaw in the stretch). Restyle
# those details inside the frame silhouette with a ~2 px ring so a
# pale tint interior channel survives, matching the source's
# outline ears / wing arms. Silhouette and mask unchanged.
_ear_in = frame_ear & (dist > 2.0)
_arm_in = frame_arm & (dist > 2.0)
pxa[_ear_in] = BM
pxa[_arm_in] = BM
print(f"v25 ear tint interior {_ear_in.sum()} px, arm tint interior {_arm_in.sum()} px")

# ---- mask changes (stated): face oval interior -> M_FACE,
# foot cap band y>=147 -> M_FOOT (stepping lifts cap + toe ticks)
_face_oval = Image.new("L", (W, H), 0)
ImageDraw.Draw(_face_oval).ellipse([102, 72, 154, 104], fill=1)
face_oval = np.asarray(_face_oval) != 0
_n = int((face_oval & union & (pma != M_FACE)).sum())
pma[face_oval & union] = M_FACE
print(f"mask change: face oval interior -> M_FACE ({_n} px reassigned)")
_n = int((union & (yy_grid >= 147) & (pma != M_FOOT)).sum())
pma[union & (yy_grid >= 147)] = M_FOOT
print(f"mask change: foot cap band y>=147 -> M_FOOT ({_n} px reassigned)")

idx = Image.fromarray(pxa, "L")
msk = Image.fromarray(pma, "L")
di = ImageDraw.Draw(idx)
dm = ImageDraw.Draw(msk)


def stroke(pts, c, m, width=2):
    di.line(pts, fill=c, width=width)
    dm.line(pts, fill=m, width=width)


def ell(box, c, m):
    di.ellipse(box, fill=c); dm.ellipse(box, fill=m)


def poly(pts, c, m):
    di.polygon(pts, fill=c); dm.polygon(pts, fill=m)


# ---- sprout (green outline, tint interior, head bone M_EAR added
# px): stem from the left hood edge, two outline leaves (v20 style)
# v29 (the owner, 2026-12-08: "Make the leaf on head shorter. It should
# be same length as ear."): total sprout length shortened to the
# left ear's length. Measured at rig resolution, straight-line:
# left ear tip (112,44) to base where the ear silhouette leaves the
# hood dome (112,57) = 13.0 px centre-to-centre, 14 px inclusive
# extent (right ear tip (143,45) to (143,58), same). Old sprout:
# stem base (106,67) to farthest leaf tip (89.4,33.4) = 37.5 px.
# New sprout: stem base unchanged (106,67), farthest leaf tips
# (93.2,61.5) and (103.0,53.3), both 14.0 px from the stem base.
# Leaves 9 px (was 16/14); the 1 px vein is dropped at this size
# (it merged the tint leaf interiors into green blobs in tests).
stem = []
for i in range(21):
    u = i / 20
    x = (1 - u) ** 2 * 106 + 2 * (1 - u) * u * 102 + u * u * 100
    y = (1 - u) ** 2 * 67 + 2 * (1 - u) * u * 62 + u * u * 59
    stem.append((x, y))
di.line(stem, fill=LEAF, width=3); dm.line(stem, fill=M_EAR, width=3)  # 2px stem toggled (toggle p95 40 vs 21)
for (cx, cy, ln, wd, deg) in [(97.5, 60.3, 9, 7, -15), (101.5, 57.5, 9, 6, -70)]:
    pts = leaf_pts(cx, cy, ln, wd, deg)
    poly(pts, BM, M_EAR)
    di.line(pts + [pts[0]], fill=LEAF, width=2)

# ---- face oval + features ----
ell([102, 72, 154, 104], SKIN, M_FACE)
di.ellipse([102, 72, 154, 104], outline=OUT, width=2)
dm.ellipse([102, 72, 154, 104], outline=M_FACE, width=2)
# grin v25 (D4): ONE row of 7 rounded U-scallops under one curved
# chord, thin (~1 px) stroke so tooth interiors stay tint and
# continuous with the face (v24's ~2 px stroke + flat-bottomed
# scallop curve made rectangular white holes in a blue band).
# Width 38 (x109-147) = 0.73x face (source); chord centre y92.8,
# ends swept up to y88.8; scallop depth 4.0-5.0, semicircular
# (1-u^2)^0.5 bottoms, no separators/second row.
def _chord_y(x):
    return 92.8 - 4.0 * (abs(x - 128.0) / 19.0) ** 1.35
_teeth = [(111.7, 4.2), (117.1, 4.7), (122.6, 5.0), (128.0, 5.2),
          (133.4, 5.0), (138.9, 4.7), (144.3, 4.2)]
for _yy in range(86, 100):
    for _xx in range(107, 150):
        _cov = 0
        for _sy in range(7):
            for _sx in range(7):
                x = _xx + (_sx + 0.5) / 7.0
                y = _yy + (_sy + 0.5) / 7.0
                hit = False
                if 109.0 <= x <= 147.0 and abs(y - _chord_y(x)) <= 0.35:  # thin chord
                    hit = True
                for _cx, _depth in _teeth:
                    _u = (x - _cx) / 2.71
                    if abs(_u) > 1.0:
                        continue
                    def _yc(xx, _cx=_cx, _depth=_depth):
                        uu = min(abs((xx - _cx) / 2.71), 1.0)
                        return _chord_y(xx) + _depth * (1.0 - uu ** 2) ** 0.5
                    _slope = (_yc(x + 0.25) - _yc(x - 0.25)) / 0.5
                    _d = abs(y - _yc(x)) / math.sqrt(1.0 + _slope ** 2)
                    if y >= _chord_y(x) - 0.3 and _d <= 0.55:
                        hit = True
                _cov += hit
        if _cov >= 10:
            di.point((_xx, _yy), fill=OUT); dm.point((_xx, _yy), fill=M_FACE)
# dot eyes (115,82)/(141,82), spacing 26 = 0.50x face; dot nose
di.rectangle([114, 81, 116, 83], fill=IRIS); dm.rectangle([114, 81, 116, 83], fill=M_FACE)
di.rectangle([140, 81, 142, 83], fill=IRIS); dm.rectangle([140, 81, 142, 83], fill=M_FACE)
ell([125, 86, 130, 89], NOSE, M_FACE)

# ---- storefront badge (24x18, ~2 px strokes, BODY, belly) ----
# v20 badge shifted to this frame's belly-badge position
badge = [(117, 119), (119, 114), (123, 112.8), (133, 112.8),
         (137, 114), (139, 119), (138.5, 127), (136, 130.5),
         (132, 131.5), (124, 131.5), (120, 130.5), (117.5, 127)]
badge = smooth_closed(badge, 6)
poly(badge, BM, M_BODY)
di.line(badge + [badge[0]], fill=OUT, width=2)
for k in range(3):
    cx = 120.2 + 7.8 * k
    pts = [(cx + 3.9 * math.cos(math.pi - math.pi * i / 8),
            119 + 2.8 * math.sin(math.pi * i / 8)) for i in range(9)]
    stroke(pts, OUT, M_BODY, 2)
door = [(124.5, 131), (124.5, 126.5)] + \
       [(128 + 3.5 * math.cos(math.pi - math.pi * i / 12),
         126.5 - 2.5 * math.sin(math.pi * i / 12)) for i in range(13)] + \
       [(131.5, 131)]
di.line(door, fill=OUT, width=2)

# ---- claw toes v25 (D2): 3+3 tapered claw ticks grouped under
# the two foot positions (centres x120 / x136) with a clear centre
# gap (x125.2..130.8), short and claw-like at the bottom edge
# (v24's six evenly spaced stripes read as a vent/comb). FOOT mask
# so they travel with the stepping cap.
for x in (116, 120, 124, 132, 136, 140):
    claw = [(x - 1.0, 143.5), (x + 1.0, 143.5), (x, 150.5)]
    poly(claw, OUT, M_FOOT)
# ---- claw separation ticks inside the arm nubs v25 (ARM): two
# horizontal ticks dividing each nub tip into three claw fingers,
# visible on the tint nub interior.
for pts in [[(94, 106), (98, 106)], [(94, 110), (98, 110)],
            [(157, 106), (161, 106)], [(157, 110), (161, 110)]]:
    stroke(pts, OUT, M_ARM, 1)

# ---- measure + emit ----
pxa = np.asarray(idx); pma = np.asarray(msk)
_lab, _n = ndimage.label(pma != M_NONE, structure=np.ones((3, 3), int))
_sizes = sorted(ndimage.sum(pma != M_NONE, _lab, range(1, _n + 1)).tolist(),
                reverse=True)
print(f"mask components: {_n} sizes {_sizes[:4]}")
assert _n == 1, "rest capture must be one connected silhouette"
ys, xs = np.nonzero(pma != M_NONE)
x0, x1, y0, y1 = xs.min() - 4, xs.max() + 4, ys.min() - 2, ys.max() + 2
rw, rh = x1 - x0 + 1, y1 - y0 + 1
print(f"bbox x {xs.min()}..{xs.max()} y {ys.min()}..{ys.max()} "
      f"({xs.max()-xs.min()+1}x{ys.max()-ys.min()+1}) crop {rw}x{rh} "
      f"ox={x0} oy={y0} figure px={len(xs)}")
for _m, _name in [(M_BODY, "BODY"), (M_ARM, "ARM"), (M_FOOT, "FOOT"),
                  (M_FACE, "FACE"), (M_EAR, "EAR")]:
    print(f"mask {_name}: {int((pma == _m).sum())} px")
# measured geometry for the likeness scorecard (frame silhouette)
for _y in (86, 94, 104, 116, 128, 140, 150):
    _row = np.nonzero(union[_y])[0]
    print(f"frame row y{_y}: x{_row.min()}..{_row.max()} w={_row.max()-_row.min()+1}")


def centroid(mask, label):
    yy, xx = np.nonzero(mask)
    print(f"{label}: n={len(xx)} centroid ({xx.mean():.1f}, {yy.mean():.1f}) "
          f"x {xx.min()}..{xx.max()} y {yy.min()}..{yy.max()}")
    return [round(float(xx.mean()), 1), round(float(yy.mean()), 1)]


eye_l = centroid((pxa == IRIS) & (np.arange(W)[None, :] < 128) &
                 (np.arange(H)[:, None] < 90), "eye_l")
eye_r = centroid((pxa == IRIS) & (np.arange(W)[None, :] >= 128) &
                 (np.arange(H)[:, None] < 90), "eye_r")
grin = centroid((pxa == OUT) & (np.arange(H)[:, None] >= 86) &
                (np.arange(H)[:, None] <= 100) &
                (np.arange(W)[None, :] >= 107) &
                (np.arange(W)[None, :] <= 149), "grin stroke")

landmarks = {
    "bbox": [int(xs.min()), int(xs.max()), int(ys.min()), int(ys.max())],
    "eye_l": eye_l, "eye_r": eye_r, "face_centroid": [128.0, 88.0],
    "piv_ground": [128.0, 152.5], "piv_pelvis": [128.0, 116.0],
    "piv_chest": [128.0, 101.5], "piv_neck": [128.0, 93.5],
    "piv_shl": [103.0, 105.5], "piv_shr": [153.0, 105.5],
    "nub_l": [96.3, 107.5], "nub_r": [159.3, 107.5],
    "grin_centroid": grin,
    "mouth_stamp_park": [128.0, 63.0],
    "skin_bands": {"head_end": 90.0, "chest_head_top": 102.0,
                   "chest": 110.0, "pelvis_top": 122.0,
                   "pelvis": 122.0, "root_top": 146.0},
    "floor_y": 152,
}
with open("chars/sketchy/landmarks.json", "w") as f:
    json.dump(landmarks, f, indent=2)

lines = ["/* Sketchy Mapupu rest texture (generated by make_sketchy.py; "
         "do not hand-edit).",
         " * v21: Chubby Mapupu frame capture restyled (see frame_brief_v21.md).",
         " * Texture-local coords; rest stage pos = local + (REST_OX, REST_OY). */",
         f"#define REST_W {rw}", f"#define REST_H {rh}",
         f"#define REST_OX {float(x0)}f", f"#define REST_OY {float(y0)}f"]
idxs = [int(pxa[y, x]) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
msks = [int(pma[y, x]) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
lines.append("static const uint8_t REST_IDX[REST_W * REST_H] = {" +
             ",".join(map(str, idxs)) + "};")
lines.append("static const uint8_t REST_MSK[REST_W * REST_H] = {" +
             ",".join(map(str, msks)) + "};")
open("chars/sketchy/rest_shape.h", "w").write("\n".join(lines) + "\n")

rgb = Image.new("RGB", (W, H))
rgb.putdata([PAL[int(pxa[y, x])] for y in range(H) for x in range(W)])
rgb.resize((512, 320), Image.NEAREST).save("chars/sketchy/rest_preview.png")
print("wrote chars/sketchy/rest_shape.h, landmarks.json, rest_preview.png")
