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
#include "muse_sd_character.h"

#include <stdio.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define EXT_RAM_BSS_ATTR
#endif

/* Adapter builders (separate TUs: rig.h vs cycle_char.h C_* clash). */
void muse_sd_rig_build(int index, const mchar_character_t *parsed,
                       const uint8_t *idx, const uint8_t *msk);
const void *muse_sd_rig_get(int index);
void muse_sd_cycle_build(int index, const mchar_character_t *parsed);
const void *muse_sd_cycle_get(int index);

typedef struct {
    mchar_character_t parsed; /* id/display/palettes/prop/minis; rest_* point below */
    uint8_t *idx;             /* PSRAM, owned, boot lifetime */
    uint8_t *msk;             /* PSRAM, owned, boot lifetime */
} sd_entry_t;

/* Step 0d: 7,584 B internal .bss -> PSRAM (cold table). */
static sd_entry_t s_entries[MUSE_SD_CHARACTER_MAX] EXT_RAM_BSS_ATTR;
static int s_count;

/* Cover every candidate the scan can examine (64 directory
 * entries), so a saved-but-unloadable character is never reported
 * as missing just because its note fell off the table. */
#define SKIPPED_STEM_MAX 64
static struct {
    char stem[MCHAR_ID_MAX + 1];
    char reason[48];
} s_skipped_stems[SKIPPED_STEM_MAX] EXT_RAM_BSS_ATTR;   /* 5,120 B -> PSRAM */
static int s_skipped_stem_count;
static bool s_scan_truncated; /* >64 entries: rest never examined */
static int s_skipped_count;
static char s_last_skipped[96];

int muse_sd_character_count(void) { return s_count; }

int muse_sd_character_index_for_slot(int slot)
{
    int i = slot - MUSE_SD_CHARACTER_SLOT_BASE;
    return (i >= 0 && i < s_count) ? i : -1;
}

bool muse_sd_character_slot_valid(int slot)
{
    return muse_sd_character_index_for_slot(slot) >= 0;
}

const char *muse_sd_character_id(int index)
{
    return (index >= 0 && index < s_count) ? s_entries[index].parsed.id : NULL;
}

const char *muse_sd_character_display_name(int index)
{
    return (index >= 0 && index < s_count) ? s_entries[index].parsed.display_name : NULL;
}

int muse_sd_character_find_id(const char *id)
{
    if (!id) return -1;
    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_entries[i].parsed.id, id) == 0) return i;
    }
    return -1;
}

int muse_sd_character_slot_for_id(const char *id)
{
    int i = muse_sd_character_find_id(id);
    return i < 0 ? -1 : MUSE_SD_CHARACTER_SLOT_BASE + i;
}

const void *muse_sd_character_rig(int index)
{
    return (index >= 0 && index < s_count) ? muse_sd_rig_get(index) : NULL;
}

const void *muse_sd_character_cycle(int index)
{
    return (index >= 0 && index < s_count) ? muse_sd_cycle_get(index) : NULL;
}

const uint32_t *muse_sd_character_cycle_palette(int index)
{
    return (index >= 0 && index < s_count) ? s_entries[index].parsed.cycle_palette : NULL;
}

int muse_sd_character_skipped_count(void) { return s_skipped_count; }
const char *muse_sd_character_last_skipped(void) { return s_last_skipped; }

const char *muse_sd_character_unloadable_reason(const char *id)
{
    if (!id) return NULL;
    for (int i = 0; i < s_skipped_stem_count; i++) {
        if (strcmp(s_skipped_stems[i].stem, id) == 0) return s_skipped_stems[i].reason;
    }
    /* The folder held more than the 64 entries examined, so this
     * character may sit beyond the cap unexamined: say so instead
     * of claiming its card is missing. */
    if (s_scan_truncated) return "not found in first 64 folder entries";
    return NULL;
}

void muse_sd_character_note_scan_truncated(void)
{
    s_scan_truncated = true;
}

bool muse_sd_character_is_reserved_id(const char *id)
{
    static const char *const RESERVED[] = {
        "mapupu", "chubby", "girl", "ana", "sketchy",
        "chubby_mapupu", "little_girl", "ana_bear", "sketchy_mapupu",
        "mapupu_rig2", "girl_rig2", "ana_rig2", "sketchy_rig2", "sdf",
    };
    if (!id) return true;
    for (size_t i = 0; i < sizeof(RESERVED) / sizeof(RESERVED[0]); i++) {
        if (strcmp(id, RESERVED[i]) == 0) return true;
    }
    return false;
}

