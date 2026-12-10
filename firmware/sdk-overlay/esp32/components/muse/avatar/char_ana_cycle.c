/* Ana Bear as a cycle character (v4 look, owner-approved 2026-12-07:
 * polar bear, off-white fur, light-grey shading, cream muzzle,
 * blond hair/brows, round lighter-brown nose, pink dress, honey pot).
 *
 * Palette: dress pinks and fur tones from rig-generic's CHAR_ANA
 * (~/workspace/engine/char_ana.c); everything the scene art shares
 * is kept at Mapupu's values so the Mario/Slug worlds don't change colour
 * (C_LEAF green for pipes/grass, C_NOSE red for the bandana/mushroom/
 * guitar, C_OUT dark brown). Two rig colours have no fixed home in the
 * template palette, so they borrow SDF-only indices by RGB match in the
 * Rig2 remap (see rig_cycle.c):
 *   - rig C_NOSE (nose brown 0x8a5a2e) -> template C_IRISB: the SDF
 *     side effect is brown eyes, which is correct for a bear anyway.
 *   - rig C_G0 (shoe brown 0x5a3a1a) -> template C_BLUSHD: the SDF
 *     side effect is a brown blush shade (SDF path only, minor).
 *   - rig C_G1 (blond hair 0xd9a441) -> template C_BROW (same RGB).
 * The v4 fix removed a light-grey shading strip from the forehead —
 * the Rig2 capture carries no forehead line, and this file adds none:
 * the mini's hair is a cap across the top ('Y'), the face below it is
 * plain cream ('K').
 *
 * Mini sprites: same 12x14 spr_ch() alphabet as the girl's, redrawn as
 * Ana — round bear ears ('D' outline, 'K' fur) poking above a blond
 * hair cap ('Y', yellow in scenes), 'K' face with 'E' eyes and a 'D'
 * nose, 'B' pink dress, 'F' dark shoes. Two walk frames, feet row only.
 * Floor item: her honey pot — wooden lid ('D'), amber pot ('Y',
 * yellow in the Slug scene). In the Slug scene she picks it up and
 * fires sparkles from it (floor_item_is_honey; same behaviour as the
 * girl's flower, see fire_fx in muse_pixel_template.c).
 */
#include "cycle_char.h"

static const char *const MINI_A[] = {
    ".DD......DD.",
    ".DKD....DKD.",
    ".DYYYYYYYYD.",
    ".DYKKKKKKYD.",
    ".DYKEKKEKYD.",
    ".DYKKDDKKYD.",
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
    ".DD......DD.",
    ".DKD....DKD.",
    ".DYYYYYYYYD.",
    ".DYKKKKKKYD.",
    ".DYKEKKEKYD.",
    ".DYKKDDKKYD.",
    ".DBBBBBBBBD.",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    "...FF..FF...",
};
static const char *const HONEY_POT_ITEM[] = {
    "...DDD...",
    "..DDDDD..",
    ".YYYYYYY.",
    "..YYYYY..",
};

const cycle_char_t CYCLE_ANA = {
    .name = "ana",
    .palette = {
        [C_BG] = 0x000000,
        [C_OUT] = 0x2e1c0e, [C_OUT2] = 0x4a2e16,
        [C_BD] = 0x9c2a4a, [C_BM] = 0xe85a8a, [C_BL] = 0xf28ab0, [C_BH] = 0xf9c2d4,
        [C_SKIND] = 0xd2d4d8, [C_SKIN] = 0xf4f1e8, [C_SKINL] = 0xffe8c8,
        [C_IRIS] = 0x1a0f08, [C_IRISB] = 0x8a5a2e, [C_SHINE] = 0xffffff,
        [C_BROW] = 0xd9a441, [C_BLUSH] = 0xf6a49b, [C_BLUSHD] = 0x5a3a1a,
        [C_MOUTH] = 0x4a1f1c, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0xe23a30, [C_LEAF] = 0x4caf6d,
        [C_SHADOW] = 0x141008, [C_HEART] = 0xe09a1f, [C_WHITE] = 0xffffff,
    },
    .head = HEAD_EARS,
    .badge = false, .sprout = false, .nose = false, .afro = false,
    /* hat_skip_ear must be false: Ana's blond hair is masked M_EAR
     * (same bone as the ears), so skipping ear pixels would erase the
     * whole cowboy hat — v1 rendered the country song hatless. With
     * false the hat draws over the hair like the girl's, and the ear
     * tips still poke out above the crown. */
    .hat_skip_ear = false, .scene_flat = true,
    .mini_a = MINI_A, .mini_b = MINI_B,
    .floor_item = HONEY_POT_ITEM, .floor_item_is_flower = false,
    .floor_item_is_honey = true,
};
