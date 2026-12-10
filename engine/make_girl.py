"""Draw the girl character at rest on the 256x160 rig stage, then emit
chars/girl/rest_shape.h (palette indices + part mask, cropped to the figure
bbox) and chars/girl/landmarks.json (measured pivots / skin bands).

Palette indices follow the generic rig enum (same order as Rig2):
0 BG, 1 OUT, 2 OUT2, 3 BD, 4 BM, 5 BL, 6 BH, 7 RIM, 8 SKIND, 9 SKIN,
10 SKINL, 11 IRIS, 12 IRISB, 13 SHINE, 14 BROW, 15 BLUSH, 16 BLUSHD,
17 MOUTH, 18 TONGUE, 19 NOSE, 20 LEAF, 21 G0, 22 G1, 23 G2, 24 G3,
25 AURA1, 26 AURA2, 27 SPK, 28 ACC, 29 SHADOW, 30 HEART, 31 WHITE
Girl meanings: BD/BM/BL/BH = dress dark/red/light/pale; G0/G1/G2 = hair
dark/mid/light; LEAF = ribbon pink; ACC = hair clip; SPK = sparkle.
Masks: 0 NONE, 1 BODY, 2 ARM, 3 FOOT, 4 FACE, 5 EAR(=hair, head bone).
"""
import json
from PIL import Image, ImageDraw

W, H = 256, 160
BG, OUT, OUT2, BD, BM, BL, BH, RIM = 0, 1, 2, 3, 4, 5, 6, 7
SKIND, SKIN, SKINL, IRIS, IRISB, SHINE, BROW = 8, 9, 10, 11, 12, 13, 14
BLUSH, BLUSHD, MOUTH, TONGUE, NOSE, LEAF = 15, 16, 17, 18, 19, 20
G0, G1, G2, G3, AURA1, AURA2, SPK, ACC, SHADOW, HEART, WHITE = 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
M_NONE, M_BODY, M_ARM, M_FOOT, M_FACE, M_EAR = 0, 1, 2, 3, 4, 5

PAL = {
    BG: (0, 0, 0), OUT: (0x1e, 0x2c, 0x4e), OUT2: (0x24, 0x45, 0x8f),
    BD: (0x8f, 0x1d, 0x2c), BM: (0xc2, 0x2e, 0x3f), BL: (0xe8, 0x5a, 0x6b), BH: (0xf2, 0x9a, 0xa8),
    RIM: (0xa7, 0x7d, 0xff), SKIND: (0xee, 0xc3, 0x9b), SKIN: (0xff, 0xdf, 0xba),
    SKINL: (0xff, 0xf0, 0xda), IRIS: (0x10, 0x1c, 0x38), IRISB: (0x2f, 0x7d, 0xe1),
    SHINE: (255, 255, 255), BROW: (0x2a, 0x1a, 0x12), BLUSH: (0xf6, 0xa4, 0x9b),
    BLUSHD: (0xef, 0x8a, 0x80), MOUTH: (0x4a, 0x1f, 0x1c), TONGUE: (0xef, 0x71, 0x86),
    NOSE: (0xe2, 0x3a, 0x30), LEAF: (0xff, 0x6b, 0x9d),
    G0: (0x14, 0x12, 0x18), G1: (0x2e, 0x2a, 0x36), G2: (0x4a, 0x44, 0x58), G3: (0x6e, 0x66, 0x80),
    AURA1: (0x2a, 0x20, 0x60), AURA2: (0x1a, 0x14, 0x40), SPK: (0xcf, 0xe0, 0xff),
    ACC: (0xff, 0xc9, 0xd6), SHADOW: (0x0a, 0x0a, 0x18), HEART: (0xff, 0x4f, 0x8b),
    WHITE: (255, 255, 255),
}

idx = Image.new("L", (W, H), BG)
msk = Image.new("L", (W, H), M_NONE)
di = ImageDraw.Draw(idx)
dm = ImageDraw.Draw(msk)

def ell(box, c, m):
    di.ellipse(box, fill=c); dm.ellipse(box, fill=m)
def rect(box, c, m):
    di.rectangle(box, fill=c); dm.rectangle(box, fill=m)
def poly(pts, c, m):
    di.polygon(pts, fill=c); dm.polygon(pts, fill=m)

# --- hair: ONE simple bob, per the subagent review (2026-12-06) ---
# Reference: short black bob with straight bangs, no part, no accessories.
# One silhouette, one colour (G0): smooth shallow arc on top, straight
# sides to the jaw, blunt ends tapering slightly inward at the chin.
# Smooth corners: the bob is one large ellipse, so top and bottom
# corners are curves, not square rect corners. The rect's corners sit
# inside the ellipse, so they never show on the silhouette.
# Side hair is back (owner, 2026-12-06): lower side ellipses framing the
# face down to the chin, same colour, merged into the bob.
ell([92, 42, 164, 104], G0, M_EAR)
rect([94, 60, 162, 90], G0, M_EAR)
ell([92, 68, 110, 102], G0, M_EAR)  # side hair, left
ell([146, 68, 164, 102], G0, M_EAR)  # side hair, right
# no hair clips / highlight strands (removed 2026-12-05 at the owner's request)

# --- legs: skin, then shoes (feet, planted) ---
rect([116, 136, 126, 151], SKIN, M_BODY)
rect([130, 136, 140, 151], SKIN, M_BODY)
rect([114, 148, 128, 154], G0, M_FOOT)
rect([128, 148, 142, 154], G0, M_FOOT)
rect([114, 148, 128, 150], WHITE, M_FOOT)  # sock tops (both shoes, same)
rect([128, 148, 142, 150], WHITE, M_FOOT)

