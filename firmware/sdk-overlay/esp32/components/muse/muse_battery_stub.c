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
/* QEMU smoke stub (CONFIG_MUSE_QEMU_SMOKE): the real muse_battery.c
 * is the only esp_adc user, and esp_adc's hardware-calibration
 * constructor polls the ADC done bit before app_main -- QEMU's ADC
 * never sets it, so the smoke build hangs in adc_hw_calibration.
 * Swap in this no-op battery so esp_adc is not linked at all. */
#include "muse_battery.h"

#include <string.h>

void muse_battery_init(void) {}
void muse_battery_note_power(const muse_power_t *p, bool on_battery) {
    (void)p;
    (void)on_battery;
}
void muse_battery_note_state(bool screen_off, bool resting) {
    (void)screen_off;
    (void)resting;
}
void muse_battery_reset(void) {}
void muse_battery_read(muse_battery_t *out) {
    memset(out, 0, sizeof(*out));
    out->pct_start = out->pct_now = -1;
    out->slept_pm = out->busy_pm = -1;
}
bool muse_battery_drain(const muse_battery_t *b, int *rate10,
                        int *full_h) {
    (void)b;
    (void)rate10;
    (void)full_h;
    return false;
}
int muse_battery_json(char *buf, size_t cap) {
    const char *json = "{\"smoke\":true}";
    size_t len = strlen(json);
    if (cap > len) {
        memcpy(buf, json, len + 1);
    }
    return (int)len;
}
const char *muse_battery_saved_json(void) { return NULL; }
