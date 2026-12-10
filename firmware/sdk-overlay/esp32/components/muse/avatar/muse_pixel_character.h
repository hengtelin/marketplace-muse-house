#pragma once
/*
 * Character picker for the Rig2 firmware (the owner 2026-12-07): one firmware,
 * five characters, switched from Settings and saved per board (NVS).
 * Rig2 characters are idle-only for v1: they keep their baked eyes and
 * smile in every mode (no talking mouth / listening eyes); SDF Mapupu
 * is the talking fallback.
 *
 * Names are the owner's labels, used verbatim in the UI.
 */
#include <stdint.h>

typedef enum {
    MUSE_PIXEL_CHARACTER_MAPUPU = 0,       /* SDF Mapupu (the shipped avatar) */
    MUSE_PIXEL_CHARACTER_MAPUPU_RIG2 = 1,  /* Chubby Mapupu, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_GIRL_RIG2 = 2,    /* Little Girl, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_ANA_RIG2 = 3,     /* Ana Bear, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_SKETCHY_RIG2 = 4, /* Sketchy Mapupu, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_COUNT = 5,
} muse_pixel_character_t;

typedef enum {
    MUSE_PIXEL_RENDERER_SDF = 0,   /* procedural SDF avatar */
    MUSE_PIXEL_RENDERER_RIG2 = 1,  /* Rig2 capture warp */
} muse_pixel_renderer_t;

/* Names shown in the Character page, same order as the enum. */
extern const char *const MUSE_PIXEL_CHARACTER_NAMES[MUSE_PIXEL_CHARACTER_COUNT];

/* Apply now and persist (NVS). */
void muse_pixel_set_character(muse_pixel_character_t ch);
/* Currently saved character (default Mapupu). */
muse_pixel_character_t muse_pixel_character(void);

/* Render character ch at rest into dst (RGB565, dst_w x dst_h), with
 * background bg_rgb (an RGB hex, e.g. the card colour). Static rest
 * preview for the Character page (v1): one render per character at page
 * open; the live character is restored before it returns, and the
 * 238.4 s cycle clock is untouched. */
void muse_pixel_render_preview(muse_pixel_character_t ch, uint16_t *dst, int dst_w, int dst_h, uint32_t bg_rgb);
