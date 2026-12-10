/* Sketchy Mapupu as a cycle character (v29 look, owner-approved
 * 2026-12-09 including flagged deviations: Chubby Mapupu frame in
 * blue whiteboard marker — ~3 px royal outline ring, one pale tint
 * fill #eef2fb, stub ears, green sprout the same length as an ear
 * (14 px) on the left of the head, dot eyes/nose, baked 7-scallop
 * grin, storefront badge, claw toes, marker-pen prop).
 *
 * Palette / remap notes (rig2_select_character remaps rig indices to
 * template indices by first RGB match, so order matters):
 *   - The rig capture uses only C_OUT (royal), C_BM/C_SKIN (tint),
 *     C_IRIS/C_NOSE (royal), C_LEAF (green). C_BM is the FIRST tint
 *     in this palette (C_BD is deep blue, deliberately not tint), so
 *     every tint rig pixel lands on C_BM — which the scene override
 *     never recolours. C_OUT is the first royal, so outline, dot
 *     eyes/nose and grin strokes all land on C_OUT.
 *   - C_LEAF is her exact sprout green 0x159947; scene pipes/grass
 *     share the index and deepen to the same green (still green).
 *   - C_NOSE stays scene red (bandana, mushroom, guitar, hat band);
 *     her dot nose is royal in the capture and remaps via C_OUT.
 *   - C_SKIN/C_SKIND stay cream/tan for the cowboy hat and guitar
 *     neck, so the hat reads against her tint hood. (Her capture's
 *     C_SKIN pixels are tint and remap to C_BM before C_SKIN.)
 *   - C_IRIS borrows the rig prop's dark navy 0x142a7a (rig C_G0,
 *     the marker cap seam / nib tip) so it has a fixed home instead
 *     of the live glow ramp; mini eyes are that navy.
 *   - C_OUT2 is the rig barrel-outline mid blue 0x3a63c8 (rig
 *     C_OUT2/C_G1); C_BH is the rig light blue 0x8fb0e8 (rig C_G2)
 *     and doubles as the rock mic highlight. C_BL is Mapupu's light
 *     blue (mic pole/head; the Mario sky override value).
 *   - C_MOUTH is the tint: the grin is baked, so any mouth stamp
 *     must be invisible (see mouth_spot in the engine generator —
 *     her capture has no C_MOUTH pixels, so the cycle path falls
 *     back to the parked stamp spot in her forehead fill).
 *
 * Flags: badge/sprout/nose are false because all three are BAKED
 * into the Rig2 capture (badge=true would stamp a second shop over
 * hers; sprout=true would add a centre sprout; nose=true a red
 * stamp over her royal dot). afro=true like Mapupu — she has stub
 * ears and a sprout, no bob to conflict; the afro skips M_EAR
 * pixels, so ears and sprout poke through it. hat_skip_ear=true
 * like Mapupu: her M_EAR mask is only the narrow stub ears plus
 * sprout (293 rig px), not a hair cap, so the cowboy hat draws
 * around them instead of being eaten (Ana's hat-eating case was a
 * 2,915 px hair mask). scene_flat=true: her figure is one tint
 * (C_BM) in scenes and the SDF fur stays flat tint there.
 *
 * Minis (12x14): royal outline ('D'), tint body/face ('B'), navy
 * dot eyes ('E'), royal dot nose + scallop grin ('D'/'W' teeth),
 * green sprout ('G') left of the left stub ear, white storefront
 * badge ('W' with 'D' door), royal claw feet ('F').
 * Floor item: her marker pen — royal cap ('D'), white barrel ('W'),
 * royal nib ('D'). In the Slug scene she picks it up and fires ink
 * sparkles from the nib (floor_item_is_marker; see fire_fx).
 */
#include "cycle_char.h"

static const char *const MINI_A[] = {
    ".DBGG....BD.",
    ".DB.G....BD.",
    ".DBBG..BBBD.",
    "..BBBBBBBB..",
    "..BEBBBEBB..",
    "..BBBDBBBB..",
    "..BDWDWDBB..",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBWWWWBBB.",
    ".BBBWDDWBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    ".FF......FF.",
};
static const char *const MINI_B[] = {
    ".DBGG....BD.",
    ".DB.G....BD.",
    ".DBBG..BBBD.",
    "..BBBBBBBB..",
    "..BEBBBEBB..",
    "..BBBDBBBB..",
    "..BDWDWDBB..",
    "..BBBBBBBB..",
    ".BBBBBBBBBB.",
    ".BBBWWWWBBB.",
    ".BBBWDDWBBB.",
    ".BBBBBBBBBB.",
    ".BBBBBBBBBB.",
    "...FF..FF...",
};
static const char *const MARKER_ITEM[] = {
    "DDHWWW...",
    "DDHWWWWDD",
    "DDHWWWWWD",
    "DDHWWW...",
};

const cycle_char_t CYCLE_SKETCHY = {
    .name = "sketchy",
    .palette = {
        [C_BG] = 0x000000,
        [C_OUT] = 0x1e40b8, [C_OUT2] = 0x3a63c8,
        [C_BD] = 0x2b4fa4, [C_BM] = 0xeef2fb, [C_BL] = 0x5b84dd, [C_BH] = 0x8fb0e8,
        [C_SKIND] = 0xeec39b, [C_SKIN] = 0xffdfba, [C_SKINL] = 0xfff0da,
        [C_IRIS] = 0x142a7a, [C_IRISB] = 0x2f7de1, [C_SHINE] = 0xffffff,
        [C_BROW] = 0x1e40b8, [C_BLUSH] = 0xf6a49b, [C_BLUSHD] = 0xef8a80,
        [C_MOUTH] = 0xeef2fb, [C_TONGUE] = 0xef7186,
        [C_NOSE] = 0xe23a30, [C_LEAF] = 0x159947,
        [C_SHADOW] = 0x0a0a18, [C_HEART] = 0xff4f8b, [C_WHITE] = 0xffffff,
    },
    .head = HEAD_EARS,
    .badge = false, .sprout = false, .nose = false, .afro = true,
    .hat_skip_ear = true, .scene_flat = true,
    .mini_a = MINI_A, .mini_b = MINI_B,
    .floor_item = MARKER_ITEM, .floor_item_is_flower = false,
    .floor_item_is_honey = false, .floor_item_is_marker = true,
};
