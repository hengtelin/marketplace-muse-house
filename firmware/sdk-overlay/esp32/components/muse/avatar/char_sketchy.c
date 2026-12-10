/* Sketchy Mapupu as a rig character: palette, rest capture (drawn by
 * make_sketchy.py, 2026-12-08), landmarks
 * (chars/sketchy/landmarks.json), prop = a blue marker pen.
 *
 * FRAME REUSE v21 (2026-12-08, brief
 * sketchy_fix/frame_brief_v21.md): the owner's direction — most characters
 * reuse a standard body frame, changing only details and art style.
 * Sketchy is Mapupu drawn in blue whiteboard marker, so she reuses
 * the Chubby Mapupu frame: char_mapupu.c proportions, skeleton
 * pivots, nubs, skin bands, floor_y and the chars/mapupu capture
 * mask structure, restyled with the v20 art-style machinery. The
 * v20 custom wide pear body passed review but is superseded
 * (sources in sketchy_fix/v20_archive/, GIF byte-untouched).
 * Deviations from the source that the frame imposes (torso/hood
 * 1.02 vs 0.80, nub arms vs horizontal wings, no leg-lobe V notch,
 * narrower ears) are registered F1-F8 in the brief for the owner; the
 * frame is not distorted to hide them.
 *
 * ONE fill colour: every fill role (C_BD/C_BM/C_BL/C_BH/C_SKIND/
 * C_SKIN/C_SKINL/C_MOUTH) is the same pale tint #eef2fb — one
 * whiteboard surface for body/face/teeth/badge, as in the reference.
 * Because C_SKIN == C_MOUTH == every fill, the engine's happy-face
 * patches and grin stamp punch through invisibly — no rectangular
 * mouth stamp in the stretch. The stamp is parked in plain forehead
 * fill at mouth_x/mouth_y (128,63), clear of the face oval (top
 * y72), eyes, nose and grin, so the happy frame shows the one baked
 * grin with nose intact. (Measured grin centroid ~(127.6,93.4) is
 * in landmarks.json; phase 6 must check other mouth_x/mouth_y
 * consumers before reusing this park.)
 *
 * Landmarks are the frame's (char_mapupu.c) except the eyes and
 * band_pelvis_end (128 -> 122: with the frame band, the lean hip
 * edge at (97,128.5) sinks to y154, below the floor — Mapupu's own
 * demo does the same; ending the pure-pelvis band at 122 spreads
 * the pelvis->root blend over y122-146 and keeps the lean maxy at
 * 151, simulated and verified on the delivered GIF). The eyes: the
 * wide oval face (52x32) demands dot eyes at (115,82)/(141,82),
 * wider/higher than the frame's (118.5/136.5,89); eye landmarks sit
 * on the dots so blink/happy overlays land correctly.
 */
#include "rig.h"
#include "chars/sketchy/rest_shape.h"

static uint8_t prop_ch(char c)
{
    if (c == 'C') return (uint8_t)C_OUT;     /* marker cap, royal blue */
    if (c == 'G') return (uint8_t)C_G1;      /* barrel outline, mid blue */
    if (c == 'B') return (uint8_t)C_G1;      /* label band, mid blue (unused in v28) */
    if (c == 'L') return (uint8_t)C_G2;      /* barrel, light blue (unused in v28) */
    if (c == 'W') return (uint8_t)C_WHITE;   /* barrel, pure white (reads on the tint) */
    if (c == 'O') return (uint8_t)C_G0;      /* cap seam + nib tip, dark navy */
    if (c == 'T') return (uint8_t)C_OUT;     /* nib cone, royal; dark tip is 'O' navy */
    return (uint8_t)C_OUT;
}
/* Marker pen v28 (review round 3 D1 fix; same cols 0-8 footprint/
 * anchoring as v24-v26, every row exactly 14 chars). v26 failed
 * round 2: its cap rendered as a 1 px royal flagpole (col 0 only
 * in the middle rows, col 1 was navy seam), the navy top/bottom
 * outline rows dominated, and the nib was a square royal block --
 * a white/blue tag, not a pen. v27 (kept, not overwritten) fixed
 * the silhouette but its outline-free white barrel vanished
 * against the pale tint body when held in the right paw. v28 is
 * silhouette-first, pen-shaped inside the same footprint: the
 * whole pen is rows 1-4 only (~13x5 rig px rendered, ~2.6:1,
 * instead of v26's 13x8 stubby block with a full-height cap),
 * solid royal cap block cols 0-1 (renders 3 rig px wide, full pen
 * height), 1-col navy cap seam col 2, majority-WHITE barrel
 * cols 3-6 (white rows 2-3 render 3 rig rows; thin mid-blue
 * outline rows 1/4 render 1 rig row each and delineate the barrel
 * on both black and the tint body -- navy is only seam + tip),
 * then a stepped taper: barrel narrows at col 6 (rows 2-3 only),
 * royal nib cone col 7 (rows 2-3), dark navy tip col 8 (row 2
 * only, a point). Floor tip still x~103, clear of the feet;
 * catch/wave grip (paw bottom over prop top row) re-verified on
 * the delivered GIF unzoomed. */
