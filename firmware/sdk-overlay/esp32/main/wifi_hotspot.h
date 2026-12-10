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
#include <stddef.h>

/*
 * Wi-Fi setup hotspot: the classic IoT provisioning flow, so nobody has
 * to type a password on the on-device multi-tap keypad. The gadget
 * broadcasts "MuseGadget-XXXXXX" (same suffix as its BLE name) with a
 * per-session password shown on screen (plus a QR code that joins it);
 * joining pops a captive setup page listing nearby networks. Submitting
 * saves the network through muse_settings_set_wifi (the keeper joins
 * it), and the hotspot stops once connected, or after ~10 minutes.
 *
 * Auto-start policy lives in the keeper (muse_glue.c): only when no
 * Wi-Fi network is saved at all, never merely because a saved network
 * is unreachable. Settings can start it manually anytime.
 */

typedef enum {
    WIFI_HOTSPOT_OFF = 0,
    WIFI_HOTSPOT_ACTIVE,      /* waiting for the phone */
    WIFI_HOTSPOT_CONNECTING,  /* credentials submitted, joining */
    WIFI_HOTSPOT_SUCCESS,     /* joined; hotspot stopping */
    WIFI_HOTSPOT_FAILED,      /* join failed; hotspot still up */
} wifi_hotspot_state_t;

typedef struct {
    wifi_hotspot_state_t state;
    char ssid[33];       /* hotspot name, "" when off */
    char password[16];   /* per-session hotspot password, "" when off */
    char message[64];    /* last result, for screen + page */
    int seconds_left;    /* until the ~10 minute timeout, 0 when off */
} wifi_hotspot_status_t;

bool wifi_hotspot_start(void);
// The wizard saw the success state and advanced: the hotspot may stop
// promptly instead of waiting out the success linger.
void wifi_hotspot_ack_success(void);
void wifi_hotspot_stop(void);
/* "Skip — use without Wi-Fi": set the done/declined marker and stop.
 * The hotspot never auto-starts again (manual start still works). */
void wifi_hotspot_skip(void);
bool wifi_hotspot_setup_done(void);
void wifi_hotspot_mark_setup_done(void);
bool wifi_hotspot_active(void);
void wifi_hotspot_status(wifi_hotspot_status_t *out);
