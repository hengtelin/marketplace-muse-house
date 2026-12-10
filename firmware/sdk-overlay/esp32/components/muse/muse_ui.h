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
#include <stdint.h>

#include "esp_err.h"

/*
 * Bring up the display and build the UI: the avatar on the first tile,
 * settings one swipe to the left. Also owns screen sleep and brightness.
 */
esp_err_t muse_ui_start(void);

/* Split boot (Step 0d): display + backlight + boot splash first, so a
 * later init stage can never leave a black screen with no evidence;
 * then muse_ui_build() for the full tile UI. muse_ui_start() is both. */
esp_err_t muse_ui_display_start(void);
esp_err_t muse_ui_build(void);
/* Update the boot splash line (no-op once the full UI is built). */
void muse_ui_boot_status(const char *text);

/* From any task: the screen has gone dark for sleep (and not yet woken). */
bool muse_ui_dark(void);
/* From any task: ask the UI to slide back to the face on its next frame
 * (e.g. a talk-button press while another tile is showing). */
void muse_ui_request_face(void);
/* From any task: whether the face tile is the one showing (cached by the
 * UI tick; true when there is no tileview). */
bool muse_ui_on_face(void);

/* The functions below run in the LVGL task (or with the display lock held). */

/* Slide back to the face (e.g. when a talk starts). */
void muse_ui_show_face(void);
/* Slide to the settings tile (first-boot wizard). */
void muse_ui_show_settings(void);
/* Settings sub-pages turn off the tile swipe so they can use horizontal gestures. */
void muse_ui_set_swipe_enabled(bool enabled);
/* Temporarily applies a brightness while a slider is dragged. */
void muse_ui_preview_brightness(int pct);

/*
 * display.draw_url, from any task. An image covers the face until a tap, a
 * talk, the menu or muse_ui_image_hide(). Pixels are RGB565, high byte first.
 * The size is false without PSRAM for the image or before the UI is up.
 */
bool muse_ui_image_size(int *w, int *h);
bool muse_ui_image_draw(int x, int y, int w, int h, const uint16_t *pixels);
void muse_ui_image_hide(void);
/* Watcher camera mode: shows an on-screen shutter hint over the live image. */
void muse_ui_camera_hint(bool visible);

/* Bench testing, from any task: streams the screen over USB serial. */
void muse_ui_request_snapshot(void);
