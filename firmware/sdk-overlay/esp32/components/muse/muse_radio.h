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
 * Internet radio (the owner): a small set of direct MP3 streams played through
 * the speaker by a dedicated task. The voice pipeline owns the speaker
 * during talk turns, so playback stops when a turn starts (see
 * muse_voice.c) and the radio never starts on its own.
 */

typedef enum {
    MUSE_RADIO_STOPPED,
    MUSE_RADIO_BUFFERING,
    MUSE_RADIO_PLAYING,
} muse_radio_state_t;

int muse_radio_station_count(void);
const char *muse_radio_station_name(int index);
const char *muse_radio_station_genre(int index);

void muse_radio_play(int index);
void muse_radio_stop(void);
void muse_radio_next(void);
void muse_radio_prev(void);

muse_radio_state_t muse_radio_state(void);
int muse_radio_index(void);   /* current station, -1 when stopped */
/* Current StreamTitle from the stream's ICY metadata, "" when none. */
void muse_radio_track(char *out, int cap);

/* Volume in 5-point steps, through the shared settings volume. */
void muse_radio_volume_up(void);
void muse_radio_volume_down(void);

/* The radio tile (swipe left past Settings). Runs in the LVGL task. */
void muse_radio_ui_build(lv_obj_t *tile);
void muse_radio_ui_tick(bool visible);
