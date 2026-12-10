/* Girl as a rig character: palette, rest capture (drawn by make_girl.py),
 * landmarks measured off that drawing (chars/girl/landmarks.json),
 * prop = a pink flower she picks up and tosses between hands.
 */
#include "rig.h"
#include "chars/girl/rest_shape.h"

static uint8_t prop_ch(char c)
{
    if (c == 'P') return (uint8_t)C_HEART;
    if (c == 'C') return (uint8_t)C_ACC;
    if (c == 'S') return (uint8_t)C_LEAF;
    return (uint8_t)C_OUT;
}
static const char *const PROP_ROWS[] = {
    ".....PPP......",
    "...PPPPPPP....",
    "...PPCCCPP....",
    "...PPPPPPP....",
    ".....PPP......",
    "......S.......",
};

const rig_char_t CHAR_GIRL = {
    .name = "girl",
    .palette = {
        [C_BG] = 0x000000, [C_OUT] = 0x1e2c4e, [C_OUT2] = 0x24458f,
        [C_BD] = 0x8f1d2c, [C_BM] = 0xc22e3f, [C_BL] = 0xe85a6b, [C_BH] = 0xf29aa8,
        [C_RIM] = 0xa77dff, [C_SKIND] = 0xeec39b, [C_SKIN] = 0xffdfba,
        [C_SKINL] = 0xfff0da, [C_IRIS] = 0x101c38, [C_IRISB] = 0x2f7de1,
        [C_SHINE] = 0xffffff, [C_BROW] = 0x2a1a12, [C_BLUSH] = 0xf6a49b,
        [C_BLUSHD] = 0xef8a80, [C_MOUTH] = 0x4a1f1c, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0xe23a30, [C_LEAF] = 0xff6b9d,
        [C_G0] = 0x141218, [C_G1] = 0x2e2a36, [C_G2] = 0x4a4458, [C_G3] = 0x6e6680,
        [C_AURA1] = 0x2a2060, [C_AURA2] = 0x1a1440, [C_SPK] = 0xcfe0ff,
        [C_ACC] = 0xffc9d6, [C_SHADOW] = 0x0a0a18, [C_HEART] = 0xff4f8b,
        [C_WHITE] = 0xffffff,
    },
    .accent = 0xc22e3f,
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
