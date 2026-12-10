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

/*
 * Wi-Fi setup done/declined marker (NVS key below, separate from the
 * pairing setup_complete marker). The setup hotspot auto-starts only
 * when no Wi-Fi network is saved AND this marker is unset, so someone
 * who deliberately uses the gadget without Wi-Fi is not offered the
 * hotspot on every boot. Set by finishing/skipping the first-boot
 * wizard or tapping "Skip" on the hotspot screen. Completing Wi-Fi
 * setup by any path (hotspot form, wifi.txt, on-device page, app
 * provisioning) auto-skips the wizard Wi-Fi step via the saved
 * network itself. Manual start from Settings ignores it. Full
 * factory reset clears it.
 */
#define WIFI_SETUP_DONE_KEY "wifi_setup_done"

static inline bool wifi_hotspot_should_auto_start(bool wifi_on,
                                                  bool have_saved_network,
                                                  bool setup_done_marker) {
    return wifi_on && !have_saved_network && !setup_done_marker;
}

/*
 * First-boot wizard steps. The marker above is the one first-boot setup
 * state: finishing/skipping the wizard sets it, factory reset clears
 * it. The wizard runs when
 * the marker is unset and something is left to do; Settings "Setup
 * guide" re-runs it (rerun=true) regardless.
 */
#define WIZARD_STEP_PAIR 1u       /* token found, not paired yet */
#define WIZARD_STEP_NO_TOKEN 2u   /* no token: brief note, then continue */
#define WIZARD_STEP_WIFI 4u       /* no saved network */
#define WIZARD_STEP_CHARACTER 8u  /* pick a character */

static inline unsigned wizard_steps(bool setup_done_marker, bool token_found,
                                    bool paired, bool wifi_saved, bool rerun) {
    if (setup_done_marker && !rerun) return 0;
    if (!rerun && paired && wifi_saved) return 0;  /* all done already */
    unsigned steps = WIZARD_STEP_CHARACTER;
    if (!paired) {
        steps |= token_found ? WIZARD_STEP_PAIR : WIZARD_STEP_NO_TOKEN;
    }
    /* A re-run (Settings "Setup guide") always offers the Wi-Fi step,
     * even with a saved network: the saved one may be wrong (saved
     * before the join, kept after a failed join), and this is the
     * recovery path. The wizard tick still auto-advances past it
     * when already connected and the hotspot is gone. */
    if (!wifi_saved || rerun) steps |= WIZARD_STEP_WIFI;
    return steps;
}
