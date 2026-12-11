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

#include "muse_settings_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"

#include "muse_audio.h"
#include "muse_battery.h"
#include "muse_ble.h"
#include "muse_board.h"
#include "muse_chat.h"
#include "muse_input.h"
#include "muse_keypad.h"
#include "muse_link.h"
#include "muse_settings.h"
#include "muse_state.h"
#include "muse_text.h"
#include "muse_ui.h"
#include "muse_voice.h"
#include "muse_wifi.h"

#include "avatar/muse_pixel_character.h"
#include "character_tap.h"
#include "muse_sd_character.h"

/* Keep content in a column that stays inside a round panel (and fits a 368 px one). */
#define LIST_W 330
#define LIST_TOP 84
#define ROW_H 58
#define MAX_APS 12

#define COLOR_TEXT 0xf2efff
#define COLOR_DIM 0x8b84a8
#define COLOR_CARD 0x1a1530
#define COLOR_CARD_PRESSED 0x2e2552
#define COLOR_ACCENT 0xa77dff
#define COLOR_OK 0x6ff0bf
#define COLOR_WARN 0xffb45c
#define COLOR_DANGER 0xff5c5c

typedef void (*text_done_cb_t)(const char *text);

/* The screen size the text page is scaled to (see text_px). */
static int s_text_scale = 466;
static lv_obj_t *s_tile;
static lv_obj_t *s_current;
static lv_obj_t *s_home, *s_wifi, *s_hatch, *s_ble, *s_sound, *s_sleep, *s_battery, *s_power, *s_text, *s_character,
    *s_wizard;

/*
 * Only home is kept. A sub-page is built when it opens and deleted on the way
 * back, so only the one on screen holds RAM: all of them at once cost ~50 KB,
 * which a board without PSRAM needs for Link's session.
 */
typedef struct {
    lv_obj_t **obj;
    void (*build)(lv_obj_t *tile);
} page_t;

/* Home values. */
static lv_obj_t *s_home_wifi, *s_home_hatch, *s_home_ble, *s_home_sound, *s_home_sleep, *s_home_battery, *s_home_character,
    *s_about;

/* Wi-Fi page. */
static lv_obj_t *s_wifi_sw, *s_wifi_status, *s_wifi_saved, *s_wifi_scan_btn, *s_wifi_scan_lbl, *s_wifi_list;
static lv_obj_t *s_hotspot_btn, *s_hotspot_btn_lbl, *s_hotspot_info, *s_hotspot_qr, *s_hotspot_skip;
static char s_hotspot_qr_payload[96];
static uint32_t s_shown_scan_gen = UINT32_MAX;
static muse_wifi_ap_t s_aps[MAX_APS];
static muse_wifi_saved_t s_saved[MUSE_WIFI_SAVED_MAX];
static lv_obj_t *s_saved_vals[MUSE_WIFI_SAVED_MAX];
static int s_saved_n = -1;   /* as listed; -1 before the first fill */
static int s_forget_armed = -1;
static int64_t s_forget_armed_us;
static char s_join_ssid[MUSE_SSID_MAX + 1];

/* Hatch page. */
static lv_obj_t *s_hatch_status, *s_hatch_host, *s_hatch_vm, *s_hatch_token, *s_sdk_token;
static lv_obj_t *s_link_status, *s_link_reset_lbl;
static int64_t s_link_reset_armed_us;

/* Bluetooth page. */
static lv_obj_t *s_ble_sw, *s_ble_status;

/* Sound page. */
static lv_obj_t *s_spk_sw, *s_vol_val, *s_vol_sl, *s_gain_val, *s_gain_sl, *s_bright_val, *s_bright_sl, *s_mic_bar, *s_mic_val;

/* Sleep page. */
static const int SLEEP_CHOICES[] = { 0, 30, 60, 120, 300, 600 };
static const char *const SLEEP_NAMES[] = { "Never", "30 seconds", "1 minute", "2 minutes", "5 minutes", "10 minutes" };
#define SLEEP_COUNT (int)(sizeof(SLEEP_CHOICES) / sizeof(SLEEP_CHOICES[0]))
static lv_obj_t *s_sleep_checks[SLEEP_COUNT];

/* Battery page. */
static lv_obj_t *s_batt_status, *s_batt_level, *s_batt_drain, *s_batt_full, *s_batt_off, *s_batt_slept, *s_batt_wakes,
    *s_batt_busy, *s_batt_awake;
static int64_t s_batt_shown_us;

/* Character page (Rig2 firmware, the owner 2026-12-07): a two-column grid of
 * cards, each with a static rest render of the character. */
#define CHAR_CARD_W 147
#define CHAR_CARD_H 120
#define CHAR_PREVIEW_W 104
#define CHAR_PREVIEW_H 92

/* Static rest renders, one per card (built-ins + up to 8 SD).
 * This is a fixed EXT_RAM_BSS reservation of 13 x 104 x 92 x 2 =
 * 248,768 B of PSRAM whether or not any SD character loads.
 * Rendered once per boot and retained; the lv_image_dsc structs
 * point at them. */
static lv_obj_t *s_character_cards[MUSE_PIXEL_CARD_MAX];
static lv_image_dsc_t s_character_dsc[MUSE_PIXEL_CARD_MAX];
static uint16_t s_character_preview[MUSE_PIXEL_CARD_MAX][CHAR_PREVIEW_W * CHAR_PREVIEW_H] EXT_RAM_BSS_ATTR;
static bool s_character_preview_done[MUSE_PIXEL_CARD_MAX];
/* Double-tap gesture + highlight state, distinct from saved selection.
 * Reset on grid rebuild, scroll, and page exit. */
static character_tap_t s_char_tap;
static bool s_char_grid_wizard;
static int s_char_press_card = -1;
static int s_char_press_x, s_char_press_y;
static bool s_char_scrolled;

/* Text entry page. */
static lv_obj_t *s_text_title, *s_text_ta;
static lv_obj_t *s_text_kp;                 /* a screen under 2" */
static lv_obj_t *s_text_kb, *s_text_show;   /* a bigger one */
static text_done_cb_t s_text_done;
static lv_obj_t *s_text_back;

/* ---------- building blocks ---------- */

/* Network and phone names can have characters the fonts lack (muse_text.h). */
#define SHOWN_MAX 96

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    char shown[SHOWN_MAX];
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, muse_text_showable(text, shown, sizeof(shown)));
    return l;
}

static void set_text(lv_obj_t *l, const char *text)
{
    char shown[SHOWN_MAX];
    text = muse_text_showable(text, shown, sizeof(shown));
    if (strcmp(lv_label_get_text(l), text) != 0) {
        lv_label_set_text(l, text);
    }
}

static lv_obj_t *note(lv_obj_t *list, const char *text)
{
    lv_obj_t *l = label(list, &lv_font_montserrat_16, COLOR_DIM, text);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

static void go_back(void);

static void on_gesture(lv_event_t *e)
{
    (void)e;
    /* Dragging a slider right isn't a "back" swipe. */
    lv_obj_t *pressed = lv_indev_get_active_obj();
    if (pressed && lv_obj_check_type(pressed, &lv_slider_class)) {
        return;
    }
    if (lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_RIGHT) {
        lv_indev_wait_release(lv_indev_active());
        go_back();
    }
}

/* Swipe right on a page to go back. By default a swipe bubbles up past the
 * page to the screen, so the page has to stop it. */
static void catch_swipes(lv_obj_t *p)
{
    lv_obj_remove_flag(p, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(p, on_gesture, LV_EVENT_GESTURE, NULL);
}

static void on_back(lv_event_t *e)
{
    (void)e;
    go_back();
}

static lv_obj_t *back_button(lv_obj_t *p)
{
    lv_obj_t *b = lv_button_create(p);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, 56, 48);
    lv_obj_align(b, LV_ALIGN_TOP_MID, -112, 28);
    lv_obj_add_event_cb(b, on_back, LV_EVENT_CLICKED, NULL);
    lv_obj_t *arrow = label(b, &lv_font_montserrat_20, COLOR_ACCENT, LV_SYMBOL_LEFT);
    lv_obj_center(arrow);
    return b;
}

/* A page: title, optional back arrow, and a vertically scrolling column. */
static lv_obj_t *page(lv_obj_t *tile, const char *title, bool back, lv_obj_t **list_out)
{
    const bool compact = !muse_board->round && muse_board->height <= 240;
    const int list_top = compact ? (back ? 48 : 36) : LIST_TOP;
    lv_obj_t *p = lv_obj_create(tile);
    lv_obj_remove_style_all(p);
    /* Opaque black, flush with the tile: no card bg, border or shadow
     * of its own, and nothing underneath (tile, tileview, a previous
     * page) can show through or linger as a rectangle edge around
     * the content (wizard QR page, 2026-12-09). Explicit local
     * styles, so a theme re-apply cannot bring the default card
     * style back. The list inside stays transparent over this. */
    lv_obj_set_style_bg_color(p, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(p, 0, 0);
    lv_obj_set_style_pad_all(p, 0, 0);
    lv_obj_set_style_border_width(p, 0, 0);
    lv_obj_set_style_shadow_width(p, 0, 0);
    lv_obj_set_style_shadow_opa(p, LV_OPA_TRANSP, 0);
    lv_obj_set_size(p, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
    catch_swipes(p);

    lv_obj_t *t = label(p, compact ? &lv_font_montserrat_16 : &lv_font_unscii_16, COLOR_ACCENT, title);
    lv_obj_set_style_text_letter_space(t, compact ? 0 : 2, 0);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, compact ? (back ? 12 : 8) : 44);

    if (back) {
        lv_obj_t *b = back_button(p);
        if (compact) {
            lv_obj_set_size(b, 44, 44);
            lv_obj_align(b, LV_ALIGN_TOP_LEFT, 4, 0);
        }
    }

    lv_obj_t *list = lv_obj_create(p);
    lv_obj_remove_style_all(list);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_shadow_width(list, 0, 0);
    lv_obj_set_style_shadow_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_size(list, compact ? muse_board->width - 16 : LIST_W, muse_board->height - list_top);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, list_top);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(list, 10, 0);
    /* Clear the page dots on flat panels, or the bottom curve on round ones. */
    lv_obj_set_style_pad_bottom(list, compact ? 32 : 110, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    *list_out = list;
    return p;
}

static lv_obj_t *card(lv_obj_t *list, bool clickable)
{
    lv_obj_t *c = clickable ? lv_button_create(list) : lv_obj_create(list);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), ROW_H);
    lv_obj_set_style_radius(c, 18, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD), 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_pad_hor(c, 16, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c, 12, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

/* Tappable row: icon, text, right-aligned value. */
static lv_obj_t *row(lv_obj_t *list, const char *icon, const char *text, lv_obj_t **value_out,
                     lv_event_cb_t cb, void *user)
{
    lv_obj_t *c = card(list, true);
    if (icon) {
        label(c, &lv_font_montserrat_20, COLOR_ACCENT, icon);
    }
    lv_obj_t *t = label(c, &lv_font_montserrat_20, COLOR_TEXT, text);
    lv_obj_set_flex_grow(t, 1);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    if (value_out) {
        lv_obj_t *v = label(c, &lv_font_montserrat_16, COLOR_DIM, "");
        lv_obj_set_style_max_width(v, 130, 0);
        lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
        *value_out = v;
    }
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, user);
    return c;
}

static lv_obj_t *switch_row(lv_obj_t *list, const char *text, bool on, lv_event_cb_t cb)
{
    lv_obj_t *c = card(list, false);
    lv_obj_t *t = label(c, &lv_font_montserrat_20, COLOR_TEXT, text);
    lv_obj_set_flex_grow(t, 1);
    lv_obj_t *sw = lv_switch_create(c);
    lv_obj_set_size(sw, 60, 32);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x3a3358), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
    if (on) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, NULL);
    return sw;
}

