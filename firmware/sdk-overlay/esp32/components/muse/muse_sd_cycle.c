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
/* SD character -> cycle_char_t adapter. One stable struct per
 * registry slot, built once at boot and never mutated; name/mini/
 * floor row pointers point into per-slot storage for the boot. */
#include <stdio.h>
#include <string.h>

#include "avatar/cycle_char.h"
#include "muse_sd_character.h"

static cycle_char_t s_cycle[MUSE_SD_CHARACTER_MAX];
static char s_name[MUSE_SD_CHARACTER_MAX][MCHAR_ID_MAX + 1];
static char s_mini_a[MUSE_SD_CHARACTER_MAX][14][13];
static char s_mini_b[MUSE_SD_CHARACTER_MAX][14][13];
static char s_floor[MUSE_SD_CHARACTER_MAX][4][10];
static const char *s_mini_a_ptrs[MUSE_SD_CHARACTER_MAX][14];
static const char *s_mini_b_ptrs[MUSE_SD_CHARACTER_MAX][14];
static const char *s_floor_ptrs[MUSE_SD_CHARACTER_MAX][4];

void muse_sd_cycle_build(int index, const mchar_character_t *parsed)
{
    cycle_char_t *c = &s_cycle[index];
    memset(c, 0, sizeof(*c));
    snprintf(s_name[index], sizeof(s_name[index]), "%s", parsed->id);
    c->name = s_name[index];
    memcpy((uint32_t *)c->palette, parsed->cycle_palette, sizeof(c->palette));
    c->head = parsed->head_style == MCHAR_HEAD_BOB ? HEAD_BOB : HEAD_EARS;
    c->badge = (parsed->cycle_flags & MCHAR_CYCLE_BADGE) != 0;
    c->sprout = (parsed->cycle_flags & MCHAR_CYCLE_SPROUT) != 0;
    c->nose = (parsed->cycle_flags & MCHAR_CYCLE_NOSE) != 0;
    c->afro = (parsed->cycle_flags & MCHAR_CYCLE_AFRO) != 0;
    c->hat_skip_ear = (parsed->cycle_flags & MCHAR_CYCLE_HAT_SKIP_EAR) != 0;
    c->scene_flat = (parsed->cycle_flags & MCHAR_CYCLE_SCENE_FLAT) != 0;
    for (int y = 0; y < 14; y++) {
        memcpy(s_mini_a[index][y], parsed->mini_a + y * 12, 12);
        s_mini_a[index][y][12] = '\0';
        s_mini_a_ptrs[index][y] = s_mini_a[index][y];
        memcpy(s_mini_b[index][y], parsed->mini_b + y * 12, 12);
        s_mini_b[index][y][12] = '\0';
        s_mini_b_ptrs[index][y] = s_mini_b[index][y];
    }
    for (int y = 0; y < 4; y++) {
        memcpy(s_floor[index][y], parsed->floor_item + y * 9, 9);
        s_floor[index][y][9] = '\0';
        s_floor_ptrs[index][y] = s_floor[index][y];
    }
    c->mini_a = s_mini_a_ptrs[index];
    c->mini_b = s_mini_b_ptrs[index];
    c->floor_item = s_floor_ptrs[index];
    c->floor_item_is_flower = parsed->floor_item_kind == MCHAR_FLOOR_FLOWER;
    c->floor_item_is_honey = parsed->floor_item_kind == MCHAR_FLOOR_HONEY;
    c->floor_item_is_marker = parsed->floor_item_kind == MCHAR_FLOOR_MARKER;
}

const void *muse_sd_cycle_get(int index) { return &s_cycle[index]; }
