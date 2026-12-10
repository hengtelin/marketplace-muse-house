#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""First-boot wizard jump must not run during UI construction.

Regression (fresh NVS, 2026-12-09): muse_settings_ui_build() called
muse_ui_show_settings() before any layout/refresh, so
lv_tileview_set_tile() read the Settings tile's laid-out x as 0,
marked Settings active with scroll_x still 0, and the face stayed on
screen with swipe locked and the wizard tick (gated on scroll_x > 0)
never running. The fix defers the jump to a one-shot LVGL timer,
forces layout inside muse_ui_show_settings(), gates the settings
tick on the active tile, and logs scroll_x after the jump.

The deferred jump itself is LVGL-task code and cannot run on the
host without stubbing all of LVGL, so this pins the contract in
source, like the other test_*_contract.py files.
"""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SETTINGS_UI_C = ROOT / "components" / "muse" / "muse_settings_ui.c"
UI_C = ROOT / "components" / "muse" / "muse_ui.c"
HOTSPOT_C = ROOT / "main" / "wifi_hotspot.c"


def _function_body(source: str, signature: str) -> str:
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 0
    for i in range(brace, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                return source[brace + 1 : i]
    raise AssertionError(f"could not find end of {signature}")


class WizardFirstBootContractTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.settings_ui = SETTINGS_UI_C.read_text()
        cls.ui = UI_C.read_text()
        cls.hotspot = HOTSPOT_C.read_text()

    def test_build_defers_the_settings_jump_to_a_one_shot_timer(self) -> None:
        build = _function_body(self.settings_ui, "void muse_settings_ui_build(")
        # No direct jump during construction (the bug). The deferred
        # callback is the only caller on this path.
        self.assertNotIn("muse_ui_show_settings();", build)
        self.assertIn("wizard_start(st.steps, false);", build)
        self.assertIn(
            "lv_timer_create(show_settings_deferred, 0, NULL)", build
        )
        self.assertIn("lv_timer_set_repeat_count(jump, 1);", build)
        # Wizard starts before the jump is armed, so the wizard page is
        # what the deferred jump reveals.
        self.assertLess(
            build.index("wizard_start(st.steps, false);"),
            build.index("lv_timer_create(show_settings_deferred"),
        )

    def test_deferred_callback_performs_the_jump(self) -> None:
        cb = _function_body(
            self.settings_ui, "static void show_settings_deferred("
        )
        self.assertIn("muse_ui_show_settings();", cb)

    def test_show_settings_forces_layout_before_set_tile_and_logs(self) -> None:
        body = _function_body(self.ui, "void muse_ui_show_settings(void)")
        self.assertLess(
            body.index("lv_obj_update_layout(s_tv);"),
            body.index("lv_tileview_set_tile(s_tv, s_settings"),
        )
        # scroll_x logged after the jump so a recurrence shows in serial.
        self.assertLess(
            body.index("lv_tileview_set_tile(s_tv, s_settings"),
            body.index("lv_obj_get_scroll_x(s_tv)"),
        )
        self.assertIn("ESP_LOGI", body)

    def test_settings_tick_gates_on_active_tile_not_scroll_x(self) -> None:
        body = _function_body(self.ui, "static void update_chrome(")
        self.assertIn("muse_settings_ui_tick(active == s_settings);", body)
        self.assertNotIn("muse_settings_ui_tick(lv_obj_get_scroll_x", body)

    def test_captive_probes_reach_the_redirect_handler(self) -> None:
        # HTTPD_DEFAULT_CONFIG leaves uri_match_fn NULL (exact match),
        # so "/*" never matched /hotspot-detect.html and iOS got a
        # bare 404 instead of the portal-popping 302.
        body = _function_body(self.hotspot, "static bool http_start(void)")
        self.assertIn("cfg.uri_match_fn = httpd_uri_match_wildcard;", body)
        self.assertIn('{.uri = "/*"', body)

    def test_captive_dns_only_answers_a_queries_with_an_a_record(self) -> None:
        body = _function_body(self.hotspot, "static void dns_task(void *arg)")
        self.assertIn("qtype == 1 ? 1 : 0", body)
        self.assertIn("qtype == 1 ? pos + 16 : pos", body)

    def test_wizard_never_advances_on_hotspot_failure(self) -> None:
        # Credentials are saved before the join, so wifi_saved alone
        # must not advance the wizard past a failed join.
        body = _function_body(self.settings_ui, "static void tick_wizard(void)")
        self.assertIn('strcmp(hs.state, "success") == 0', body)
        self.assertIn("MUSE_WIFI_CONNECTED", body)
        self.assertNotIn("st.wifi_saved && strcmp", body)

    def test_hotspot_ap_goes_down_for_the_join_and_returns_on_failure(self) -> None:
        # wizardfix3: the join runs in its own task; AP down before
        # credentials are saved, failure restarts services (AP back
        # with the same name/password).
        body = _function_body(self.hotspot, "static void join_task(void *argp)")
        self.assertLess(
            body.index("join_ap_down();"),
            body.index("muse_settings_set_wifi(arg->ssid, arg->password);"),
        )
        finish = _function_body(self.hotspot, "static bool finish_join(")
        self.assertIn("WIFI_HOTSPOT_FAILED", finish)
        self.assertIn("services_start()", finish)


if __name__ == "__main__":
    unittest.main()


class FlushRectangleContractTest(unittest.TestCase):
    """No floating rectangle around page content (2026-12-09).

    a tester still saw a lighter rectangular panel with a shadow edge
    around the wizard Wi-Fi QR page after the page/list/QR inside
    the tile got explicit transparent styles. The ancestors were
    never stripped: the tileview carried the default theme's screen
    style, every tile its themed scrollbar part (the Settings tile
    did not even get scrollbar-off), the page was transparent over
    a transparent tile, and LVGL's bottom layer is opaque white by
    default. The empty caption label also painted its translucent
    band over the face until the first caption arrived. Pin the
    flush-black chain so none of that can come back.
    """

    @classmethod
    def setUpClass(cls) -> None:
        cls.settings_ui = SETTINGS_UI_C.read_text()
        cls.ui = UI_C.read_text()
        cls.radio = (ROOT / "components/muse/muse_radio.c").read_text()
        cls.sdplay = (ROOT / "components/muse/muse_sdplay.c").read_text()

    def test_tileview_and_every_tile_are_flush_black(self) -> None:
        body = _function_body(self.ui, "static void build_screen(void)")
        for obj in ("s_tv", "s_face", "s_sd", "s_radio", "s_settings"):
            self.assertIn(f"flush_black({obj});", body)
        helper = _function_body(self.ui, "static void flush_black(")
        self.assertIn("lv_obj_remove_style_all(o);", helper)
        self.assertIn("lv_color_black()", helper)
        self.assertIn("LV_OPA_COVER", helper)
        self.assertIn("lv_obj_set_style_border_width(o, 0, 0);", helper)
        self.assertIn("lv_obj_set_style_shadow_width(o, 0, 0);", helper)
        self.assertIn("lv_obj_set_style_radius(o, 0, 0);", helper)
        self.assertIn("lv_obj_set_style_pad_all(o, 0, 0);", helper)
        self.assertIn("LV_SCROLLBAR_MODE_OFF", helper)

    def test_bottom_layer_is_black_not_default_white(self) -> None:
        body = _function_body(self.ui, "static void build_screen(void)")
        self.assertIn("lv_layer_bottom()", body)
        self.assertIn("lv_layer_top()", body)
        self.assertIn("LV_OPA_TRANSP", body)

    def test_settings_page_is_opaque_black_list_stays_transparent(self) -> None:
        body = _function_body(self.settings_ui, "static lv_obj_t *page(")
        self.assertIn("lv_obj_set_style_bg_color(p, lv_color_black(), 0);", body)
        self.assertIn("lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);", body)
        # The scrolling list inside remains transparent over the page.
        self.assertIn("lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);", body)

    def test_radio_and_music_pages_are_opaque_black(self) -> None:
        for src, sig in (
            (self.radio, "void muse_radio_ui_build("),
            (self.sdplay, "void muse_sdplay_ui_build("),
        ):
            body = _function_body(src, sig)
            self.assertIn(
                "lv_obj_set_style_bg_color(p, lv_color_black(), 0);", body
            )
            self.assertIn("lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);", body)

    def test_empty_caption_band_starts_hidden(self) -> None:
        body = _function_body(self.ui, "static void build_screen(void)")
        self.assertIn(
            "lv_obj_add_flag(s_caption_lbl, LV_OBJ_FLAG_HIDDEN);", body
        )

    def test_tile_jumps_and_wizard_steps_repaint_wholly(self) -> None:
        self.assertIn(
            "lv_obj_invalidate(s_tv);",
            _function_body(self.ui, "void muse_ui_show_settings(void)"),
        )
        self.assertIn(
            "lv_obj_invalidate(s_tv);",
            _function_body(self.ui, "void muse_ui_show_face(void)"),
        )
        self.assertIn(
            "lv_obj_invalidate(s_wizard);",
            _function_body(self.settings_ui, "static void wizard_render_step(void)\n{"),
        )
        self.assertIn(
            "lv_obj_invalidate(p);",
            _function_body(self.settings_ui, "static void show(lv_obj_t *p)"),
        )


class JoiningTerminatesContractTest(unittest.TestCase):
    """a tester waited 5 minutes on "Joining ..." (wizardfix2).

    The 30 s wait was a local loop in the one worker task, reached
    only after services_stop() (whose httpd_stop waits unboundedly
    for the HTTP thread in ESP-IDF) and saving credentials; the
    deadline was computed after those blocking calls, and the
    10-minute hotspot timeout only applied to ACTIVE/FAILED in the
    same task. Any block before the loop = Joining forever.
    wizardfix3 arms the deadline at submit, runs the join in its
    own task without httpd_stop, and terminates the attempt from
    two independent pollers (watchdog + worker) at the deadline,
    generation-guarded against a late join task.
    """

    @classmethod
    def setUpClass(cls) -> None:
        cls.hotspot = HOTSPOT_C.read_text()
        cls.join_h = (ROOT / "main" / "hotspot_join.h").read_text()
        cls.wifi_mgr = (ROOT / "main" / "wifi_mgr.c").read_text()

    def test_deadline_armed_at_submit_before_any_teardown(self) -> None:
        body = _function_body(
            self.hotspot, "static esp_err_t connect_handler(httpd_req_t *req)"
        )
        self.assertIn(
            "s_join_deadline_us = hotspot_join_deadline_us(esp_timer_get_time());",
            body,
        )
        self.assertIn("s_state = WIFI_HOTSPOT_CONNECTING;", body)
        self.assertIn('xTaskCreate(join_task, "hotspot_join"', body)
        # No pending-credentials handoff to the worker any more.
        self.assertNotIn("s_pending", self.hotspot)

    def test_join_path_never_stops_httpd(self) -> None:
        body = _function_body(self.hotspot, "static void join_task(void *argp)")
        self.assertNotIn("httpd_stop", body)
        self.assertNotIn("services_stop", body)
        self.assertIn("join_ap_down();", body)
        down = _function_body(self.hotspot, "static void join_ap_down_locked(void)")
        self.assertNotIn("httpd_stop", down)
        self.assertIn("wifi_mgr_ap_stop();", down)

    def test_two_independent_pollers_terminate_at_deadline(self) -> None:
        watchdog = _function_body(
            self.hotspot, "static void watchdog_task(void *arg)"
        )
        self.assertIn('terminate_join_if_expired("watchdog");', watchdog)
        worker = _function_body(self.hotspot, "static void worker_task(void *arg)")
        self.assertIn('terminate_join_if_expired("worker");', worker)
        term = _function_body(
            self.hotspot, "static void terminate_join_if_expired("
        )
        self.assertIn("hotspot_join_decide(", term)
        self.assertIn("connected_to(ssid)", term)
        # Generation bump claims the outcome exactly once.
        self.assertIn("uint32_t claimed = ++s_join_gen;", term)
        self.assertIn("Join timed out. Retry (2.4 GHz only).", term)

    def test_finish_is_generation_guarded(self) -> None:
        finish = _function_body(self.hotspot, "static bool finish_join(")
        self.assertIn("hotspot_join_is_current(", finish)
        self.assertIn("superseded; ignoring", finish)
        # State set before services restart: screen shows the result
        # even if restarting the AP blocks.
        self.assertLess(
            finish.index("s_state = WIFI_HOTSPOT_FAILED;"),
            finish.index("services_start()"),
        )

    def test_submit_rejected_while_connecting(self) -> None:
        body = _function_body(
            self.hotspot, "static esp_err_t connect_handler(httpd_req_t *req)"
        )
        self.assertIn("s_state == WIFI_HOTSPOT_CONNECTING", body)

    def test_join_countdown_reaches_screen(self) -> None:
        body = _function_body(
            self.hotspot, "void wifi_hotspot_status(wifi_hotspot_status_t *out)"
        )
        self.assertIn("hotspot_join_seconds_left(", body)

    def test_deadline_is_forty_seconds_from_submit(self) -> None:
        self.assertIn(
            "#define HOTSPOT_JOIN_WAIT_US (40LL * 1000 * 1000)", self.join_h
        )

    def test_sta_sae_pwe_both_and_unpinned_retry(self) -> None:
        self.assertIn("wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;", self.wifi_mgr)
        self.assertIn("wc.sta.pmf_cfg.capable = true;", self.wifi_mgr)
        self.assertIn("retrying unpinned", self.wifi_mgr)
        self.assertIn("wc.sta.bssid_set = false;", self.wifi_mgr)


class HotspotApOwnsRadioContractTest(unittest.TestCase):
    """Wizardfix4: STA activity under the setup AP made it unjoinable.

    Credentials saved by a hung join persisted in NVS; on the next
    boot the keeper retried the failing home network (20 s join,
    5-15 s backoff) underneath the setup hotspot on the single
    radio, so the phone got "Unable to join" even after forgetting
    the network and rescanning the QR code. The hotspot had joined
    fine before any credentials were saved.
    """

    @classmethod
    def setUpClass(cls) -> None:
        cls.hotspot = HOTSPOT_C.read_text()
        cls.wifi_mgr = (ROOT / "main" / "wifi_mgr.c").read_text()
        cls.glue = (ROOT / "main" / "muse_glue.c").read_text()
        cls.app = (ROOT / "main" / "app.c").read_text()

    def test_ap_start_quiesces_sta_before_mode_switch(self) -> None:
        body = _function_body(self.wifi_mgr, "bool wifi_mgr_ap_start(")
        self.assertLess(
            body.index("atomic_store(&s_ap_active, true);"),
            body.index("esp_wifi_set_mode(WIFI_MODE_APSTA)"),
        )
        self.assertIn("esp_wifi_scan_stop();", body)
        self.assertIn("esp_wifi_disconnect();", body)
        self.assertIn("s_keep_connected = false;", body)
        # Readback proves QR/screen match the running AP.
        self.assertIn("password_match=%d", body)
        self.assertIn("ssid_match=%d", body)

    def test_connect_and_scan_refused_while_ap_up(self) -> None:
        connect = _function_body(self.wifi_mgr, "bool wifi_mgr_connect(")
        self.assertIn("join %s refused: setup hotspot AP is up", connect)
        scan = _function_body(self.wifi_mgr, "int wifi_mgr_scan(")
        self.assertIn("scan refused: setup hotspot AP is up", scan)
        self.assertIn("s_ap_scan_allowed", scan)

    def test_no_retry_or_reconnect_under_ap(self) -> None:
        self.assertIn("STA retry/reconnect suppressed: hotspot AP up",
                      self.wifi_mgr)
        self.assertIn("reconnect suppressed: setup hotspot AP is up",
                      self.wifi_mgr)

    def test_keeper_waits_except_for_hotspot_own_join(self) -> None:
        self.assertIn("hotspot_owns_radio", self.glue)
        self.assertIn(
            "hs.state == WIFI_HOTSPOT_CONNECTING && !wifi_mgr_ap_active()",
            self.glue,
        )
        self.assertIn("saved-network join deferred: setup hotspot AP up",
                      self.app)

    def test_list_scan_skipped_with_station_associated(self) -> None:
        worker = _function_body(self.hotspot, "static void worker_task(void *arg)")
        self.assertIn("wifi_mgr_ap_station_count()", worker)
        self.assertIn("wifi_mgr_ap_scan_allow(true);", worker)
        self.assertIn("wifi_mgr_ap_scan_allow(false);", worker)

    def test_stable_password_and_ap_event_logging(self) -> None:
        self.assertIn('load_or_make_password(s_ap_password);', self.hotspot)
        self.assertIn('#define HOTSPOT_PASSWORD_KEY "hotspot_pw"', self.hotspot)
        self.assertIn("hotspot station connected", self.wifi_mgr)
        self.assertIn("hotspot station disconnected", self.wifi_mgr)
        self.assertIn("hotspot DHCP lease", self.wifi_mgr)
