#pragma once
/*
 * Character picker for the Rig2 firmware (the owner 2026-12-07): one firmware,
 * five built-in characters plus up to eight SD-card-loaded (.mchar)
 * characters, switched from Settings and saved per board (NVS).
 * Rig2 characters are idle-only for v1: they keep their baked eyes and
 * smile in every mode (no talking mouth / listening eyes); SDF Mapupu
 * is the talking fallback.
 *
 * Built-ins keep values 0..4 (append-only, never reused). SD entries
 * get boot-local runtime slots 16..23; persistence is by ID (see
 * muse_sd_character.h), never by slot.
 *
 * Names are the owner's labels, used verbatim in the UI.
 */
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MUSE_PIXEL_CHARACTER_MAPUPU = 0,       /* SDF Mapupu (the shipped avatar) */
    MUSE_PIXEL_CHARACTER_MAPUPU_RIG2 = 1,  /* Chubby Mapupu, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_GIRL_RIG2 = 2,    /* Little Girl, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_ANA_RIG2 = 3,     /* Ana Bear, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_SKETCHY_RIG2 = 4, /* Sketchy Mapupu, Rig2 capture warp */
    MUSE_PIXEL_CHARACTER_COUNT = 5,        /* built-ins only */
} muse_pixel_character_t;

#define MUSE_PIXEL_SD_SLOT_BASE 16
#define MUSE_PIXEL_SD_MAX 8
#define MUSE_PIXEL_CARD_MAX (MUSE_PIXEL_CHARACTER_COUNT + MUSE_PIXEL_SD_MAX)

typedef enum {
    MUSE_PIXEL_RENDERER_SDF = 0,   /* procedural SDF avatar */
    MUSE_PIXEL_RENDERER_RIG2 = 1,  /* Rig2 capture warp */
} muse_pixel_renderer_t;

/* Built-in names, same order as the enum. */
extern const char *const MUSE_PIXEL_CHARACTER_NAMES[MUSE_PIXEL_CHARACTER_COUNT];

/* Dynamic card list for the Character grid: built-ins then SD
 * characters in filename order. Card index 0..card_count-1 maps to a
 * slot (0..4 or 16..23) and a display name. */
int muse_pixel_character_card_count(void);
int muse_pixel_character_card_slot(int card_index);
const char *muse_pixel_character_card_name(int card_index);
bool muse_pixel_character_slot_valid(int slot);

/* Apply now and persist (NVS). Invalid slots fall back to Mapupu. */
void muse_pixel_set_character(int slot);
/* Currently effective character slot (Mapupu if saved SD is missing). */
int muse_pixel_character(void);

/* Render character slot at rest into dst (RGB565, dst_w x dst_h), with
 * background bg_rgb (an RGB hex, e.g. the card colour). Static rest
 * preview for the Character page: rendered once per boot and retained
 * by the UI; the live character is restored before it returns, and
 * the 238.4 s cycle clock is untouched. */
void muse_pixel_render_preview(int slot, uint16_t *dst, int dst_w, int dst_h, uint32_t bg_rgb);
