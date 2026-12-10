"""Draw Ana Bear at rest on the 256x160 rig stage, then emit
chars/ana/rest_shape.h (palette indices + part mask, cropped to the figure
bbox) and chars/ana/landmarks.json (measured pivots / skin bands).

Ana Bear: a female bear with blond hair (owner, 2026-12-07); a polar bear
since v3. Design defaults:
- white polar-bear fur body (slightly off-white, light-grey shading),
  cream muzzle and belly-area chin light,
  round bear ears on top of the head, small round nose in a lighter
  warm brown, bead eyes (no white dot), big smiley eyes for the
  happy face, blond eyebrows (same golden blond as her hair).
- Blond hair: shoulder-length, straight, one colour (G1 golden blond),
  smooth rounded top, straight bangs across the forehead just above
  the brows (echoes the girl's approved bob logic, but longer — sides
  to the shoulders, not the chin). No accessories.
- Dress: soft pink A-line with a white collar (girl is red, Mapupu
  is blue). Arms/legs fur-coloured, brown shoes with white sock tops.
- Prop: a honey pot (amber jar, wooden lid, dipper stick, honey drip).

Palette indices follow the generic rig enum (same order as Rig2):
0 BG, 1 OUT, 2 OUT2, 3 BD, 4 BM, 5 BL, 6 BH, 7 RIM, 8 SKIND, 9 SKIN,
10 SKINL, 11 IRIS, 12 IRISB, 13 SHINE, 14 BROW, 15 BLUSH, 16 BLUSHD,
17 MOUTH, 18 TONGUE, 19 NOSE, 20 LEAF, 21 G0, 22 G1, 23 G2, 24 G3,
25 AURA1, 26 AURA2, 27 SPK, 28 ACC, 29 SHADOW, 30 HEART, 31 WHITE
Ana meanings: BD/BM/BL/BH = dress dark rose/pink/light/pale; SKIN =
off-white polar fur, SKIND = light-grey fur shading, SKINL = cream
(muzzle / chin light), inner ears are BLUSH pink; G0 = dark brown (shoes),
G1 = golden blond hair; LEAF = dipper stick; ACC = wooden lid;
HEART = honey amber; SPK = honey drip.
Masks: 0 NONE, 1 BODY, 2 ARM, 3 FOOT, 4 FACE, 5 EAR(=hair + bear ears,
head bone).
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
    BG: (0, 0, 0), OUT: (0x2e, 0x1c, 0x0e), OUT2: (0x4a, 0x2e, 0x16),
    BD: (0x9c, 0x2a, 0x4a), BM: (0xe8, 0x5a, 0x8a), BL: (0xf2, 0x8a, 0xb0), BH: (0xf9, 0xc2, 0xd4),
    RIM: (0xa7, 0x7d, 0xff), SKIND: (0xd2, 0xd4, 0xd8), SKIN: (0xf4, 0xf1, 0xe8),
    SKINL: (0xff, 0xe8, 0xc8), IRIS: (0x1a, 0x0f, 0x08), IRISB: (0x2f, 0x7d, 0xe1),
    SHINE: (255, 255, 255), BROW: (0xd9, 0xa4, 0x41), BLUSH: (0xf6, 0xa4, 0x9b),
    BLUSHD: (0xef, 0x8a, 0x80), MOUTH: (0x4a, 0x1f, 0x1c), TONGUE: (0xef, 0x71, 0x86),
    NOSE: (0x8a, 0x5a, 0x2e), LEAF: (0x6a, 0x44, 0x20),
    G0: (0x5a, 0x3a, 0x1a), G1: (0xd9, 0xa4, 0x41), G2: (0xf2, 0xc9, 0x6b), G3: (0x8a, 0x6a, 0x2a),
    AURA1: (0x2a, 0x20, 0x60), AURA2: (0x1a, 0x14, 0x40), SPK: (0xf2, 0xc0, 0x20),
    ACC: (0xb0, 0x7a, 0x3e), SHADOW: (0x14, 0x10, 0x08), HEART: (0xe0, 0x9a, 0x1f),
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

# --- hair: ONE blond mass, shoulder-length, one colour (G1) ---
# Smooth rounded top (one large ellipse), straight sides down to the
# shoulders, blunt ends. Same lesson as the girl's approved bob: one
# silhouette, one colour, no clips / strands / accessories.
ell([94, 40, 162, 104], G1, M_EAR)
rect([94, 60, 162, 92], G1, M_EAR)
ell([92, 66, 110, 112], G1, M_EAR)  # side hair, left (to the shoulder)
ell([146, 66, 164, 112], G1, M_EAR)  # side hair, right

# --- legs: fur, then shoes (feet, planted) ---
rect([116, 136, 126, 151], SKIN, M_BODY)
rect([130, 136, 140, 151], SKIN, M_BODY)
# fur shading: light-grey strip on the outer side of each visible leg
# (y141-147, below the dress hem at y136-140, above the shoes)
rect([123, 141, 126, 147], SKIND, M_BODY)
rect([137, 141, 140, 147], SKIND, M_BODY)
rect([114, 148, 128, 154], G0, M_FOOT)
rect([128, 148, 142, 154], G0, M_FOOT)
rect([114, 148, 128, 150], WHITE, M_FOOT)  # sock tops (both shoes, same)
rect([128, 148, 142, 150], WHITE, M_FOOT)

# --- dress: A-line, soft pink ---
poly([(104, 102), (152, 102), (160, 140), (96, 140)], BM, M_BODY)
poly([(104, 102), (152, 102), (156, 124), (100, 124)], BL, M_BODY)
rect([96, 136, 160, 140], BD, M_BODY)  # hem
rect([122, 102, 134, 112], WHITE, M_BODY)  # collar
# dress shading / buttons
rect([126, 114, 130, 118], BD, M_BODY)
rect([126, 122, 130, 126], BD, M_BODY)
rect([126, 130, 130, 134], BD, M_BODY)

# --- arms: pink sleeves + fur forearms, nubs at the sides ---
# left arm: shoulder (104,104) -> nub (98,112)
poly([(100, 102), (110, 102), (106, 112), (98, 112)], BM, M_ARM)
ell([94, 108, 104, 118], SKIN, M_ARM)
rect([97, 113, 101, 116], SKIND, M_ARM)  # fur shading, lower forearm
# right arm
poly([(146, 102), (156, 102), (158, 112), (150, 112)], BM, M_ARM)
ell([152, 108, 162, 118], SKIN, M_ARM)
rect([155, 113, 159, 116], SKIND, M_ARM)  # fur shading, lower forearm

# --- neck + face (fur) ---
rect([121, 94, 135, 104], SKIN, M_FACE)
ell([106, 60, 150, 98], SKIN, M_FACE)
rect([106, 62, 150, 96], SKIN, M_FACE)
ell([108, 88, 148, 100], SKINL, M_FACE)  # chin light
# v4: the light-grey strip that used to sit here (x144-147, y71-82)
# read as a strange vertical line on the forehead, so it is gone —
# the face is plain off-white fur, defined by the hairline, the
# muzzle and the outline.
# --- muzzle: cream, wide and rounded around the nose/mouth ---
ell([112, 82, 144, 100], SKINL, M_FACE)
rect([112, 84, 144, 98], SKINL, M_FACE)

# --- bangs: the only forehead work — one straight fringe ---
# A hair rect across the forehead, bottom edge straight at y68,
# just above the brows at y72. Its top is inside the back-hair ellipse,
# so the top stays the smooth arc, not a flat box.
rect([104, 56, 152, 68], G1, M_EAR)

# --- bear ears: round, on top of the hair (drawn after it, so they
# read as ears poking out of the hair, not hidden behind it). Same
# M_EAR bone as the hair, so they move with the head as one piece. ---
ell([100, 34, 118, 52], SKIN, M_EAR)
ell([138, 34, 156, 52], SKIN, M_EAR)
rect([104, 47, 107, 50], SKIND, M_EAR)  # fur shading, bottom of left ear
rect([149, 47, 152, 50], SKIND, M_EAR)  # fur shading, bottom of right ear
ell([105, 39, 113, 47], BLUSH, M_EAR)  # inner ear, left (soft pink, reads on white fur)
ell([143, 39, 151, 47], BLUSH, M_EAR)  # inner ear, right

# --- face features ---
# brows
rect([114, 72, 122, 74], BROW, M_FACE)
rect([134, 72, 142, 74], BROW, M_FACE)
# eyes: dark beads, no white dot (same as the girl)
ell([115, 78, 122, 85], IRIS, M_FACE)
ell([134, 78, 141, 85], IRIS, M_FACE)
# blush (on the fur cheeks, just outside the muzzle)
ell([109, 86, 115, 90], BLUSH, M_FACE)
ell([141, 86, 147, 90], BLUSH, M_FACE)
# nose + mouth (on the cream muzzle) — nose is a round ellipse in a
# lighter warm brown (#8A5A2E), not the old dark rectangle
ell([124, 84, 132, 89], NOSE, M_FACE)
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

# measured mouth centroid (MOUTH pixels only, not the tongue)
mx = [x for y in range(H) for x in range(W) if px[x, y] == MOUTH]
my = [y for y in range(H) for x in range(W) if px[x, y] == MOUTH]
print(f"mouth x {min(mx)}..{max(mx)} y {min(my)}..{max(my)} centroid ({sum(mx)/len(mx):.1f}, {sum(my)/len(my):.1f})")

# landmarks, measured off the drawing (stage coords; same skeleton as
# the girl — same pivots, eyes, bands, floor)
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
with open("chars/ana/landmarks.json", "w") as f:
    json.dump(landmarks, f, indent=2)

# emit rest_shape.h in the same format as the girl's
lines = []
lines.append("/* Ana Bear rest texture (generated by make_ana.py; do not hand-edit).")
lines.append(" * Texture-local coords; rest stage pos = local + (REST_OX, REST_OY). */")
lines.append(f"#define REST_W {rw}")
lines.append(f"#define REST_H {rh}")
lines.append(f"#define REST_OX {float(x0)}f")
lines.append(f"#define REST_OY {float(y0)}f")
idxs = [px[x, y] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
msks = [pm[x, y] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
lines.append("static const uint8_t REST_IDX[REST_W * REST_H] = {" + ",".join(map(str, idxs)) + "};")
lines.append("static const uint8_t REST_MSK[REST_W * REST_H] = {" + ",".join(map(str, msks)) + "};")
open("chars/ana/rest_shape.h", "w").write("\n".join(lines) + "\n")

# preview still
rgb = Image.new("RGB", (W, H))
rgb.putdata([PAL[px[x, y]] for y in range(H) for x in range(W)])
rgb = rgb.resize((512, 320), Image.NEAREST)
rgb.save("chars/ana/rest_preview.png")
print("wrote chars/ana/rest_shape.h, landmarks.json, rest_preview.png")