static lv_obj_t *button(lv_obj_t *list, const char *text, uint32_t color, lv_event_cb_t cb, lv_obj_t **label_out)
{
    lv_obj_t *b = card(list, true);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *l = label(b, &lv_font_montserrat_20, color, text);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    if (label_out) {
        *label_out = l;
    }
    return b;
}

/* Label + value on one line, slider below. */
static lv_obj_t *slider(lv_obj_t *list, const char *text, int lo, int hi, int value, lv_obj_t **value_out,
                        lv_event_cb_t cb)
{
    lv_obj_t *c = lv_obj_create(list);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(c, 8, 0);
    lv_obj_set_style_pad_ver(c, 6, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);

    label(c, &lv_font_montserrat_20, COLOR_TEXT, text);
    lv_obj_t *v = label(c, &lv_font_montserrat_20, COLOR_ACCENT, "");
    lv_obj_align(v, LV_ALIGN_TOP_RIGHT, 0, 0);
    *value_out = v;

    lv_obj_t *s = lv_slider_create(c);
    lv_obj_set_width(s, lv_pct(94));
    lv_obj_set_height(s, 12);
    lv_obj_align(s, LV_ALIGN_TOP_MID, 0, 40);
    lv_slider_set_range(s, lo, hi);
    lv_slider_set_value(s, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s, lv_color_hex(0x2a2345), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, lv_color_hex(COLOR_TEXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s, 6, LV_PART_KNOB);
    lv_obj_set_ext_click_area(s, 16);
    lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s, cb, LV_EVENT_RELEASED, NULL);

    lv_obj_t *spacer = lv_obj_create(c);   /* room below the slider */
    lv_obj_remove_style_all(spacer);
    lv_obj_set_size(spacer, 1, 1);
    lv_obj_align(spacer, LV_ALIGN_TOP_LEFT, 0, 64);
    return s;
}

