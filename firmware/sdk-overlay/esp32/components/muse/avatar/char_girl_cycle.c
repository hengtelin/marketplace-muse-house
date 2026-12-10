/* The girl as a cycle character (v12 look: simple black bob with straight
 * bangs, side hair to the chin, red A-line dress, black shoes).
 *
 * Palette: dress reds and dark brows from rig-generic's CHAR_GIRL
 * (~/workspace/engine/char_girl.c); everything the scene art shares
 * is kept at Mapupu's values so the Mario/Slug worlds don't change colour
 * (C_LEAF green for pipes/grass, C_SKIN cream, C_NOSE red, C_OUT navy).
 * Hair is C_SHADOW (near-black 0x141218, her rig G0) — C_G0..C_G3 are the
 * mode glow ramp and are overwritten every frame, so they can't hold hair.
 * C_BD/C_BL/C_BH are overridden back to Mapupu blues inside scenes
 * (tank hull, sandbags); C_BM stays the character's — the mini's dress.
 *
 * Mini sprites: same 12x14 spr_ch() alphabet as Mapupu's, redrawn as the
 * girl — 'D' hair cap + bangs + side hair, 'K' face with 'E' eyes,
 * 'B' red dress, 'F' black shoes. Two walk frames, feet row only.
 * Floor item: her pink flower (red petals 'N', yellow centre 'Y' — the
 * Slug scene already overrides C_TONGUE to yellow — green stem 'G').
 */
#include "cycle_char.h"

static const char *const MINI_A[] = {
    "..DDDDDDDD..",
    ".DDDDDDDDDD.",
    ".DDDDDDDDDD.",
    ".DKKKKKKKKD.",
    ".DKEKKKEKDD.",
    ".DKKKKKKKKD.",
    ".DBBBBBBBBD.",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".FF......FF.",
};
static const char *const MINI_B[] = {
    "..DDDDDDDD..",
    ".DDDDDDDDDD.",
    ".DDDDDDDDDD.",
    ".DKKKKKKKKD.",
    ".DKEKKKEKDD.",
    ".DKKKKKKKKD.",
    ".DBBBBBBBBD.",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    "...FF..FF...",
};
static const char *const FLOWER_ITEM[] = {
    ".NN.NN...",
    "NNNNNNN..",
    "..NNYNN..",
    "....G....",
};

const cycle_char_t CYCLE_GIRL = {
    .name = "girl",
    .palette = {
        [C_BG] = 0x000000,
        [C_OUT] = 0x1e2c4e, [C_OUT2] = 0x24458f,
        [C_BD] = 0x8f1d2c, [C_BM] = 0xc22e3f, [C_BL] = 0xe85a6b, [C_BH] = 0xf29aa8,
        [C_SKIND] = 0xeec39b, [C_SKIN] = 0xffdfba, [C_SKINL] = 0xfff0da,
        [C_IRIS] = 0x101c38, [C_IRISB] = 0x2f7de1, [C_SHINE] = 0xffffff,
        [C_BROW] = 0x2a1a12, [C_BLUSH] = 0xf6a49b, [C_BLUSHD] = 0xef8a80,
        [C_MOUTH] = 0x4a1f1c, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0xe23a30, [C_LEAF] = 0x4caf6d,
        [C_SHADOW] = 0x141218, [C_HEART] = 0xff4f8b, [C_WHITE] = 0xffffff,
    },
    .head = HEAD_BOB,
    .badge = false, .sprout = false, .nose = false, .afro = false,
    .hat_skip_ear = false, .scene_flat = true,
    .mini_a = MINI_A, .mini_b = MINI_B,
    .floor_item = FLOWER_ITEM, .floor_item_is_flower = true,
};
