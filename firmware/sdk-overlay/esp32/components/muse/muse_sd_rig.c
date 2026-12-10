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
/* SD character -> rig_char_t adapter. One stable struct per registry
 * slot, built once at boot and never mutated or reused for another
 * character: build_skin/build_pal/prop_floor_spot/mouth_spot cache on
 * pointer identity. Name and prop rows point into per-slot storage
 * that lives for the boot. Prop uses generated string rows (palette
 * index i encoded as '!' + i, '.' = empty) with one shared decoder;
 * no function pointers come from the file. */
#include <stdio.h>
#include <string.h>

#include "avatar/rig.h"
#include "muse_sd_character.h"

static rig_char_t s_rig[MUSE_SD_CHARACTER_MAX];
static char s_name[MUSE_SD_CHARACTER_MAX][MCHAR_ID_MAX + 1];
static char s_prop_rows[MUSE_SD_CHARACTER_MAX][6][15];
static const char *s_prop_ptrs[MUSE_SD_CHARACTER_MAX][6];

static uint8_t sd_prop_ch(char c)
{
    return (c >= '!' && c < '!' + 32) ? (uint8_t)(c - '!') : 0;
}

static float milli(const mchar_character_t *p, mchar_field_t f)
{
    return (float)p->field[f] / 1000.0f;
}

void muse_sd_rig_build(int index, const mchar_character_t *parsed,
                       const uint8_t *idx, const uint8_t *msk)
{
    rig_char_t *r = &s_rig[index];
    memset(r, 0, sizeof(*r));
    snprintf(s_name[index], sizeof(s_name[index]), "%s", parsed->id);
    r->name = s_name[index];
    memcpy((uint32_t *)r->palette, parsed->rig_palette, sizeof(r->palette));
    r->accent = parsed->accent;
    r->rest_w = parsed->rest_w;
    r->rest_h = parsed->rest_h;
    r->rest_ox = milli(parsed, MCHAR_F_REST_OX);
    r->rest_oy = milli(parsed, MCHAR_F_REST_OY);
    r->rest_idx = idx;
    r->rest_msk = msk;
    r->floor_y = milli(parsed, MCHAR_F_FLOOR_Y);
    r->piv_ground_x = milli(parsed, MCHAR_F_PIV_GROUND_X);
    r->piv_ground_y = milli(parsed, MCHAR_F_PIV_GROUND_Y);
    r->piv_pelvis_x = milli(parsed, MCHAR_F_PIV_PELVIS_X);
    r->piv_pelvis_y = milli(parsed, MCHAR_F_PIV_PELVIS_Y);
    r->piv_chest_x = milli(parsed, MCHAR_F_PIV_CHEST_X);
    r->piv_chest_y = milli(parsed, MCHAR_F_PIV_CHEST_Y);
    r->piv_neck_x = milli(parsed, MCHAR_F_PIV_NECK_X);
    r->piv_neck_y = milli(parsed, MCHAR_F_PIV_NECK_Y);
    r->piv_shl_x = milli(parsed, MCHAR_F_PIV_SHL_X);
    r->piv_shl_y = milli(parsed, MCHAR_F_PIV_SHL_Y);
    r->piv_shr_x = milli(parsed, MCHAR_F_PIV_SHR_X);
    r->piv_shr_y = milli(parsed, MCHAR_F_PIV_SHR_Y);
    r->nub_l_x = milli(parsed, MCHAR_F_NUB_L_X);
    r->nub_l_y = milli(parsed, MCHAR_F_NUB_L_Y);
    r->nub_r_x = milli(parsed, MCHAR_F_NUB_R_X);
    r->nub_r_y = milli(parsed, MCHAR_F_NUB_R_Y);
    r->eye_l_x = milli(parsed, MCHAR_F_EYE_L_X);
    r->eye_l_y = milli(parsed, MCHAR_F_EYE_L_Y);
    r->eye_r_x = milli(parsed, MCHAR_F_EYE_R_X);
    r->eye_r_y = milli(parsed, MCHAR_F_EYE_R_Y);
    r->mouth_x = milli(parsed, MCHAR_F_MOUTH_X);
    r->mouth_y = milli(parsed, MCHAR_F_MOUTH_Y);
    r->band_head_end = milli(parsed, MCHAR_F_BAND_HEAD_END);
    r->band_chest_head_end = milli(parsed, MCHAR_F_BAND_CHEST_HEAD_END);
    r->band_chest_end = milli(parsed, MCHAR_F_BAND_CHEST_END);
    r->band_pelvis_blend_end = milli(parsed, MCHAR_F_BAND_PELVIS_BLEND_END);
    r->band_pelvis_end = milli(parsed, MCHAR_F_BAND_PELVIS_END);
    r->band_root_blend_end = milli(parsed, MCHAR_F_BAND_ROOT_BLEND_END);
    for (int y = 0; y < 6; y++) {
        for (int x = 0; x < 14; x++) {
            uint8_t v = parsed->prop[y * 14 + x];
            s_prop_rows[index][y][x] = v == 255 ? '.' : (char)('!' + v);
        }
        s_prop_rows[index][y][14] = '\0';
        s_prop_ptrs[index][y] = s_prop_rows[index][y];
    }
    r->prop_rows = s_prop_ptrs[index];
    r->prop_ch = sd_prop_ch;
    r->big_happy_eyes = parsed->big_happy_eyes;
}

const void *muse_sd_rig_get(int index) { return &s_rig[index]; }
