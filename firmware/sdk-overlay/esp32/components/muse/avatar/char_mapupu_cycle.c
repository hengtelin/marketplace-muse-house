/* Mapupu as a cycle character: the Oct 18 merged renderer's own data,
 * lifted verbatim (FIXED[] palette, MINI_A/MINI_B sprites, GUN_ITEM).
 * With this character selected, the template must render pixel-identical
 * to the shipped firmware cycle — that is the regression gate.
 */
#include "cycle_char.h"

static const char *const MINI_A[] = {
    ".DB...GG.BD.",
    ".DB...G..BD.",
    ".DBB..G.BBD.",
    "..BBBBBBBB..",
    "..BKKKKKKB..",
    "..BKEKKEKB..",
    "..BKKNKKKB..",
    "..BKKKKKKB..",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBWWBBBB.",
    ".BBBBBBBBBB.",
    ".FF......FF.",
};
static const char *const MINI_B[] = {
    ".DB...GG.BD.",
    ".DB...G..BD.",
    ".DBB..G.BBD.",
    "..BBBBBBBB..",
    "..BKKKKKKB..",
    "..BKEKKEKB..",
    "..BKKNKKKB..",
    "..BKKKKKKB..",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBWWBBBB.",
    ".BBBBBBBBBB.",
    "...FF..FF...",
};
static const char *const GUN_ITEM[] = {
    "...HH....",
    "HHHHHHHHH",
    "..HDHHDD.",
    "...D..DD.",
};

const cycle_char_t CYCLE_MAPUPU = {
    .name = "mapupu",
    .palette = {
        [C_BG] = 0x000000,
        [C_OUT] = 0x1e2c4e, [C_OUT2] = 0x24458f,
        [C_BD] = 0x2b4fa4, [C_BM] = 0x3a63c8, [C_BL] = 0x5b84dd, [C_BH] = 0x93b5f2,
        [C_SKIND] = 0xeec39b, [C_SKIN] = 0xffdfba, [C_SKINL] = 0xfff0da,
        [C_IRIS] = 0x101c38, [C_IRISB] = 0x2f7de1, [C_SHINE] = 0xffffff,
        [C_BROW] = 0x2a4a8f, [C_BLUSH] = 0xf6a49b, [C_BLUSHD] = 0xef8a80,
        [C_MOUTH] = 0x4a1f1c, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0xe23a30, [C_LEAF] = 0x4caf6d,
        [C_SHADOW] = 0x16101f, [C_HEART] = 0xff4f8b, [C_WHITE] = 0xffffff,
    },
    .head = HEAD_EARS,
    .badge = true, .sprout = true, .nose = true, .afro = true,
    .hat_skip_ear = true, .scene_flat = false,
    .mini_a = MINI_A, .mini_b = MINI_B,
    .floor_item = GUN_ITEM, .floor_item_is_flower = false,
};