static const char *const PROP_ROWS[] = {
    "..............",
    "CCOGGG........",
    "CCOWWWWTO.....",
    "CCOWWWWT......",
    "CCOGGG........",
    "..............",
};

const rig_char_t CHAR_SKETCHY = {
    .name = "sketchy",
    .palette = {
        [C_BG] = 0x000000, [C_OUT] = 0x1e40b8, [C_OUT2] = 0x3a63c8,
        [C_BD] = 0xeef2fb, [C_BM] = 0xeef2fb, [C_BL] = 0xeef2fb, [C_BH] = 0xeef2fb,
        [C_RIM] = 0xa77dff, [C_SKIND] = 0xeef2fb, [C_SKIN] = 0xeef2fb,
        [C_SKINL] = 0xeef2fb, [C_IRIS] = 0x1e40b8, [C_IRISB] = 0x2f7de1,
        [C_SHINE] = 0xffffff, [C_BROW] = 0x1e40b8, [C_BLUSH] = 0xf6a49b,
        [C_BLUSHD] = 0xef8a80, [C_MOUTH] = 0xeef2fb, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0x1e40b8, [C_LEAF] = 0x159947,
        [C_G0] = 0x142a7a, [C_G1] = 0x3a63c8, [C_G2] = 0x8fb0e8, [C_G3] = 0x1e40b8,
        [C_AURA1] = 0x2a2060, [C_AURA2] = 0x1a1440, [C_SPK] = 0xf2c020, /* v20: gold grab sparkles (royal read as blue fragments) */
        [C_ACC] = 0x159947, [C_SHADOW] = 0x0a0a18, [C_HEART] = 0x1e40b8,
        [C_WHITE] = 0xffffff,
    },
    .accent = 0x1e40b8,
    .rest_w = REST_W, .rest_h = REST_H, .rest_ox = REST_OX, .rest_oy = REST_OY,
    .rest_idx = REST_IDX, .rest_msk = REST_MSK,
    .floor_y = 152.0f,
    .piv_ground_x = 128.0f, .piv_ground_y = 152.5f,
    .piv_pelvis_x = 128.0f, .piv_pelvis_y = 116.0f,
    .piv_chest_x = 128.0f, .piv_chest_y = 101.5f,
    .piv_neck_x = 128.0f, .piv_neck_y = 93.5f,
    .piv_shl_x = 103.0f, .piv_shl_y = 105.5f,
    .piv_shr_x = 153.0f, .piv_shr_y = 105.5f,
    .nub_l_x = 96.3f, .nub_l_y = 107.5f,
    .nub_r_x = 159.3f, .nub_r_y = 107.5f,
    .eye_l_x = 115.0f, .eye_l_y = 82.0f,    /* measured dots; frame eyes 118.5/136.5,89 */
    .eye_r_x = 141.0f, .eye_r_y = 82.0f,
    .mouth_x = 128.0f, .mouth_y = 63.0f,    /* stamp parked in forehead fill */
    .band_head_end = 90.0f, .band_chest_head_end = 102.0f, .band_chest_end = 110.0f,
    .band_pelvis_blend_end = 122.0f, .band_pelvis_end = 122.0f, /* frame 128: lean hip edge sank to y154 */ .band_root_blend_end = 146.0f,
    .prop_rows = PROP_ROWS, .prop_ch = prop_ch,
    .big_happy_eyes = 1,
};
