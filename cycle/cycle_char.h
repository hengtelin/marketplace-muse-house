/* cycle_char.h — character interface for the firmware idle-cycle template.
 *
 * The cycle driver (muse_pixel_template.c, derived from the Oct 18 merged
 * renderer) is character-agnostic: timeline, choreography, stands, songs,
 * signs and both scenes never mention a character. A character is just
 * data: a palette, a head style, a few feature flags, and the small
 * scene sprites (mini walk frames + floor item). To add a character,
 * write one char_<name>_cycle.c — no driver changes.
 *
 * Palette roles are the same 32 indices as the merged renderer and
 * rig-generic's rig.h (C_BG..C_WHITE). Two rules for a new palette:
 *   - C_BD/C_BM/C_BL/C_BH are the FIGURE's suit/dress tones in the wide
 *     cycle. In scenes they are overridden back to Mapupu's blues for
 *     C_BD/C_BL/C_BH (tank hull, sandbags), while C_BM stays the
 *     character's — the mini sprite's body is 'B' = C_BM.
 *   - Keep C_LEAF green, C_SKIN cream, C_NOSE red, C_OUT dark navy and
 *     C_WHITE white: scene art (Mario pipes, Slug soldiers/grass,
 *     mushroom, bandana) shares those indices with the figure.
 *   - Hair is C_SHADOW (near-black) for a bob; C_G0..C_G3 are the mode
 *     glow ramp and are overwritten every frame, so never use them for
 *     a fixed character colour.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    C_BG = 0,
    C_OUT,       /* outline */
    C_OUT2,      /* soft outline where the hood tucks around the face */
    C_BD,        /* suit/dress dark */
    C_BM,        /* suit/dress mid */
    C_BL,        /* suit/dress light */
    C_BH,        /* suit/dress highlight */
    C_RIM,       /* state-tinted rim light */
    C_SKIND,     /* face panel shade */
    C_SKIN,
    C_SKINL,
    C_IRIS,      /* pupil */
    C_IRISB,     /* blue iris */
    C_SHINE,
    C_BROW,
    C_BLUSH,
    C_BLUSHD,
    C_MOUTH,
    C_TONGUE,
    C_NOSE,      /* tiny red nose (Mapupu); also the guitar body */
    C_LEAF,      /* sprout / pipes / grass — keep green */
    C_G0,        /* mode glow ramp — overwritten per frame, do not use */
    C_G1,
    C_G2,
    C_G3,
    C_AURA1,
    C_AURA2,
    C_SPK,
    C_ACC,
    C_SHADOW,    /* ground shadow, sunglasses — and bob hair (near-black) */
    C_HEART,
    C_WHITE,
    C_COUNT,
};

typedef enum { HEAD_EARS, HEAD_BOB } head_style_t;

typedef struct {
    const char *name;
    /* FIXED palette table (replaces the merged renderer's FIXED[]). */
    const uint32_t palette[C_COUNT];
    head_style_t head;      /* HEAD_EARS: tall ears + sprout; HEAD_BOB: black bob */
    bool badge;             /* white Marketplace storefront badge on the belly */
    bool sprout;            /* little green sprout on top of the hood */
    bool nose;              /* tiny red nose stamp above the mouth */
    bool afro;              /* rock-song afro (Mapupu only — conflicts with a bob) */
    bool hat_skip_ear;      /* cowboy hat skips M_EAR pixels (true with ears) */
    bool scene_flat;        /* 2-tone fur in scenes (see below) */
    /* scene_flat: in scenes, the figure's fur shading uses only
     * C_BM/C_BD (2 tones, no C_BL/C_BH/C_RIM), so the scene palette
     * override can keep the Mario sky (C_BL) and the tank (C_BD/C_BH)
     * Mapupu blue without recolouring the dress. Mapupu is false
     * (her blues ARE the scene blues); the girl is true. Without it,
     * the girl's dress goes blue in scenes (override on) or the Mario
     * sky goes pink (override off) — both were caught in renders. */
    /* Scene sprites, 12x14 char grids in spr_ch() alphabet ('B' body,
     * 'D' outline/hair, 'K' skin, 'E' eye, 'N' nose, 'W' white,
     * 'F' feet, 'G' leaf, 'O' heart, 'T' skin shade, 'Y' tongue,
     * 'H' highlight). Two walk frames, differing only in the feet row. */
    const char *const *mini_a;
    const char *const *mini_b;
    /* Floor item the figure picks up in the Slug scene (9x4 char grid):
     * Mapupu's gun, the girl's flower. */
    const char *const *floor_item;
    bool floor_item_is_flower;  /* fire_fx draws a flower, not a gun, at the hand */
    bool floor_item_is_honey;   /* fire_fx draws a honey pot, not a gun, at the hand (Ana) */
    bool floor_item_is_marker;  /* fire_fx draws a marker pen firing ink sparkles (Sketchy) */
} cycle_char_t;

void cycle_set_character(const cycle_char_t *ch);
const cycle_char_t *cycle_character(void);

/* Figure renderer: 0 = procedural SDF avatar (default, the shipped
 * cycle), 1 = Rig2 capture warp (rig_cycle.c). The SDF path is the
 * regression gate; the Rig2 path is a second renderer alongside it. */
void cycle_set_figure_renderer(int rig2);
int cycle_figure_renderer(void);

/* Figure-solidity census (same interior-hole metric as rig-generic's
 * rig_census): counts mask-empty, fb==C_BG pixels enclosed inside the
 * figure. 0 is the bar (Rig2 v5). Detail lists components, if any. */
int cycle_census(int *out_enclosed, int *out_ncomp, int *out_max,
                 char *detail, int dlen);

extern const cycle_char_t CYCLE_MAPUPU;
extern const cycle_char_t CYCLE_GIRL;
extern const cycle_char_t CYCLE_ANA;
extern const cycle_char_t CYCLE_SKETCHY;
