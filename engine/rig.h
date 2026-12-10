/* rig.h — generic capture-driven body engine.
 *
 * The engine is character-agnostic. A character is just data:
 *   - a rest capture (palette indices + part mask, cropped to its bbox)
 *   - a palette (32 colours, same role indices for every character)
 *   - landmarks measured off that capture (pivots, eyes, arm nubs, skin bands)
 *   - a small prop template it can pick up / toss
 * Everything else — warp, skinning, gap fill (stages 1-4), head cap,
 * face overlays, demo timeline — lives in rig_engine.c and never
 * changes when you swap characters.
 */
#pragma once
#include <stdint.h>
#include "muse_pixel.h"

enum {
    C_BG = 0, C_OUT, C_OUT2, C_BD, C_BM, C_BL, C_BH, C_RIM,
    C_SKIND, C_SKIN, C_SKINL, C_IRIS, C_IRISB, C_SHINE, C_BROW,
    C_BLUSH, C_BLUSHD, C_MOUTH, C_TONGUE, C_NOSE, C_LEAF,
    C_G0, C_G1, C_G2, C_G3, C_AURA1, C_AURA2, C_SPK, C_ACC,
    C_SHADOW, C_HEART, C_WHITE, C_COUNT,
};
enum { M_NONE, M_BODY, M_ARM, M_FOOT, M_FACE, M_EAR };

typedef struct {
    const char *name;
    const uint32_t palette[C_COUNT];   /* RGB888 per role index */
    uint32_t accent;                   /* muse_pixel_accent() return */
    /* rest capture */
    int rest_w, rest_h;
    float rest_ox, rest_oy;
    const uint8_t *rest_idx;
    const uint8_t *rest_msk;
    /* stage */
    float floor_y;
    /* pivots (stage coords) */
    float piv_ground_x, piv_ground_y;
    float piv_pelvis_x, piv_pelvis_y;
    float piv_chest_x, piv_chest_y;
    float piv_neck_x, piv_neck_y;
    float piv_shl_x, piv_shl_y, piv_shr_x, piv_shr_y;
    float nub_l_x, nub_l_y, nub_r_x, nub_r_y;
    float eye_l_x, eye_l_y, eye_r_x, eye_r_y;
    float mouth_x, mouth_y;  /* grin centre (stage coords), measured off the rest capture */
    /* skin bands (stage y): head ends, chest/head blend ends, chest ends,
     * chest/pelvis blend ends, pelvis ends, pelvis/root blend ends */
    float band_head_end, band_chest_head_end, band_chest_end;
    float band_pelvis_blend_end, band_pelvis_end, band_root_blend_end;
    /* prop: 14x6 template, '.' = empty; prop_ch maps any other char */
    const char *const *prop_rows;
    uint8_t (*prop_ch)(char c);
    /* face style: 1 = big 6x3 happy-eye arches in iris colour only
     * (the girl, owner, 2026-12-07); 0 = the classic 4x2 stamp (Mapupu). */
    int big_happy_eyes;
} rig_char_t;

void rig_set_character(const rig_char_t *ch);
int rig_census(int *out_enclosed, int *out_ncomp, int *out_max, char *detail, int dlen);
void rig_figure_stats(int *nfig, int *minx, int *miny, int *maxx, int *maxy);
const rig_char_t *rig_character(void);

extern const rig_char_t CHAR_MAPUPU;
extern const rig_char_t CHAR_GIRL;
extern const rig_char_t CHAR_ANA;
extern const rig_char_t CHAR_SKETCHY;
