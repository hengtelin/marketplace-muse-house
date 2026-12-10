/* Mapupu as a rig character: palette, rest capture, landmarks, prop (gun).
 * Landmarks measured off the t=24.2s walk-home capture (see memory 2026-10-22).
 */
#include "rig.h"
#include "chars/mapupu/rest_shape.h"

static uint8_t prop_ch(char c) { return c == 'H' ? (uint8_t)C_BH : (uint8_t)C_OUT; }
static const char *const PROP_ROWS[] = {
    "....HH........",
    "..HHHHHHHHHH..",
    ".HHHHHHHHHHHH.",
    ".HHH..HH..HHH.",
    "..HH..HH......",
    "..HH..HH......",
};

const rig_char_t CHAR_MAPUPU = {
    .name = "mapupu",
    .palette = {
        [C_BG] = 0x000000, [C_OUT] = 0x1e2c4e, [C_OUT2] = 0x24458f,
        [C_BD] = 0x2b4fa4, [C_BM] = 0x3a63c8, [C_BL] = 0x5b84dd, [C_BH] = 0x93b5f2,
        [C_RIM] = 0xa77dff, [C_SKIND] = 0xeec39b, [C_SKIN] = 0xffdfba,
        [C_SKINL] = 0xfff0da, [C_IRIS] = 0x101c38, [C_IRISB] = 0x2f7de1,
        [C_SHINE] = 0xffffff, [C_BROW] = 0x2a4a8f, [C_BLUSH] = 0xf6a49b,
        [C_BLUSHD] = 0xef8a80, [C_MOUTH] = 0x4a1f1c, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0xe23a30, [C_LEAF] = 0x4caf6d,
        [C_G0] = 0xf4e8ff, [C_G1] = 0xc7a4ff, [C_G2] = 0x9a6bff, [C_G3] = 0x5b3fd9,
        [C_AURA1] = 0x2a2060, [C_AURA2] = 0x1a1440, [C_SPK] = 0xcfe0ff,
        [C_ACC] = 0xffc9d6, [C_SHADOW] = 0x0a0a18, [C_HEART] = 0xff4f8b,
        [C_WHITE] = 0xffffff,
    },
    .accent = 0x3a63c8,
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
    .eye_l_x = 118.5f, .eye_l_y = 89.0f,
    .eye_r_x = 136.5f, .eye_r_y = 89.0f,
    .mouth_x = 128.0f, .mouth_y = 95.5f,  /* the long-standing hardcoded grin spot — unchanged */
    .band_head_end = 90.0f, .band_chest_head_end = 102.0f, .band_chest_end = 110.0f,
    .band_pelvis_blend_end = 122.0f, .band_pelvis_end = 128.0f, .band_root_blend_end = 146.0f,
    .prop_rows = PROP_ROWS, .prop_ch = prop_ch,
    .big_happy_eyes = 0,   /* classic 4x2 happy-eye stamp */
};