# --- dress: A-line, red ---
poly([(104, 102), (152, 102), (160, 140), (96, 140)], BM, M_BODY)
poly([(104, 102), (152, 102), (156, 124), (100, 124)], BL, M_BODY)
rect([96, 136, 160, 140], BD, M_BODY)  # hem
rect([122, 102, 134, 112], WHITE, M_BODY)  # collar
# dress shading / buttons
rect([126, 114, 130, 118], BD, M_BODY)
rect([126, 122, 130, 126], BD, M_BODY)
rect([126, 130, 130, 134], BD, M_BODY)

# --- arms: red sleeves + skin forearms, nubs at the sides ---
# left arm: shoulder (104,104) -> nub (98,112)
poly([(100, 102), (110, 102), (106, 112), (98, 112)], BM, M_ARM)
ell([94, 108, 104, 118], SKIN, M_ARM)
# right arm
poly([(146, 102), (156, 102), (158, 112), (150, 112)], BM, M_ARM)
ell([152, 108, 162, 118], SKIN, M_ARM)

# --- neck + face ---
rect([121, 94, 135, 104], SKIN, M_FACE)
ell([106, 60, 150, 98], SKIN, M_FACE)
rect([106, 62, 150, 96], SKIN, M_FACE)
ell([108, 88, 148, 100], SKINL, M_FACE)  # chin light
# --- bangs: the only forehead work — one straight fringe ---
# A hair rect across the forehead, bottom edge straight at y68-70,
# just above the brows at y72. Its top is inside the back-hair ellipse,
# so the top stays the smooth arc, not a flat box.
rect([104, 58, 152, 70], G0, M_EAR)
# no hair band / ribbon clip (removed 2026-12-05 at the owner's request)

# --- face features ---
# brows
rect([114, 72, 122, 74], BROW, M_FACE)
rect([134, 72, 142, 74], BROW, M_FACE)
# eyes: dark beads, no white dot (owner, 2026-12-07: drop the glint)
ell([115, 78, 122, 85], IRIS, M_FACE)
ell([134, 78, 141, 85], IRIS, M_FACE)
# blush
ell([110, 86, 116, 90], BLUSH, M_FACE)
ell([140, 86, 146, 90], BLUSH, M_FACE)
# nose + mouth
rect([127, 86, 129, 88], NOSE, M_FACE)
rect([123, 91, 133, 92], MOUTH, M_FACE)
rect([125, 92, 131, 93], TONGUE, M_FACE)

# --- outline: darken the silhouette edge (1px, where figure meets bg) ---
px = idx.load(); pm = msk.load()
for y in range(1, H - 1):
    for x in range(1, W - 1):
        if pm[x, y] != M_NONE:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                if pm[x + dx, y + dy] == M_NONE:
                    # keep face interior features, only outline the outer edge
                    if px[x, y] in (G0, G1, BM, BL, SKIN, SKIND):
                        px[x, y] = OUT
                    break

# crop to bbox
pts = [(x, y) for y in range(H) for x in range(W) if pm[x, y] != M_NONE]
x0 = min(x for x, y in pts) - 4; x1 = max(x for x, y in pts) + 4
y0 = min(y for x, y in pts) - 2; y1 = max(y for x, y in pts) + 2
rw, rh = x1 - x0 + 1, y1 - y0 + 1
print(f"bbox x {x0+4}..{x1-4} y {y0+2}..{y1-2}  crop {rw}x{rh} ox={x0} oy={y0}  figure px={len(pts)}")

# landmarks, measured off the drawing (stage coords)
landmarks = {
    "bbox": [x0 + 4, x1 - 4, y0 + 2, y1 - 2],
    "eye_l": [118.5, 81.5], "eye_r": [137.5, 81.5], "face_centroid": [128.0, 80.0],
    "piv_ground": [128.0, 152.5], "piv_pelvis": [128.0, 118.0],
    "piv_chest": [128.0, 106.0], "piv_neck": [128.0, 97.0],
    "piv_shl": [104.0, 106.0], "piv_shr": [152.0, 106.0],
    "nub_l": [99.0, 113.0], "nub_r": [157.0, 113.0],
    "skin_bands": {"head_end": 92.0, "chest_head_top": 100.0, "chest": 112.0,
                   "pelvis_top": 124.0, "pelvis": 130.0, "root_top": 146.0},
    "floor_y": 152,
}
with open("chars/girl/landmarks.json", "w") as f:
    json.dump(landmarks, f, indent=2)

# emit rest_shape.h in the same format as Mapupu's
lines = []
lines.append("/* Girl rest texture (generated by make_girl.py; do not hand-edit).")
lines.append(" * Texture-local coords; rest stage pos = local + (REST_OX, REST_OY). */")
lines.append(f"#define REST_W {rw}")
lines.append(f"#define REST_H {rh}")
lines.append(f"#define REST_OX {float(x0)}f")
lines.append(f"#define REST_OY {float(y0)}f")
idxs = [px[x, y] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
msks = [pm[x, y] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
lines.append("static const uint8_t REST_IDX[REST_W * REST_H] = {" + ",".join(map(str, idxs)) + "};")
lines.append("static const uint8_t REST_MSK[REST_W * REST_H] = {" + ",".join(map(str, msks)) + "};")
open("chars/girl/rest_shape.h", "w").write("\n".join(lines) + "\n")

# preview still
rgb = Image.new("RGB", (W, H))
rgb.putdata([PAL[px[x, y]] for y in range(H) for x in range(W)])
rgb = rgb.resize((512, 320), Image.NEAREST)
rgb.save("chars/girl/rest_preview.png")
print("wrote chars/girl/rest_shape.h, landmarks.json, rest_preview.png")