/* A column of rows inside the page's list, filled in later. */
static lv_obj_t *column(lv_obj_t *list)
{
    lv_obj_t *l = lv_obj_create(list);
    lv_obj_remove_style_all(l);
    lv_obj_set_size(l, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(l, 10, 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    return l;
}

/* Label and value, not tappable. */
static lv_obj_t *info_row(lv_obj_t *list, const char *text)
{
    lv_obj_t *c = card(list, false);
    lv_obj_set_height(c, 44);
    lv_obj_t *t = label(c, &lv_font_montserrat_16, COLOR_TEXT, text);
    lv_obj_set_flex_grow(t, 1);
    return label(c, &lv_font_montserrat_16, COLOR_ACCENT, "");
}

/* ---------- navigation ---------- */

static void drop(lv_obj_t *p)
{
    lv_obj_t **const pages[] = { &s_wifi, &s_hatch, &s_ble, &s_sound, &s_sleep, &s_battery, &s_power, &s_text,
                                 &s_character, &s_wizard };
    for (size_t i = 0; i < sizeof(pages) / sizeof(pages[0]); i++) {
        if (*pages[i] == p) {
            *pages[i] = NULL;
        }
    }
    lv_obj_delete_async(p);   /* we may be in one of its own events */
}

static void show(lv_obj_t *p)
{
    lv_obj_t *prev = s_current;
    if (prev == p) {
        return;
    }
    if (prev) {
        lv_obj_add_flag(prev, LV_OBJ_FLAG_HIDDEN);
    }
    if (prev == s_sound) {
        muse_voice_set_monitor(false);
    }
    if (prev == s_character || prev == s_wizard) {
        tap_reset(&s_char_tap); /* page exit: no stale pending tap */
    }
    lv_obj_remove_flag(p, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(p);   /* whole page incl. bg: no stale rectangle */
    s_current = p;
    if (p == s_sound) {
        muse_voice_set_monitor(true);
    }
    muse_ui_set_swipe_enabled(p == s_home);
    /* Home keeps nothing open; the text page returns to the page that opened it. */
    if (prev && prev != s_home && (p == s_home || prev == s_text)) {
        drop(prev);
    }
}

static void close_text(void);

static void wizard_finish(void);
static void go_back(void)
{
    if (s_current == s_wizard) {
        wizard_finish();
    } else if (s_current == s_text) {
        close_text();
    } else if (s_current != s_home) {
        show(s_home);
    }
}

static void on_nav(lv_event_t *e)
{
    const page_t *page = lv_event_get_user_data(e);
    if (!*page->obj) {
        page->build(s_tile);
    }
    show(*page->obj);
    muse_settings_ui_tick(true);   /* fill it in now, not at the next tick */
}

/* ---------- text entry ---------- */

/* Laid out for a 466 px screen; a smaller round one scales it about its centre. */
static int text_px(int v)
{
    return v * s_text_scale / 466;
}

static int text_y(int y)
{
    return muse_board->height / 2 + text_px(y - 233);
}

static void close_text(void)
{
    lv_textarea_set_text(s_text_ta, "");   /* don't leave secrets in the widget */
    show(s_text_back);
}

static void on_text_ready(lv_event_t *e)
{
    (void)e;
    text_done_cb_t done = s_text_done;
    char *text = strdup(lv_textarea_get_text(s_text_ta));
    close_text();
    if (done && text) {
        done(text);
    }
    if (text) {
        memset(text, 0, strlen(text));
        free(text);
    }
}

static void on_text_cancel(lv_event_t *e)
{
    (void)e;
    close_text();
}

static void on_text_show(lv_event_t *e)
{
    (void)e;
    bool pw = !lv_textarea_get_password_mode(s_text_ta);
    lv_textarea_set_password_mode(s_text_ta, pw);
    lv_label_set_text(lv_obj_get_child(s_text_show, 0), pw ? "Show" : "Hide");
}

/* Beside the keyboard's field, a button to show a password. */
static void fit_show_button(bool password)
{
    int w = text_px(300), show_w = 70, gap = 8;
    lv_obj_set_width(s_text_ta, password ? w - show_w - gap : w);
    lv_obj_align(s_text_ta, LV_ALIGN_TOP_MID, password ? -(show_w + gap) / 2 : 0, text_y(76));
    lv_obj_align(s_text_show, LV_ALIGN_TOP_MID, (w - show_w) / 2, text_y(76));
    lv_label_set_text(lv_obj_get_child(s_text_show, 0), "Show");
    if (password) {
        lv_obj_remove_flag(s_text_show, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_text_show, LV_OBJ_FLAG_HIDDEN);
    }
}

static void build_keyboard(void)
{
    s_text_show = lv_button_create(s_text);
    lv_obj_remove_style_all(s_text_show);
    lv_obj_set_size(s_text_show, 70, text_px(48));
    lv_obj_set_style_radius(s_text_show, 14, 0);
    lv_obj_set_style_bg_opa(s_text_show, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_text_show, lv_color_hex(COLOR_CARD), 0);
    lv_obj_add_event_cb(s_text_show, on_text_show, LV_EVENT_CLICKED, NULL);
    lv_obj_center(label(s_text_show, &lv_font_montserrat_16, COLOR_TEXT, "Show"));

    /* Inside the circle, or across the rest of the screen. */
    s_text_kb = lv_keyboard_create(s_text);
    int y = text_y(136);
    if (muse_board->round) {
        lv_obj_set_size(s_text_kb, text_px(384), text_px(206));
    } else {
        int w = muse_board->width - 16;
        int h = muse_board->height - y - 8;
        lv_obj_set_size(s_text_kb, w, LV_MIN(h, w * 206 / 384));
    }
    lv_obj_align(s_text_kb, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_opa(s_text_kb, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(s_text_kb, 2, 0);
    lv_obj_set_style_pad_gap(s_text_kb, 4, 0);
    lv_obj_set_style_text_font(s_text_kb, &lv_font_montserrat_20, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(s_text_kb, lv_color_hex(COLOR_CARD), LV_PART_ITEMS);
    lv_obj_set_style_text_color(s_text_kb, lv_color_hex(COLOR_TEXT), LV_PART_ITEMS);
    lv_obj_set_style_radius(s_text_kb, 8, LV_PART_ITEMS);
    lv_obj_set_style_border_width(s_text_kb, 0, LV_PART_ITEMS);
    lv_obj_remove_flag(s_text_kb, LV_OBJ_FLAG_GESTURE_BUBBLE);   /* a sloppy swipe mustn't lose the text */
    lv_keyboard_set_textarea(s_text_kb, s_text_ta);
    lv_obj_add_event_cb(s_text_kb, on_text_ready, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(s_text_kb, on_text_cancel, LV_EVENT_CANCEL, NULL);
}

static void build_text_page(lv_obj_t *tile)
{
    s_text = lv_obj_create(tile);
    lv_obj_remove_style_all(s_text);
    lv_obj_set_size(s_text, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(s_text, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_text, LV_OBJ_FLAG_HIDDEN);
    catch_swipes(s_text);
    lv_obj_t *back = back_button(s_text);

    /* Between the back arrow and its mirror image. */
    s_text_title = label(s_text, &lv_font_montserrat_20, COLOR_ACCENT, "");
    lv_obj_set_width(s_text_title, 150);
    lv_obj_set_style_text_align(s_text_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_text_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(s_text_title, LV_ALIGN_TOP_MID, 0, 40);

    const lv_font_t *font = &lv_font_montserrat_20;
    int h = text_px(48), border = 2;
    int pad = (h - 2 * border - lv_font_get_line_height(font)) / 2;
    s_text_ta = lv_textarea_create(s_text);
    lv_textarea_set_one_line(s_text_ta, true);
    lv_obj_set_size(s_text_ta, text_px(300), h);
    lv_obj_set_style_text_font(s_text_ta, font, 0);
    lv_obj_set_style_pad_ver(s_text_ta, pad > 0 ? pad : 0, 0);
    lv_obj_set_style_pad_hor(s_text_ta, 14, 0);
    lv_obj_set_style_bg_color(s_text_ta, lv_color_hex(COLOR_CARD), 0);
    lv_obj_set_style_text_color(s_text_ta, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_border_color(s_text_ta, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_border_width(s_text_ta, border, 0);
    lv_obj_set_style_radius(s_text_ta, 14, 0);
    lv_obj_set_style_text_font(s_text_ta, &lv_font_montserrat_16, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_color(s_text_ta, lv_color_hex(COLOR_DIM), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_add_state(s_text_ta, LV_STATE_FOCUSED);
    lv_obj_align(s_text_ta, LV_ALIGN_TOP_MID, 0, text_y(76));

    /* A full keyboard's keys are too small to hit on a screen under 2". */
    if (muse_board->diagonal_in >= 2.0f) {
        build_keyboard();
        return;
    }

    /* The keys out to the screen's edges, and the rest squeezed in above them:
     * the back arrow beside the field, the title over both. */
    lv_obj_align(s_text_title, LV_ALIGN_TOP_MID, 0, text_y(16));
    lv_obj_set_width(s_text_title, text_px(180));
    lv_obj_set_width(s_text_ta, text_px(224));
    lv_obj_align(s_text_ta, LV_ALIGN_TOP_MID, 0, text_y(44));
    lv_obj_set_size(back, text_px(48), h);
    lv_obj_align(back, LV_ALIGN_TOP_MID, -text_px(140), text_y(44));
    s_text_kp = muse_keypad_create(s_text, s_text_ta, muse_board->round);
    int top = text_y(98);
    lv_obj_set_size(s_text_kp, muse_board->width, muse_board->height - top);
    lv_obj_align(s_text_kp, LV_ALIGN_TOP_MID, 0, top);
    if (muse_board->round) {
        /* Lifts the bottom row's labels inside the circle. The button matrix
         * stretches edge keys' taps over padding up to LV_DPI_DEF / 10, and not
         * at all over more, so this much keeps them reaching the edge. */
        lv_obj_set_style_pad_bottom(s_text_kp, LV_DPI_DEF / 10, 0);
    }
    lv_obj_add_event_cb(s_text_kp, on_text_ready, LV_EVENT_READY, NULL);
}

/* The hint shows in the empty field, so keep it short. */
static void open_text(const char *title, const char *initial, bool password, int max_len, const char *hint,
                      text_done_cb_t done, lv_obj_t *back)
{
    if (!s_text) {
        build_text_page(s_tile);
    }
    set_text(s_text_title, title);
    lv_textarea_set_max_length(s_text_ta, max_len);
    lv_textarea_set_password_mode(s_text_ta, password);
    lv_textarea_set_text(s_text_ta, initial ? initial : "");
    lv_textarea_set_placeholder_text(s_text_ta, hint ? hint : "");
    if (s_text_kp) {
        muse_keypad_reset(s_text_kp, password);
    } else {
        lv_keyboard_set_mode(s_text_kb, LV_KEYBOARD_MODE_TEXT_LOWER);
        fit_show_button(password);
    }
    s_text_done = done;
    s_text_back = back;
    show(s_text);
}

/* ---------- Wi-Fi ---------- */

static void on_wifi_sw(lv_event_t *e)
{
    muse_settings_set_wifi_on(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_wifi_scan(lv_event_t *e)
{
    (void)e;
    muse_wifi_scan();
}

static void on_wifi_pass(const char *pass)
{
    muse_settings_set_wifi(s_join_ssid, pass);
}

static bool is_saved(const char *ssid)
{
    for (int i = 0; i < s_saved_n; i++) {
        if (!strcmp(s_saved[i].ssid, ssid)) {
            return true;
        }
    }
    return false;
}

/* A saved network asks again too, in case its password changed. */
static void on_wifi_ap(lv_event_t *e)
{
    const muse_wifi_ap_t *ap = &s_aps[(int)(intptr_t)lv_event_get_user_data(e)];
    strlcpy(s_join_ssid, ap->ssid, sizeof(s_join_ssid));
    if (ap->secure) {
        open_text(ap->ssid, "", true, MUSE_PASS_MAX, "Password", on_wifi_pass, s_wifi);
    } else {
        muse_settings_set_wifi(s_join_ssid, "");
    }
}

static void on_other_ssid(const char *ssid)
{
    if (!ssid[0]) {
        return;
    }
    strlcpy(s_join_ssid, ssid, sizeof(s_join_ssid));
    open_text(ssid, "", true, MUSE_PASS_MAX, "Empty if it's open", on_wifi_pass, s_wifi);
}

static void on_wifi_other(lv_event_t *e)
{
    (void)e;
    open_text("Other network", "", false, MUSE_SSID_MAX, "Network name", on_other_ssid, s_wifi);
}

/* Two taps within a few seconds forget a saved network. */
static void on_wifi_saved(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    int64_t now = esp_timer_get_time();
    if (s_forget_armed == i && now - s_forget_armed_us < 4000000) {
        muse_wifi_forget(s_saved[i].ssid);
        s_forget_armed = -1;
        return;
    }
    s_forget_armed = i;
    s_forget_armed_us = now;
}

static bool same_saved(const muse_wifi_saved_t *a, int n)
{
    if (n != s_saved_n) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        if (strcmp(a[i].ssid, s_saved[i].ssid) || a[i].hidden != s_saved[i].hidden) {
            return false;
        }
    }
    return true;
}

static void rebuild_saved_list(void)
{
    muse_wifi_saved_t saved[MUSE_WIFI_SAVED_MAX];
    int n = muse_wifi_saved(saved, MUSE_WIFI_SAVED_MAX);
    if (same_saved(saved, n)) {
        return;
    }
    memcpy(s_saved, saved, n * sizeof(saved[0]));
    s_saved_n = n;
    s_forget_armed = -1;
    s_shown_scan_gen = UINT32_MAX;   /* re-mark the saved ones in the scan list */
    lv_obj_clean(s_wifi_saved);
    if (n) {
        note(s_wifi_saved, "Saved networks");
    }
    for (int i = 0; i < n; i++) {
        row(s_wifi_saved, LV_SYMBOL_WIFI, saved[i].ssid, &s_saved_vals[i], on_wifi_saved, (void *)(intptr_t)i);
    }
}

static void tick_saved_list(const muse_wifi_status_t *w)
{
    if (s_forget_armed >= 0 && esp_timer_get_time() - s_forget_armed_us >= 4000000) {
        s_forget_armed = -1;
    }
    for (int i = 0; i < s_saved_n; i++) {
        const char *text = "";
        uint32_t color = COLOR_DIM;
        if (i == s_forget_armed) {
            text = "Tap to forget";
            color = COLOR_DANGER;
        } else if (w->state == MUSE_WIFI_CONNECTED && !strcmp(w->ssid, s_saved[i].ssid)) {
            text = "Connected";
            color = COLOR_OK;
        } else if (s_saved[i].hidden) {
            text = "Hidden";
        }
        set_text(s_saved_vals[i], text);
        lv_obj_set_style_text_color(s_saved_vals[i], lv_color_hex(color), 0);
    }
}

/* Returns true when fresh results include a saved network. */
static bool rebuild_scan_list(void)
{
    uint32_t gen;
    int n = muse_wifi_scan_results(s_aps, MAX_APS, &gen);
    if (gen == s_shown_scan_gen) {
        return false;
    }
    bool fresh = s_shown_scan_gen != UINT32_MAX, saved_seen = false;
    s_shown_scan_gen = gen;
    lv_obj_clean(s_wifi_list);
    for (int i = 0; i < n; i++) {
        lv_obj_t *v;
        row(s_wifi_list, NULL, s_aps[i].ssid, &v, on_wifi_ap, (void *)(intptr_t)i);
        bool saved = is_saved(s_aps[i].ssid);
        saved_seen |= saved;
        char buf[24];
        snprintf(buf, sizeof(buf), "%s%d dBm", saved ? "saved  " : (s_aps[i].secure ? "" : "open  "), s_aps[i].rssi);
        lv_label_set_text(v, buf);
    }
    if (gen && !n) {
        note(s_wifi_list, "No networks found");
    }
    return fresh && saved_seen;
}

/* Wi-Fi setup hotspot: phone joins MuseGadget-XXXXXX (QR below) and
 * picks the network on a web page, so nobody types on the keypad. */
static void on_hotspot_btn(lv_event_t *e)
{
    (void)e;
    muse_wifi_hotspot_status_t hs;
    muse_link_wifi_hotspot_status(&hs);
    if (hs.active) {
        muse_link_wifi_hotspot_stop();
    } else {
        muse_link_wifi_hotspot_start();
    }
}

static void on_hotspot_skip(lv_event_t *e)
{
    (void)e;
    muse_link_wifi_hotspot_skip();
}

#if LV_USE_QRCODE
/* QR paint with evidence + fallback (Step 0d). The canvas is I1:
 * 168x168 needs only ~3.6 KB (PSRAM via lv_malloc), so a black box
 * is a paint/invalidate failure, not a big alloc: lv_qrcode_update
 * invalidates BEFORE painting and never after, and the old code
 * cached the payload before checking the result, so one failed
 * update was never retried. Now: white opaque bg (never a black
 * box), check the result, invalidate after paint, cache only on
 * success (retry next tick), log heap (never the password). The
 * SSID+password text under the QR is the manual fallback. */
static bool qr_paint(lv_obj_t *qr, const char *payload, char *cache, size_t cache_sz)
{
    if (!qr || !strcmp(payload, cache)) {
        return true;
    }
    lv_result_t r = lv_qrcode_update(qr, payload, strlen(payload));
    ESP_LOGI("muse_qr", "qrcode update %s; heap internal %u (largest %u), psram %u",
             r == LV_RESULT_OK ? "ok" : "FAILED",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    if (r != LV_RESULT_OK) {
        return false;   /* cache untouched: retried next tick */
    }
    strlcpy(cache, payload, cache_sz);
    lv_obj_invalidate(qr);
    return true;
}
static void qr_style(lv_obj_t *qr)
{
    lv_obj_remove_style_all(qr);
    lv_obj_set_style_bg_color(qr, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(qr, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(qr, 0, 0);
    lv_obj_set_style_shadow_opa(qr, LV_OPA_TRANSP, 0);
}
#endif

static void tick_hotspot(void)
{
    muse_wifi_hotspot_status_t hs;
    muse_link_wifi_hotspot_status(&hs);
    set_text(s_hotspot_btn_lbl, hs.active ? "Stop setup hotspot" : "Wi-Fi setup hotspot");
    lv_obj_set_flag(s_hotspot_info, LV_OBJ_FLAG_HIDDEN, !hs.active);
    lv_obj_set_flag(s_hotspot_skip, LV_OBJ_FLAG_HIDDEN, !hs.active);
    if (s_hotspot_qr) {
        lv_obj_set_flag(s_hotspot_qr, LV_OBJ_FLAG_HIDDEN, !hs.active);
    }
    if (!hs.active) {
        s_hotspot_qr_payload[0] = '\0';
        return;
    }
    char buf[192];
    snprintf(buf, sizeof(buf),
             "Scan the QR code, or join\n%s\nPassword: %s\n%s (%d:%02d left)",
             hs.ssid, hs.password, hs.message, hs.seconds_left / 60,
             hs.seconds_left % 60);
    set_text(s_hotspot_info, buf);
#if LV_USE_QRCODE
    char payload[96];
    snprintf(payload, sizeof(payload), "WIFI:S:%s;T:WPA;P:%s;;", hs.ssid,
             hs.password);
    if (!qr_paint(s_hotspot_qr, payload, s_hotspot_qr_payload,
                  sizeof(s_hotspot_qr_payload))) {
        /* Text fallback is already in s_hotspot_info above. */
        lv_obj_add_flag(s_hotspot_qr, LV_OBJ_FLAG_HIDDEN);
    } else if (s_hotspot_qr) {
        lv_obj_remove_flag(s_hotspot_qr, LV_OBJ_FLAG_HIDDEN);
    }
#endif
}

static void build_wifi_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_wifi = page(tile, "WI-FI", true, &list);
    s_shown_scan_gen = UINT32_MAX;   /* the lists start empty */
    s_saved_n = -1;
    s_forget_armed = -1;
    s_wifi_sw = switch_row(list, "Wi-Fi", muse_settings_wifi_on(), on_wifi_sw);
    s_wifi_status = note(list, "");
    s_hotspot_btn = button(list, LV_SYMBOL_WIFI "  Wi-Fi setup hotspot", COLOR_ACCENT,
                           on_hotspot_btn, &s_hotspot_btn_lbl);
    s_hotspot_qr_payload[0] = '\0';
#if LV_USE_QRCODE
    s_hotspot_qr = lv_qrcode_create(list);
    qr_style(s_hotspot_qr);
    lv_qrcode_set_size(s_hotspot_qr, 168);
    lv_qrcode_set_dark_color(s_hotspot_qr, lv_color_black());
    lv_qrcode_set_light_color(s_hotspot_qr, lv_color_white());
    lv_qrcode_set_quiet_zone(s_hotspot_qr, true);
    lv_obj_set_style_align(s_hotspot_qr, LV_ALIGN_CENTER, 0);
#else
    s_hotspot_qr = NULL;
#endif
    s_hotspot_info = note(list, "");
    s_hotspot_skip = button(list, "Skip - use without Wi-Fi", COLOR_DIM,
                            on_hotspot_skip, NULL);

    s_wifi_saved = column(list);
    s_wifi_scan_btn = button(list, LV_SYMBOL_REFRESH "  Scan for networks", COLOR_ACCENT, on_wifi_scan, &s_wifi_scan_lbl);
    s_wifi_list = column(list);

    row(list, LV_SYMBOL_EDIT, "Other network...", NULL, on_wifi_other, NULL);
    lv_obj_t *mac = info_row(list, "MAC address");
    uint8_t m[6];
    if (esp_read_mac(m, ESP_MAC_WIFI_STA) == ESP_OK) {
        char buf[18];
        snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
        lv_label_set_text(mac, buf);
    }
    note(list, "Muse remembers up to 8 networks and joins the strongest one in range. Tap a saved one twice to "
               "forget it.");
}

static void tick_wifi(void)
{
    muse_wifi_status_t w;
    muse_wifi_status(&w);
    char buf[128];
    switch (w.state) {
    case MUSE_WIFI_OFF:
        strlcpy(buf, "Wi-Fi is off", sizeof(buf));
        break;
    case MUSE_WIFI_NO_NETWORK:
        strlcpy(buf, "No saved networks. Scan and pick one.", sizeof(buf));
        break;
    case MUSE_WIFI_CONNECTING:
        snprintf(buf, sizeof(buf), "Joining %s\n%s", w.ssid, w.detail);
        break;
    case MUSE_WIFI_CONNECTED:
        snprintf(buf, sizeof(buf), "Connected to %s\n%s  -  %d dBm", w.ssid, w.ip, w.rssi);
        break;
    case MUSE_WIFI_NOT_NEARBY:
        strlcpy(buf, "No saved network nearby\nLooking again within a minute", sizeof(buf));
        break;
    case MUSE_WIFI_FAILED:
    default:
        snprintf(buf, sizeof(buf), "Couldn't join %s\n%s", w.ssid, w.detail);
        break;
    }
    set_text(s_wifi_status, buf);
    lv_obj_set_style_text_color(s_wifi_status, lv_color_hex(w.state == MUSE_WIFI_CONNECTED ? COLOR_OK :
                                                            w.state == MUSE_WIFI_FAILED ? COLOR_WARN : COLOR_DIM), 0);

    bool on = w.state != MUSE_WIFI_OFF;
    if (on != lv_obj_has_state(s_wifi_sw, LV_STATE_CHECKED)) {
        lv_obj_set_state(s_wifi_sw, LV_STATE_CHECKED, on);
    }
    lv_obj_set_flag(s_wifi_scan_btn, LV_OBJ_FLAG_HIDDEN, !on);
    lv_obj_set_flag(s_wifi_list, LV_OBJ_FLAG_HIDDEN, !on);
    tick_hotspot();
    set_text(s_wifi_scan_lbl, muse_wifi_scanning() ? "Scanning..." : LV_SYMBOL_REFRESH "  Scan for networks");
    rebuild_saved_list();
    tick_saved_list(&w);
    /* The scan found one: join it now rather than at the next look. */
    if (rebuild_scan_list() && w.state == MUSE_WIFI_NOT_NEARBY) {
        muse_wifi_apply();
    }
}

/* ---------- Hatch ---------- */

static void on_hatch_host_done(const char *text) { muse_settings_set_hatch_host(text); }
static void on_hatch_vm_done(const char *text) { muse_settings_set_hatch_vm(text); }

static void on_hatch_token_done(const char *text)
{
    if (text[0]) {
        muse_settings_set_hatch_token(text, false);
    }
}

static void on_hatch_host(lv_event_t *e)
{
    (void)e;
    char host[MUSE_HOST_MAX + 1];
    muse_settings_hatch_host(host);
    open_text("Muse server", host, false, MUSE_HOST_MAX, "Empty for the default", on_hatch_host_done, s_hatch);
}

static void on_hatch_vm(lv_event_t *e)
{
    (void)e;
    char vm[MUSE_VM_MAX + 1];
    muse_settings_hatch_vm(vm);
    open_text("VM ID", vm, false, MUSE_VM_MAX, "Optional", on_hatch_vm_done, s_hatch);
}

static void on_hatch_token(lv_event_t *e)
{
    (void)e;
    open_text("Device token", "", true, MUSE_TOKEN_MAX, "Empty keeps the current one", on_hatch_token_done, s_hatch);
}

static void on_hatch_test(lv_event_t *e)
{
    (void)e;
    muse_hatch_test();
}

/* Two taps within a few seconds: this wipes Wi-Fi and the Muse app pairing. */
static void on_link_reset(lv_event_t *e)
{
    (void)e;
    int64_t now = esp_timer_get_time();
    if (s_link_reset_armed_us && now - s_link_reset_armed_us < 5000000) {
        set_text(s_link_reset_lbl, "Resetting...");
        muse_link_reset_setup();
        return;
    }
    s_link_reset_armed_us = now;
    set_text(s_link_reset_lbl, "Tap again to reset");
}

static void build_hatch_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_hatch = page(tile, "MUSE", true, &list);
    s_link_reset_armed_us = 0;
    s_link_status = note(list, "");
    button(list, "Reset pairing", COLOR_DANGER, on_link_reset, &s_link_reset_lbl);
    s_hatch_status = note(list, "");
    row(list, NULL, "Server", &s_hatch_host, on_hatch_host, NULL);
    row(list, NULL, "VM ID", &s_hatch_vm, on_hatch_vm, NULL);
    row(list, NULL, "Device token", &s_hatch_token, on_hatch_token, NULL);
    s_sdk_token = info_row(list, "SDK token");
    button(list, "Test connection", COLOR_ACCENT, on_hatch_test, NULL);
    note(list, "Pair with the Muse app to use your account; a device token here overrides it, and a long one is "
               "easier to send over Bluetooth. The VM ID picks one of your VMs. "
               "No SDK token? Paste it on the Wi-Fi setup hotspot page, or put it in token.txt on the SD card "
               "and reboot; the file is imported at boot and stays on the card. "
               "Reset pairing forgets Wi-Fi, the app pairing and any SD-imported SDK token, then restarts.");
}

static void tick_hatch(void)
{
    char link[64];
    snprintf(link, sizeof(link), "Muse app: %s\n%s", muse_link_hatch_linked() ? "paired" : "not paired",
             muse_link_state_name(muse_link_state()));
    set_text(s_link_status, link);
    if (s_link_reset_armed_us && esp_timer_get_time() - s_link_reset_armed_us >= 5000000) {
        s_link_reset_armed_us = 0;
        set_text(s_link_reset_lbl, "Reset pairing");
    }

    muse_hatch_status_t h;
    muse_hatch_status(&h);
    char buf[96];
    snprintf(buf, sizeof(buf), "%s\n%s", muse_hatch_state_name(h.state), h.detail);
    set_text(s_hatch_status, buf);
    lv_obj_set_style_text_color(s_hatch_status, lv_color_hex(h.state == MUSE_HATCH_REACHABLE ? COLOR_OK :
                                                             h.state == MUSE_HATCH_UNREACHABLE ? COLOR_WARN : COLOR_DIM), 0);

    char host[MUSE_HOST_MAX + 1], vm[MUSE_VM_MAX + 1];
    muse_settings_hatch_host(host);
    muse_settings_hatch_vm(vm);
    set_text(s_hatch_host, host);
    set_text(s_hatch_vm, vm[0] ? vm : "Not set");
    size_t n = muse_settings_hatch_token_len();
    snprintf(buf, sizeof(buf), n ? "Set (%u chars)" : "Not set", (unsigned)n);
    set_text(s_hatch_token, buf);
    muse_link_sdk_token_status(buf, sizeof(buf));
    set_text(s_sdk_token, buf);
}

/* ---------- Bluetooth ---------- */

static void on_ble_sw(lv_event_t *e)
{
    muse_settings_set_ble_on(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_ble_forget(lv_event_t *e)
{
    (void)e;
    muse_ble_forget_all();
}

static void build_ble_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_ble = page(tile, "BLUETOOTH", true, &list);
    s_ble_sw = switch_row(list, "Phone setup", muse_settings_ble_on(), on_ble_sw);
    s_ble_status = note(list, "");
    button(list, "Forget paired phones", COLOR_DANGER, on_ble_forget, NULL);
    note(list, "When on, Muse is visible to phones nearby. Open tools/ble_setup.html in Chrome, "
               "connect, and enter the code Muse shows to pair.");
}

static void tick_ble(void)
{
    muse_ble_status_t b;
    muse_ble_status(&b);
    char buf[96];
    switch (b.state) {
    case MUSE_BLE_OFF:
        strlcpy(buf, "Off", sizeof(buf));
        break;
    case MUSE_BLE_ADVERTISING:
        snprintf(buf, sizeof(buf), "Visible as %s", b.name);
        break;
    case MUSE_BLE_CONNECTED:
    default:
        snprintf(buf, sizeof(buf), "Phone connected\n%s", b.secure ? "Paired" : "Waiting for pairing");
        break;
    }
    set_text(s_ble_status, buf);
    lv_obj_set_style_text_color(s_ble_status, lv_color_hex(b.state == MUSE_BLE_CONNECTED && b.secure ? COLOR_OK : COLOR_DIM), 0);
    bool on = muse_settings_ble_on();
    if (on != lv_obj_has_state(s_ble_sw, LV_STATE_CHECKED)) {
        lv_obj_set_state(s_ble_sw, LV_STATE_CHECKED, on);
    }
}

/* ---------- Sound ---------- */

static void set_val(lv_obj_t *l, const char *fmt, int v)
{
    char buf[16];
    snprintf(buf, sizeof(buf), fmt, v);
    set_text(l, buf);
}

static void on_speaker_sw(lv_event_t *e)
{
    muse_settings_set_speaker_on(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_volume(lv_event_t *e)
{
    int v = lv_slider_get_value(s_vol_sl);
    set_val(s_vol_val, "%d%%", v);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        muse_settings_set_volume(v);
        muse_voice_request_chirp();
    } else {
        muse_audio_set_volume(v);
    }
}

static void on_gain(lv_event_t *e)
{
    int db = lv_slider_get_value(s_gain_sl) * 3;
    set_val(s_gain_val, "%d dB", db);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        muse_settings_set_mic_gain(db);
    } else {
        muse_audio_set_mic_gain(db);
    }
}

static void on_bright(lv_event_t *e)
{
    int v = lv_slider_get_value(s_bright_sl);
    set_val(s_bright_val, "%d%%", v);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        muse_settings_set_brightness(v);
    } else {
        muse_ui_preview_brightness(v);
    }
}

static void build_sound_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_sound = page(tile, "SOUND", true, &list);
    s_spk_sw = switch_row(list, "Speaker", muse_settings_speaker_on(), on_speaker_sw);
    s_vol_sl = slider(list, "Volume", 0, 100, muse_settings_volume(), &s_vol_val, on_volume);
    s_gain_sl = slider(list, "Mic gain", 0, MUSE_MIC_GAIN_MAX / 3, muse_settings_mic_gain() / 3, &s_gain_val, on_gain);

    lv_obj_t *meter = lv_obj_create(list);
    lv_obj_remove_style_all(meter);
    lv_obj_set_size(meter, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(meter, 8, 0);
    lv_obj_remove_flag(meter, LV_OBJ_FLAG_SCROLLABLE);
    label(meter, &lv_font_montserrat_16, COLOR_DIM, "Mic level");
    s_mic_val = label(meter, &lv_font_montserrat_16, COLOR_DIM, "");
    lv_obj_align(s_mic_val, LV_ALIGN_TOP_RIGHT, 0, 0);
    s_mic_bar = lv_bar_create(meter);
    lv_obj_set_size(s_mic_bar, lv_pct(94), 10);
    lv_obj_align(s_mic_bar, LV_ALIGN_TOP_MID, 0, 26);
    lv_bar_set_range(s_mic_bar, 0, 60);   /* -70..-10 dBFS */
    lv_obj_set_style_bg_color(s_mic_bar, lv_color_hex(0x2a2345), LV_PART_MAIN);
    lv_obj_set_style_anim_duration(s_mic_bar, 80, 0);
    note(list, "Talk at arm's length: the bar should reach green (-30 to -15 dBFS) without going orange.");

    s_bright_sl = slider(list, "Brightness", 10, 100, muse_settings_brightness(), &s_bright_val, on_bright);

    set_val(s_vol_val, "%d%%", muse_settings_volume());
    set_val(s_gain_val, "%d dB", muse_settings_mic_gain() / 3 * 3);
    set_val(s_bright_val, "%d%%", muse_settings_brightness());
}

static void tick_sound(void)
{
    bool on = muse_settings_speaker_on();   /* also toggled from the face */
    if (on != lv_obj_has_state(s_spk_sw, LV_STATE_CHECKED)) {
        lv_obj_set_state(s_spk_sw, LV_STATE_CHECKED, on);
    }
    float db = muse_voice_monitor_db();
    int v = (int)(db + 70.0f);
    v = v < 0 ? 0 : (v > 60 ? 60 : v);
    lv_bar_set_value(s_mic_bar, v, LV_ANIM_ON);
    uint32_t color = db > -12.0f ? COLOR_WARN : (db > -30.0f ? COLOR_OK : COLOR_ACCENT);
    lv_obj_set_style_bg_color(s_mic_bar, lv_color_hex(color), LV_PART_INDICATOR);
    set_val(s_mic_val, "%d dBFS", (int)db);
}

/* ---------- Sleep ---------- */

static void on_sleep_choice(lv_event_t *e)
{
    muse_settings_set_sleep_s(SLEEP_CHOICES[(int)(intptr_t)lv_event_get_user_data(e)]);
}

static void on_sleep_now(lv_event_t *e)
{
    (void)e;
    muse_state_set_asleep(true);
}

static void build_sleep_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_sleep = page(tile, "AUTO-SLEEP", true, &list);
    note(list, "Turn the screen off after Muse has been idle for:");
    for (int i = 0; i < SLEEP_COUNT; i++) {
        row(list, NULL, SLEEP_NAMES[i], &s_sleep_checks[i], on_sleep_choice, (void *)(intptr_t)i);
        lv_obj_set_style_text_color(s_sleep_checks[i], lv_color_hex(COLOR_ACCENT), 0);
    }
    button(list, LV_SYMBOL_EYE_CLOSE "  Sleep now", COLOR_ACCENT, on_sleep_now, NULL);
    note(list, "Tap the screen or press either button to wake.");
}

static const char *sleep_name(int secs)
{
    for (int i = 0; i < SLEEP_COUNT; i++) {
        if (SLEEP_CHOICES[i] == secs) {
            return SLEEP_NAMES[i];
        }
    }
    return "Custom";
}

static void tick_sleep(void)
{
    int cur = muse_settings_sleep_s();
    for (int i = 0; i < SLEEP_COUNT; i++) {
        set_text(s_sleep_checks[i], SLEEP_CHOICES[i] == cur ? LV_SYMBOL_OK : "");
    }
}

/* ---------- Character ---------- */

static void tick_character(void)
{
    int cur = muse_settings_character(); /* effective slot */
    int n = muse_pixel_character_card_count();
    for (int i = 0; i < n; i++) {
        lv_obj_t *c = s_character_cards[i];
        if (!c) continue;
        bool sel = muse_pixel_character_card_slot(i) == cur;
        bool hl = s_char_tap.highlighted_card == i;
        /* Selected: accent border + pressed bg. Highlighted only:
         * green border, normal bg. tick never erases the highlight. */
        lv_obj_set_style_border_width(c, sel ? 3 : (hl ? 2 : 0), 0);
        lv_obj_set_style_border_color(c, lv_color_hex(sel ? COLOR_ACCENT : COLOR_OK), 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(sel ? COLOR_CARD_PRESSED : COLOR_CARD), 0);
    }
}

static void wizard_advance(void);
static void character_select_card(int card)
{
    int slot = muse_pixel_character_card_slot(card);
    muse_pixel_set_character(slot); /* save + apply */
    tap_reset(&s_char_tap);
    if (s_char_grid_wizard) {
        wizard_advance(); /* character is last: finish (rerun -> Settings home) */
    } else {
        show(s_home); /* nav reset BEFORE face, or swipe-back lands here */
        muse_ui_show_face();
    }
}

static void on_character_done(lv_event_t *e)
{
    (void)e;
    int card = -1;
    if (tap_done_action(&s_char_tap, &card) == TAP_DONE_SELECT) {
        character_select_card(card); /* highlighted card wins */
    } else if (s_char_grid_wizard) {
        wizard_advance(); /* keep current: write nothing */
    } else {
        /* Keep current: write NOTHING. Re-applying the effective
         * character here would, when the saved SD character is
         * missing (effective Mapupu), erase the retained char_sd
         * record and destroy the saved selection. The face already
         * shows the effective character. */
        tap_reset(&s_char_tap);
        show(s_home);
        muse_ui_show_face();
    }
}

static void on_character_press(lv_event_t *e)
{
    lv_point_t pt;
    lv_indev_get_point(lv_indev_active(), &pt);
    s_char_press_card = (int)(intptr_t)lv_event_get_user_data(e);
    s_char_press_x = pt.x;
    s_char_press_y = pt.y;
    s_char_scrolled = false;
}

static void on_character_pressing(lv_event_t *e)
{
    (void)e;
    lv_point_t pt;
    lv_indev_get_point(lv_indev_active(), &pt);
    int dx = pt.x - s_char_press_x, dy = pt.y - s_char_press_y;
    if (dx * dx + dy * dy > TAP_SLOP_PX * TAP_SLOP_PX) {
        s_char_scrolled = true; /* drag: this touch cannot become a tap */
        tap_on_move(&s_char_tap, pt.x, pt.y);
    }
}

static void on_character_release(lv_event_t *e)
{
    int card = (int)(intptr_t)lv_event_get_user_data(e);
    lv_point_t pt;
    lv_indev_get_point(lv_indev_active(), &pt);
    int dx = pt.x - s_char_press_x, dy = pt.y - s_char_press_y;
    if (s_char_scrolled || card != s_char_press_card ||
        dx * dx + dy * dy > TAP_SLOP_PX * TAP_SLOP_PX) {
        tap_on_scroll(&s_char_tap);
        s_char_press_card = -1;
        tick_character();
        return;
    }
    s_char_press_card = -1;
    tap_event_t ev = tap_on_tap(&s_char_tap,
                                s_char_grid_wizard ? TAP_CTX_WIZARD : TAP_CTX_SETTINGS,
                                card, pt.x, pt.y, esp_timer_get_time() / 1000);
    if (ev == TAP_EVENT_SELECT_RETURN_FACE || ev == TAP_EVENT_SELECT_ADVANCE) {
        character_select_card(card);
    } else {
        tick_character(); /* single tap: highlight only, survives ticks */
    }
}

static lv_obj_t *s_scroll_hooked;
static void on_character_list_deleted(lv_event_t *e)
{
    (void)e;
    s_scroll_hooked = NULL;
}

static void on_character_scroll(lv_event_t *e)
{
    (void)e;
    s_char_scrolled = true;
    tap_on_scroll(&s_char_tap); /* scroll + momentum cancel pending tap */
}

/* The two-column character grid, shared by the Character page and the
 * first-boot wizard's character step. */
static void build_character_grid(lv_obj_t *list, bool wizard)
{
    tap_reset(&s_char_tap); /* rebuild resets highlight + pending */
    s_char_press_card = -1;
    s_char_grid_wizard = wizard; /* grid builds before show(), so pass it in */
    note(list, "Double-tap to choose");
    if (muse_settings_saved_sd_missing()) {
        char buf[160];
        const char *reason = muse_sd_character_unloadable_reason(muse_settings_saved_sd_id());
        if (reason) {
            snprintf(buf, sizeof(buf), "%s could not load from the SD card (%s). Showing Mapupu.",
                     muse_settings_saved_sd_name(), reason);
        } else {
            snprintf(buf, sizeof(buf), "%s is on a missing SD card. Showing Mapupu.",
                     muse_settings_saved_sd_name());
        }
        note(list, buf);
    }
    if (muse_sd_character_skipped_count() > 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "%d character file(s) skipped: %s",
                 muse_sd_character_skipped_count(), muse_sd_character_last_skipped());
        note(list, buf);
    }
    /* Scroll/drag cancel for the gesture machine (once per list). */
    if (s_scroll_hooked != list) {
        s_scroll_hooked = list;
        lv_obj_add_event_cb(list, on_character_scroll, LV_EVENT_SCROLL_BEGIN, NULL);
        lv_obj_add_event_cb(list, on_character_scroll, LV_EVENT_SCROLL_END, NULL);
        lv_obj_add_event_cb(list, on_character_list_deleted, LV_EVENT_DELETE, NULL);
    }
    /* Two-column grid of 147x120 cards (8 px gaps; 2x147+8=302 px in
     * the 304 px list on the 320x240 board). Built-ins first, then SD
     * characters; the page list scrolls vertically (scrollbar off). */
    lv_obj_t *grid = lv_obj_create(list);
    lv_obj_remove_style_all(grid);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_shadow_width(grid, 0, 0);
    lv_obj_set_style_shadow_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_size(grid, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(grid, 8, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

    int n = muse_pixel_character_card_count();
    for (int i = 0; i < n; i++) {
        int slot = muse_pixel_character_card_slot(i);
        if (!s_character_preview_done[i]) {
            muse_pixel_render_preview(slot, s_character_preview[i], CHAR_PREVIEW_W, CHAR_PREVIEW_H,
                                      COLOR_CARD);
            s_character_preview_done[i] = true; /* once per boot, retained */
        }
        s_character_dsc[i].header.magic = LV_IMAGE_HEADER_MAGIC;
        s_character_dsc[i].header.cf = LV_COLOR_FORMAT_RGB565;
        s_character_dsc[i].header.w = CHAR_PREVIEW_W;
        s_character_dsc[i].header.h = CHAR_PREVIEW_H;
        s_character_dsc[i].header.stride = CHAR_PREVIEW_W * sizeof(uint16_t);
        s_character_dsc[i].data_size = (size_t)CHAR_PREVIEW_W * CHAR_PREVIEW_H * sizeof(uint16_t);
        s_character_dsc[i].data = (const uint8_t *)s_character_preview[i];

        lv_obj_t *c = lv_button_create(grid);
        lv_obj_remove_style_all(c);
        lv_obj_set_size(c, CHAR_CARD_W, CHAR_CARD_H);
        lv_obj_set_style_radius(c, 18, 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD), 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD_PRESSED), LV_STATE_PRESSED);
        lv_obj_set_style_shadow_width(c, 0, 0);
        lv_obj_set_style_shadow_opa(c, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_all(c, 6, 0);
        lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(c, 4, 0);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(c, on_character_press, LV_EVENT_PRESSED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(c, on_character_pressing, LV_EVENT_PRESSING, (void *)(intptr_t)i);
        lv_obj_add_event_cb(c, on_character_release, LV_EVENT_RELEASED, (void *)(intptr_t)i);
        lv_obj_add_event_cb(c, on_character_scroll, LV_EVENT_PRESS_LOST, NULL);
        s_character_cards[i] = c;

        lv_obj_t *img = lv_image_create(c);
        lv_image_set_src(img, &s_character_dsc[i]);
        lv_obj_t *name = label(c, &lv_font_montserrat_16, COLOR_TEXT,
                               muse_pixel_character_card_name(i));
        lv_obj_set_width(name, CHAR_CARD_W - 12);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    }
    for (int i = n; i < MUSE_PIXEL_CARD_MAX; i++) {
        s_character_cards[i] = NULL;
    }
    tick_character();
}

static void build_character_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_character = page(tile, "CHARACTER", true, &list);
    build_character_grid(list, false);
    button(list, "Done", COLOR_ACCENT, on_character_done, NULL);
    note(list, "Rig2 characters are idle-only for now: they keep their smile while Muse talks.");
}

/* ---------- Battery ---------- */

static void on_battery_reset(lv_event_t *e)
{
    (void)e;
    muse_battery_reset();
    s_batt_shown_us = 0;   /* show it now */
}

static void build_battery_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_battery = page(tile, "BATTERY", true, &list);
    s_batt_shown_us = 0;
    s_batt_status = note(list, "");
    s_batt_level = info_row(list, "Battery");
    s_batt_drain = info_row(list, "Used");
    s_batt_full = info_row(list, "A full charge");
    s_batt_off = info_row(list, "Screen off");
    s_batt_slept = info_row(list, "Chip asleep");
    s_batt_wakes = info_row(list, "Wakes");
    s_batt_busy = info_row(list, "CPU busy");
    s_batt_awake = note(list, "");
    button(list, LV_SYMBOL_REFRESH "  Start over", COLOR_ACCENT, on_battery_reset, NULL);
    note(list, "Measures from unplugging USB until it's plugged back in. The gauge moves in 1% steps, so give it a "
               "few hours. Chip asleep is time in light sleep; CPU busy is time a core was running a task.");
}

/* A per-mille figure as a percentage. */
static void set_pm(lv_obj_t *l, int pm)
{
    char buf[16] = "-";
    if (pm >= 0) {
        snprintf(buf, sizeof(buf), "%d.%d%%", pm / 10, pm % 10);
    }
    set_text(l, buf);
}

static void tick_battery(void)
{
    int64_t now = esp_timer_get_time();
    if (s_batt_shown_us && now - s_batt_shown_us < 1000000) {
        return;
    }
    s_batt_shown_us = now;
    muse_battery_t b;
    muse_battery_read(&b);
    muse_power_t p = muse_state_power();
    char buf[96], t[24];

    int h = (int)(b.secs / 3600), m = (int)(b.secs / 60 % 60);
    if (h) {
        snprintf(t, sizeof(t), "%d h %d min", h, m);
    } else {
        snprintf(t, sizeof(t), "%d min", m);
    }
    if (!b.started) {
        strlcpy(buf, p.battery_pct < 0 ? "No battery" : "Unplug USB to start measuring.", sizeof(buf));
    } else {
        snprintf(buf, sizeof(buf), b.running ? "On battery for %s" : "Last run: %s on battery", t);
    }
    set_text(s_batt_status, buf);

    if (p.battery_pct < 0) {
        strlcpy(buf, "None", sizeof(buf));
    } else if (p.battery_mv) {
        snprintf(buf, sizeof(buf), "%s%d%%  %d.%02d V", p.charging ? LV_SYMBOL_CHARGE " " : "", p.battery_pct,
                 p.battery_mv / 1000, p.battery_mv % 1000 / 10);
    } else {
        snprintf(buf, sizeof(buf), "%s%d%%", p.charging ? LV_SYMBOL_CHARGE " " : "", p.battery_pct);
    }
    set_text(s_batt_level, buf);

    int used = b.pct_start - b.pct_now, rate10, full_h;
    if (!b.started) {
        set_text(s_batt_drain, "-");
        set_text(s_batt_full, "-");
    } else if (muse_battery_drain(&b, &rate10, &full_h)) {
        snprintf(buf, sizeof(buf), "%d%%, %d.%d%%/h", used, rate10 / 10, rate10 % 10);
        set_text(s_batt_drain, buf);
        snprintf(buf, sizeof(buf), "lasts ~%d h", full_h);
        set_text(s_batt_full, buf);
    } else {
        snprintf(buf, sizeof(buf), "%d%% so far", used > 0 ? used : 0);
        set_text(s_batt_drain, buf);
        set_text(s_batt_full, "measuring");
    }

    set_pm(s_batt_off, b.started ? b.screen_off_pm : -1);
    set_pm(s_batt_slept, b.started ? b.slept_pm : -1);
    set_pm(s_batt_busy, b.started ? b.busy_pm : -1);
    if (b.started && b.secs && b.slept_pm >= 0) {
        int per10 = (int)(b.sleeps * 10LL / b.secs);
        snprintf(buf, sizeof(buf), "%d.%d/s", per10 / 10, per10 % 10);
        set_text(s_batt_wakes, buf);
    } else {
        set_text(s_batt_wakes, "-");
    }
    buf[0] = '\0';
    if (b.started && b.awake[0]) {
        snprintf(buf, sizeof(buf), "Also kept awake by: %s", b.awake);
    }
    set_text(s_batt_awake, buf);
}

/* ---------- Power ---------- */

static void on_power_off(lv_event_t *e)
{
    (void)e;
    show(s_home);
    muse_ui_show_face();
    muse_input_request_power_off();
}

static void build_power_page(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_power = page(tile, "POWER", true, &list);
    note(list, "Power Muse off completely?");
    button(list, LV_SYMBOL_POWER "  Power off", COLOR_DANGER, on_power_off, NULL);
    button(list, "Cancel", COLOR_TEXT, on_back, NULL);
    char text[128];
    snprintf(text, sizeof(text), "Press the %s button to turn it back on. To just turn the screen off, press the %s button.",
             muse_board->talk_button, muse_board->aux_button);
    note(list, text);
}

/* ---------- First-boot setup wizard ---------- */

/* One first-boot state (the wifi_setup_done marker): finishing or
 * skipping through sets it; Settings "Setup guide" re-runs anytime.
 * Steps in order: pair (or no-token note), Wi-Fi hotspot, character.
 * Each auto-skips when already done; SD imports ran at boot, so
 * token.txt/wifi.txt are already reflected in the state. */
#define WIZ_STEP_PAIR 1u
#define WIZ_STEP_NO_TOKEN 2u
#define WIZ_STEP_WIFI 4u
#define WIZ_STEP_CHARACTER 8u

static lv_obj_t *s_wizard_list, *s_wizard_status, *s_wizard_qr;
static char s_wizard_qr_payload[96];
static unsigned s_wizard_steps;
static int s_wizard_at;      /* index into the step order below */
static bool s_wizard_rerun;
static const unsigned WIZ_ORDER[] = { WIZ_STEP_PAIR, WIZ_STEP_NO_TOKEN,
                                      WIZ_STEP_WIFI, WIZ_STEP_CHARACTER };

static unsigned wizard_current_step(void)
{
    int seen = -1;
    for (size_t i = 0; i < sizeof(WIZ_ORDER) / sizeof(WIZ_ORDER[0]); i++) {
        if (s_wizard_steps & WIZ_ORDER[i]) {
            seen++;
            if (seen == s_wizard_at) {
                return WIZ_ORDER[i];
            }
        }
    }
    return 0;
}

static void wizard_finish(void)
{
    tap_reset(&s_char_tap);
    muse_link_setup_wizard_finish();
    muse_link_wifi_hotspot_stop();
    show(s_home);
    if (!s_wizard_rerun) {
        muse_ui_show_face();
    }
}

static void wizard_render_step(void);
static void wizard_advance(void)
{
    s_wizard_at++;
    if (!wizard_current_step()) {
        wizard_finish();
        return;
    }
    /* Re-check auto-skip on entry: pairing may have delivered Wi-Fi. */
    muse_setup_wizard_state_t st;
    muse_link_setup_wizard_state(&st);
    if (wizard_current_step() == WIZ_STEP_WIFI && st.wifi_saved && !s_wizard_rerun) {
        wizard_advance();
        return;
    }
    wizard_render_step();
}

static void on_wizard_next(lv_event_t *e)
{
    (void)e;
    wizard_advance();
}

static void on_wizard_skip_wifi(lv_event_t *e)
{
    (void)e;
    muse_link_wifi_hotspot_stop();
    wizard_advance();
}

static void wizard_render_step(void)
{
    lv_obj_clean(s_wizard_list);
    s_wizard_status = NULL;
    s_wizard_qr = NULL;
    s_wizard_qr_payload[0] = '\0';
    unsigned step = wizard_current_step();
    if (step == WIZ_STEP_PAIR) {
        muse_ble_status_t ble;
        muse_ble_status(&ble);
        char buf[96];
        note(s_wizard_list, "Pair with Muse");
        note(s_wizard_list, "Open the Muse app, then Settings, then Devices.");
        note(s_wizard_list, "Turn on Developer mode, then pick:");
        snprintf(buf, sizeof(buf), "%s", ble.name[0] ? ble.name : "MuseGadget");
        note(s_wizard_list, buf);
        s_wizard_status = note(s_wizard_list, "Waiting to pair...");
        button(s_wizard_list, "Continue", COLOR_ACCENT, on_wizard_next, NULL);
        button(s_wizard_list, "Skip", COLOR_DIM, on_wizard_next, NULL);
    } else if (step == WIZ_STEP_NO_TOKEN) {
        note(s_wizard_list, "No Muse token found");
        note(s_wizard_list, "Paste your token on the Wi-Fi setup page (next step), or add token.txt to the SD card.");
        note(s_wizard_list, "You can do this later; setup continues without it.");
        button(s_wizard_list, "Continue", COLOR_ACCENT, on_wizard_next, NULL);
    } else if (step == WIZ_STEP_WIFI) {
        muse_link_wifi_hotspot_start();
        note(s_wizard_list, "Wi-Fi setup");
        note(s_wizard_list, "Scan the QR code with your phone, then pick your network.");
#if LV_USE_QRCODE
        s_wizard_qr = lv_qrcode_create(s_wizard_list);
        qr_style(s_wizard_qr);
        lv_qrcode_set_size(s_wizard_qr, 168);
        lv_qrcode_set_dark_color(s_wizard_qr, lv_color_black());
        lv_qrcode_set_light_color(s_wizard_qr, lv_color_white());
        lv_qrcode_set_quiet_zone(s_wizard_qr, true);
#endif
        s_wizard_status = note(s_wizard_list, "Starting hotspot...");
        note(s_wizard_list, "No page? Open http://192.168.4.1 in your browser.");
        note(s_wizard_list, "2.4 GHz networks only. Or put wifi.txt on the SD card and reboot.");
        button(s_wizard_list, "Skip - use without Wi-Fi", COLOR_DIM,
               on_wizard_skip_wifi, NULL);
    } else if (step == WIZ_STEP_CHARACTER) {
        note(s_wizard_list, "Pick your character");
        build_character_grid(s_wizard_list, true);
        button(s_wizard_list, "Done", COLOR_ACCENT, on_character_done, NULL);
    }
    /* The step swap deletes and rebuilds the list children; repaint
     * the whole page (opaque black bg included) so no card or panel
     * from the previous step lingers around the new content. */
    if (s_wizard) {
        lv_obj_invalidate(s_wizard);
    }
}

static void tick_wizard(void)
{
    unsigned step = wizard_current_step();
    muse_setup_wizard_state_t st;
    muse_link_setup_wizard_state(&st);
    if (step == WIZ_STEP_PAIR) {
        if (st.paired) {
            wizard_advance();
            return;
        }
        if (s_wizard_status) {
            set_text(s_wizard_status, "Waiting to pair...");
        }
    } else if (step == WIZ_STEP_WIFI) {
        muse_wifi_hotspot_status_t hs;
        muse_link_wifi_hotspot_status(&hs);
        muse_wifi_status_t w;
        muse_wifi_status(&w);
        /* Advance on success, or on keeper-connected with the hotspot
         * already gone (STA join moved the single radio's channel,
         * the phone dropped, success went unnoticed -- 2026-12-09).
         * Never advance on "failed": the credentials are saved before
         * the join, so wifi_saved alone proves nothing; stay on this
         * step with the reason shown and the hotspot up for a retry. */
        if (strcmp(hs.state, "success") == 0 ||
            (w.state == MUSE_WIFI_CONNECTED &&
             strcmp(hs.state, "connecting") != 0 &&
             strcmp(hs.state, "active") != 0)) {
            muse_link_wifi_hotspot_ack();
            wizard_advance();
            return;
        }
        if (!hs.active && w.state != MUSE_WIFI_CONNECTED) {
            /* Hotspot timed out (or never started) while this step is
             * up: bring it back so the QR stays valid, at most every
             * 5 s in case starting keeps failing. */
            static int64_t last_restart_us;
            int64_t now_us = esp_timer_get_time();
            if (now_us - last_restart_us >= 5000000) {
                last_restart_us = now_us;
                muse_link_wifi_hotspot_start();
            }
        }
        if (s_wizard_status && hs.active) {
            char buf[192];
            snprintf(buf, sizeof(buf), "Join %s\nPassword: %s\n%s (%d:%02d left)",
                     hs.ssid, hs.password, hs.message, hs.seconds_left / 60,
                     hs.seconds_left % 60);
            set_text(s_wizard_status, buf);
        }
#if LV_USE_QRCODE
        if (s_wizard_qr && hs.active) {
            char payload[96];
            snprintf(payload, sizeof(payload), "WIFI:S:%s;T:WPA;P:%s;;",
                     hs.ssid, hs.password);
            if (!qr_paint(s_wizard_qr, payload, s_wizard_qr_payload,
                          sizeof(s_wizard_qr_payload))) {
                lv_obj_add_flag(s_wizard_qr, LV_OBJ_FLAG_HIDDEN);
            } else if (s_wizard_qr) {
                lv_obj_remove_flag(s_wizard_qr, LV_OBJ_FLAG_HIDDEN);
            }
        }
#endif
    } else if (step == WIZ_STEP_CHARACTER) {
        tick_character();
    }
}

static void wizard_start(unsigned steps, bool rerun)
{
    if (!s_wizard) {
        s_wizard = page(s_tile, "SETUP", false, &s_wizard_list);
    }
    s_wizard_steps = steps;
    s_wizard_at = 0;
    s_wizard_rerun = rerun;
    /* Pairing may already have delivered Wi-Fi since boot. */
    muse_setup_wizard_state_t st;
    muse_link_setup_wizard_state(&st);
    if (st.wifi_saved && !rerun) {
        s_wizard_steps &= ~WIZ_STEP_WIFI;
    }
    wizard_render_step();
    show(s_wizard);
}

static void on_setup_guide(lv_event_t *e)
{
    (void)e;
    muse_setup_wizard_state_t st;
    muse_link_setup_wizard_state(&st);
    wizard_start(st.rerun_steps, true);
}

/* ---------- Home ---------- */

static const page_t WIFI = { &s_wifi, build_wifi_page };
static const page_t HATCH = { &s_hatch, build_hatch_page };
static const page_t BLE = { &s_ble, build_ble_page };
static const page_t SOUND = { &s_sound, build_sound_page };
static const page_t SLEEP = { &s_sleep, build_sleep_page };
static const page_t BATTERY = { &s_battery, build_battery_page };
static const page_t POWER = { &s_power, build_power_page };
static const page_t CHARACTER = { &s_character, build_character_page };

static void build_home(lv_obj_t *tile)
{
    lv_obj_t *list;
    s_home = page(tile, "SETTINGS", false, &list);
    row(list, LV_SYMBOL_WIFI, "Wi-Fi", &s_home_wifi, on_nav, (void *)&WIFI);
    row(list, LV_SYMBOL_HOME, "Muse", &s_home_hatch, on_nav, (void *)&HATCH);
    row(list, LV_SYMBOL_BLUETOOTH, "Bluetooth", &s_home_ble, on_nav, (void *)&BLE);
    row(list, LV_SYMBOL_IMAGE, "Character", &s_home_character, on_nav, (void *)&CHARACTER);
    row(list, LV_SYMBOL_LIST, "Setup guide", NULL, on_setup_guide, NULL);
    row(list, LV_SYMBOL_VOLUME_MAX, "Sound", &s_home_sound, on_nav, (void *)&SOUND);
    row(list, LV_SYMBOL_EYE_CLOSE, "Sleep", &s_home_sleep, on_nav, (void *)&SLEEP);
    row(list, LV_SYMBOL_BATTERY_FULL, "Battery", &s_home_battery, on_nav, (void *)&BATTERY);
    row(list, LV_SYMBOL_POWER, "Power off", NULL, on_nav, (void *)&POWER);
    s_about = note(list, "");
}

static void tick_home(void)
{
    muse_wifi_status_t w;
    muse_wifi_status(&w);
    static const char *const WIFI_VALUES[] = { "Off", "Not set", "Joining", "", "Failed", "Not nearby" };
    set_text(s_home_wifi, w.state == MUSE_WIFI_CONNECTED ? w.ssid : WIFI_VALUES[w.state]);

    muse_hatch_status_t h;
    muse_hatch_status(&h);
    set_text(s_home_hatch, muse_hatch_state_name(h.state));

    muse_ble_status_t b;
    muse_ble_status(&b);
    set_text(s_home_ble, b.state == MUSE_BLE_OFF ? "Off" : (b.state == MUSE_BLE_CONNECTED ? "Connected" : "On"));

    if (muse_settings_speaker_on()) {
        set_val(s_home_sound, "Vol %d%%", muse_settings_volume());
    } else {
        set_text(s_home_sound, "Muted");
    }
    set_text(s_home_sleep, sleep_name(muse_settings_sleep_s()));

    int ch = muse_settings_character(); /* effective slot */
    const char *ch_name = MUSE_PIXEL_CHARACTER_NAMES[0];
    for (int i = 0; i < muse_pixel_character_card_count(); i++) {
        if (muse_pixel_character_card_slot(i) == ch) {
            ch_name = muse_pixel_character_card_name(i);
            break;
        }
    }
    set_text(s_home_character, ch_name);

    muse_power_t p = muse_state_power();
    char buf[96];
    if (p.battery_pct < 0) {
        strlcpy(buf, "USB", sizeof(buf));
    } else {
        snprintf(buf, sizeof(buf), "%s%d%%", p.charging ? LV_SYMBOL_CHARGE " " : "", p.battery_pct);
    }
    set_text(s_home_battery, buf);

    snprintf(buf, sizeof(buf), "Muse %s  -  %s", esp_app_get_description()->version,
             w.state == MUSE_WIFI_CONNECTED ? w.ip : "offline");
    set_text(s_about, buf);
}

/* ---------- public ---------- */

/* The first-boot wizard's jump to the Settings tile, deferred out of UI
 * construction (see muse_settings_ui_build). Runs in the LVGL task. */
static void show_settings_deferred(lv_timer_t *timer)
{
    (void)timer;
    muse_ui_show_settings();
}

void muse_settings_ui_build(lv_obj_t *tile)
{
    if (muse_board->round && muse_board->height < 466) {
        s_text_scale = muse_board->height;
    }
    s_tile = tile;
    build_home(tile);
    show(s_home);
    /* First-boot wizard: SD imports already ran, so the state knows
     * what token.txt/wifi.txt handled. All done (paired + Wi-Fi
     * saved) means no wizard, and the marker is set silently. */
    muse_setup_wizard_state_t st;
    muse_link_setup_wizard_state(&st);
    if (st.steps) {
        wizard_start(st.steps, false);
        /* Do not jump to the Settings tile here: this runs during UI
         * construction, under the display lock, before any layout or
         * refresh. lv_tileview_set_tile() reads the tile's laid-out x,
         * which is still 0, so it would mark Settings active while
         * scroll_x stays 0 -- face on screen, swipe locked by the
         * wizard subpage, wizard tick never running, no way out but
         * the BOOT button (fresh-NVS first boot, 2026-12-09). Defer
         * the jump to a one-shot timer: the display lock is held for
         * the whole build, so it can only fire in the LVGL task after
         * construction, and muse_ui_show_settings() forces layout
         * before set_tile in case it fires before the first refresh. */
        lv_timer_t *jump = lv_timer_create(show_settings_deferred, 0, NULL);
        lv_timer_set_repeat_count(jump, 1);
    } else if (!st.setup_done) {
        muse_link_setup_wizard_finish();
    }
}

void muse_settings_ui_tick(bool visible)
{
    static bool was_visible;
    if (visible != was_visible) {
        was_visible = visible;
        /* Only listen to the mic while the Sound page is actually on screen. */
        muse_voice_set_monitor(visible && s_current == s_sound);
    }
    if (!visible) {
        return;
    }
    if (s_current == s_home) {
        tick_home();
    } else if (s_current == s_wifi) {
        tick_wifi();
    } else if (s_current == s_hatch) {
        tick_hatch();
    } else if (s_current == s_ble) {
        tick_ble();
    } else if (s_current == s_sound) {
        tick_sound();
    } else if (s_current == s_sleep) {
        tick_sleep();
    } else if (s_current == s_character) {
        tick_character();
    } else if (s_current == s_battery) {
        tick_battery();
    } else if (s_current == s_wizard) {
        tick_wizard();
    }
}

bool muse_settings_ui_in_subpage(void)
{
    return s_current != s_home;
}