bool muse_sd_character_add(const mchar_character_t *parsed, uint8_t *idx, uint8_t *msk,
                           const char **reason_out)
{
    const char *reason = NULL;
    if (!parsed || !idx || !msk) reason = "bad argument";
    else if (!parsed->has_cycle) reason = "no cycle data (not supported in v1)";
    else if (muse_sd_character_is_reserved_id(parsed->id)) reason = "reserved built-in id";
    else if (muse_sd_character_find_id(parsed->id) >= 0) reason = "duplicate id";
    else if (s_count >= MUSE_SD_CHARACTER_MAX) reason = "character limit reached";
    if (reason) {
        if (reason_out) *reason_out = reason;
        return false;
    }
    int i = s_count;
    s_entries[i].parsed = *parsed;
    s_entries[i].idx = idx;
    s_entries[i].msk = msk;
    s_entries[i].parsed.rest_idx = idx;
    s_entries[i].parsed.rest_msk = msk;
    /* Build the stable adapter views once; never mutated afterwards
     * (pointer-identity caches in the engines). */
    muse_sd_rig_build(i, &s_entries[i].parsed, idx, msk);
    muse_sd_cycle_build(i, &s_entries[i].parsed);
    s_count = i + 1; /* publish last */
    return true;
}

void muse_sd_character_note_skipped(const char *filename, const char *stem,
                                    const char *reason)
{
    s_skipped_count++;
    snprintf(s_last_skipped, sizeof(s_last_skipped), "%s: %s",
             filename ? filename : "?", reason ? reason : "invalid");
    if (stem && stem[0] && strlen(stem) <= MCHAR_ID_MAX &&
        s_skipped_stem_count < SKIPPED_STEM_MAX &&
        !muse_sd_character_unloadable_reason(stem)) {
        int i = s_skipped_stem_count++;
        snprintf(s_skipped_stems[i].stem, sizeof(s_skipped_stems[i].stem), "%s", stem);
        snprintf(s_skipped_stems[i].reason, sizeof(s_skipped_stems[i].reason), "%s",
                 reason ? reason : "invalid");
    }
}

/* --- selection record --- */

bool muse_sd_record_format(const char *id, const char *display_name,
                           char *out, size_t out_len)
{
    if (!id || !id[0] || !display_name || !display_name[0] || !out) return false;
    if (strlen(id) > MCHAR_ID_MAX || strlen(display_name) > MCHAR_DISPLAY_MAX) return false;
    int n = snprintf(out, out_len, "sd:%s\n%s", id, display_name);
    return n > 0 && (size_t)n < out_len;
}

bool muse_sd_record_parse(const char *record, char *id_out, size_t id_len,
                          char *name_out, size_t name_len)
{
    if (!record || strncmp(record, "sd:", 3) != 0) return false;
    const char *id = record + 3;
    const char *nl = strchr(id, '\n');
    if (!nl || nl == id || !nl[1]) return false;
    size_t idn = (size_t)(nl - id), namen = strlen(nl + 1);
    if (idn > MCHAR_ID_MAX || namen > MCHAR_DISPLAY_MAX) return false;
    if (id_out) {
        if (idn + 1 > id_len) return false;
        memcpy(id_out, id, idn);
        id_out[idn] = '\0';
    }
    if (name_out) {
        if (namen + 1 > name_len) return false;
        memcpy(name_out, nl + 1, namen + 1);
    }
    return true;
}

muse_character_resolution_t muse_character_reconcile(int numeric_key,
                                                     bool has_sd_record,
                                                     int sd_slot_for_saved_id)
{
    muse_character_resolution_t r = { 0, false, false };
    if (has_sd_record && numeric_key == MUSE_CHARACTER_SD_SENTINEL) {
        if (sd_slot_for_saved_id >= MUSE_SD_CHARACTER_SLOT_BASE) {
            r.effective_slot = sd_slot_for_saved_id;
        } else {
            r.effective_slot = 0; /* Mapupu fallback, record retained */
            r.saved_sd_missing = true;
        }
        return r;
    }
    if (has_sd_record) {
        /* A built-in was picked on firmware that does not know the SD
         * record (downgrade) or without clearing it: that pick wins
         * and the SD selection must not resurrect. */
        r.clear_sd_record = true;
    }
    r.effective_slot = (numeric_key >= 0 && numeric_key < MUSE_CHARACTER_BUILTIN_COUNT)
                           ? numeric_key : 0;
    return r;
}
