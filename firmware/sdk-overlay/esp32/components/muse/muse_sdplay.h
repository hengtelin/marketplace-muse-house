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

#include <stdbool.h>

#include "lvgl.h"

/*
 * microSD MP3 player (the owner): plays the .mp3 files on the card through
 * the speaker, from its own tile (one more swipe left past the radio).
 * The track list is grouped by folder: the card root, loose files in
 * /music, then one group per /music subfolder; playback follows the
 * flat list order across the groups. The two players stop each other,
 * and the voice pipeline stops both: BOOT-to-talk always wins the
 * speaker.
 */

typedef enum {
    MUSE_SDPLAY_NO_CARD,
    MUSE_SDPLAY_STOPPED,
    MUSE_SDPLAY_PLAYING,
} muse_sdplay_state_t;

/* The tile became visible: mount the card and scan it if needed. */
void muse_sdplay_activate(void);

int muse_sdplay_count(void);
const char *muse_sdplay_name(int index);
/* Bumped on every (re)scan; the tile rebuilds its rows when it moves. */
int muse_sdplay_list_gen(void);

/* Folder groups over the flat track list, in display order. The
 * group call returns the group's display name and (through the out
 * params) its first track index and track count, or NULL when there
 * is no such group. */
int muse_sdplay_group_count(void);
const char *muse_sdplay_group(int index, int *first, int *count);

void muse_sdplay_play(int index);
void muse_sdplay_stop(void);
void muse_sdplay_next(void);
void muse_sdplay_prev(void);

muse_sdplay_state_t muse_sdplay_state(void);
int muse_sdplay_index(void);   /* current track, -1 when stopped */
/* Current track's display name, "" when none. */
void muse_sdplay_track(char *out, int cap);

/* Volume in 5-point steps, through the shared settings volume. */
void muse_sdplay_volume_up(void);
void muse_sdplay_volume_down(void);

/* The SD tile (swipe left past the radio). Runs in the LVGL task. */
void muse_sdplay_ui_build(lv_obj_t *tile);
void muse_sdplay_ui_tick(bool visible);
