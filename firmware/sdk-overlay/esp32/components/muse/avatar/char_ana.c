/* Ana Bear as a rig character: palette, rest capture (drawn by make_ana.py),
 * landmarks measured off that drawing (chars/ana/landmarks.json),
 * prop = a honey pot she picks up and tosses between hands.
 * A polar bear since v3: white off-white fur, light-grey shading.
 */
#include "rig.h"
#include "chars/ana/rest_shape.h"

static uint8_t prop_ch(char c)
{
    if (c == 'P') return (uint8_t)C_HEART;   /* honey amber pot */
    if (c == 'C') return (uint8_t)C_ACC;     /* wooden lid */
    if (c == 'S') return (uint8_t)C_LEAF;    /* dipper stick */
    if (c == 'D') return (uint8_t)C_SPK;     /* honey drip */
    return (uint8_t)C_OUT;
}
static const char *const PROP_ROWS[] = {
    "......S.......",
    ".....CCC......",
    "...CCCCCCC....",
    "..PPPPPPPPP...",
    "..PPPPPPPPD...",
    "...PPPPPPP....",
};

const rig_char_t CHAR_ANA = {
    .name = "ana",
    .palette = {
        [C_BG] = 0x000000, [C_OUT] = 0x2e1c0e, [C_OUT2] = 0x4a2e16,
        [C_BD] = 0x9c2a4a, [C_BM] = 0xe85a8a, [C_BL] = 0xf28ab0, [C_BH] = 0xf9c2d4,
        [C_RIM] = 0xa77dff, [C_SKIND] = 0xd2d4d8, [C_SKIN] = 0xf4f1e8,
        [C_SKINL] = 0xffe8c8, [C_IRIS] = 0x1a0f08, [C_IRISB] = 0x2f7de1,
        [C_SHINE] = 0xffffff, [C_BROW] = 0xd9a441, [C_BLUSH] = 0xf6a49b,
        [C_BLUSHD] = 0xef8a80, [C_MOUTH] = 0x4a1f1c, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0x8a5a2e, [C_LEAF] = 0x6a4420,
        [C_G0] = 0x5a3a1a, [C_G1] = 0xd9a441, [C_G2] = 0xf2c96b, [C_G3] = 0x8a6a2a,
        [C_AURA1] = 0x2a2060, [C_AURA2] = 0x1a1440, [C_SPK] = 0xf2c020,
        [C_ACC] = 0xb07a3e, [C_SHADOW] = 0x141008, [C_HEART] = 0xe09a1f,
        [C_WHITE] = 0xffffff,
    },
    .accent = 0xe85a8a,
    .rest_w = REST_W, .rest_h = REST_H, .rest_ox = REST_OX, .rest_oy = REST_OY,
    .rest_idx = REST_IDX, .rest_msk = REST_MSK,
    .floor_y = 152.0f,
    .piv_ground_x = 128.0f, .piv_ground_y = 152.5f,
    .piv_pelvis_x = 128.0f, .piv_pelvis_y = 118.0f,
    .piv_chest_x = 128.0f, .piv_chest_y = 106.0f,
    .piv_neck_x = 128.0f, .piv_neck_y = 97.0f,
    .piv_shl_x = 104.0f, .piv_shl_y = 106.0f,
    .piv_shr_x = 152.0f, .piv_shr_y = 106.0f,
    .nub_l_x = 99.0f, .nub_l_y = 113.0f,
    .nub_r_x = 157.0f, .nub_r_y = 113.0f,
    .eye_l_x = 118.5f, .eye_l_y = 81.5f,
    .eye_r_x = 137.5f, .eye_r_y = 81.5f,
    .mouth_x = 128.0f, .mouth_y = 91.5f,  /* measured mouth centroid (128.0, 91.3) */
    .band_head_end = 92.0f, .band_chest_head_end = 100.0f, .band_chest_end = 112.0f,
    .band_pelvis_blend_end = 124.0f, .band_pelvis_end = 130.0f, .band_root_blend_end = 146.0f,
    .prop_rows = PROP_ROWS, .prop_ch = prop_ch,
    .big_happy_eyes = 1,
};
