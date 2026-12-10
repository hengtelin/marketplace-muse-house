/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#pragma once

/*
 * SD-card-loaded characters (.mchar, see sd-character-design.md):
 * the boot-local registry of characters loaded from /characters/ *.mchar
 * during the one-mount SD setup import in app_run(), BEFORE the UI task
 * is signalled (muse_glue_storage_ready) and therefore before
 * muse_settings_init() resolves the saved selection and before the
 * first muse_pixel_render() applies it. Do not move the scan later.
 *
 * Built-ins keep values 0..4 (append-only, never reused). SD entries
 * get runtime slots 16..23 in byte-wise filename order for this boot
 * only; persistence resolves by ID, never by slot.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mchar.h"

#define MUSE_SD_CHARACTER_MAX 8
#define MUSE_SD_CHARACTER_SLOT_BASE 16
#define MUSE_CHARACTER_BUILTIN_COUNT 5
/* Numeric NVS "character" value written while an SD character is the
 * saved selection. Old firmware clamps >4 to Mapupu in RAM; if the
 * user then picks any built-in there (including Mapupu=0) the numeric
 * key becomes 0..4 != 255, so the stale SD record is detected and
 * cleared on re-upgrade instead of resurrecting. */
#define MUSE_CHARACTER_SD_SENTINEL 255

/* --- registry (published once at boot, then read-only) --- */
int muse_sd_character_count(void);
/* Slot (16..23) -> registry index 0..count-1, or -1. */
int muse_sd_character_index_for_slot(int slot);
bool muse_sd_character_slot_valid(int slot);
const char *muse_sd_character_id(int index);           /* NULL if out of range */
const char *muse_sd_character_display_name(int index); /* NULL if out of range */
int muse_sd_character_find_id(const char *id);         /* index or -1 */
int muse_sd_character_slot_for_id(const char *id);     /* slot or -1 */

/* Renderer adapter views (stable, never mutated after publish; the
 * rig/cycle engines cache on pointer identity). Returned as void*
 * because rig.h and cycle_char.h define the same C_* enum and must
 * never meet in one translation unit. */
const void *muse_sd_character_rig(int index);    /* const rig_char_t* */
const void *muse_sd_character_cycle(int index);  /* const cycle_char_t* */
const uint32_t *muse_sd_character_cycle_palette(int index);

/* Skipped-file notes for Settings (RAM only, per boot). */
int muse_sd_character_skipped_count(void);
const char *muse_sd_character_last_skipped(void); /* "name.mchar: reason" or "" */
/* If a file whose stem == id was seen but could not load, returns its
 * reason ("out of memory", parser error, ...); else NULL. Lets the
 * missing-selected note avoid claiming the card is missing when the
 * character was present but unloadable. */
const char *muse_sd_character_unloadable_reason(const char *id);

/* --- boot scan publish API (sd_setup.c only) --- */
bool muse_sd_character_is_reserved_id(const char *id);
/* Take ownership of idx/msk (PSRAM, rest_w*rest_h each) on success.
 * Rejects no-cycle packages (v1), reserved and duplicate IDs.
 * On failure the caller still owns idx/msk; reason_out (if non-NULL)
 * gets a static reason string. */
bool muse_sd_character_add(const mchar_character_t *parsed, uint8_t *idx, uint8_t *msk,
                           const char **reason_out);
void muse_sd_character_note_skipped(const char *filename, const char *stem,
                                    const char *reason);
/* The /characters/ folder held more than the 64 directory entries
 * examined: unexamined files get a could-not-load note instead of
 * a missing-card note. */
void muse_sd_character_note_scan_truncated(void);

/* --- selection record (pure logic, host-tested) ---
 * One selection record across two NVS keys, reconciled as one:
 *   built-in chosen: character=<0..4>, char_sd erased, same commit.
 *   SD chosen:       character=255, char_sd="sd:<id>\n<display name>",
 *                    same commit.
 * Downgrade: old firmware sees 255, shows Mapupu; picking a built-in
 * there writes 0..4, which reconcile() treats as superseding the SD
 * record (clear it, do not resurrect). */
#define MUSE_SD_RECORD_MAX (3 + MCHAR_ID_MAX + 1 + MCHAR_DISPLAY_MAX + 1)
bool muse_sd_record_format(const char *id, const char *display_name,
                           char *out, size_t out_len);
bool muse_sd_record_parse(const char *record, char *id_out, size_t id_len,
                          char *name_out, size_t name_len);
typedef struct {
    int effective_slot;  /* 0..4 built-in, or 16..23 SD slot */
    bool clear_sd_record;
    bool saved_sd_missing; /* saved SD id not in this boot's registry */
} muse_character_resolution_t;
muse_character_resolution_t muse_character_reconcile(int numeric_key,
                                                     bool has_sd_record,
                                                     int sd_slot_for_saved_id);
