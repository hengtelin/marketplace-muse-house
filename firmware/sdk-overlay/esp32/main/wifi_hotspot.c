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

#include "wifi_hotspot.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include "config_store.h"
#include "hotspot_form.h"
#include "hotspot_join.h"
#include "identity.h"
#include "sdk_token.h"
#include "muse_settings.h"
#include "wifi_mgr.h"
#include "wifi_setup.h"

static const char *TAG = "link.hotspot";

#define HOTSPOT_TIMEOUT_US (10LL * 60 * 1000 * 1000)
/* Join termination (Step 1): the deadline is armed at submit time
 * (hotspot_join.h, 40 s), not after teardown. The join runs in its
 * own task and never calls httpd_stop() -- that wait is unbounded in
 * ESP-IDF and was the wedge that left "Joining ..." up for 5 minutes
 * (2026-12-09). Two independent pollers (watchdog task + worker)
 * force success/failure at the deadline whatever else is stuck. */
/* After success the AP is already down (see finish_join); this linger
 * only bounds how long the SUCCESS state stays readable before OFF.
 * The wizard's ack stops it sooner. */
#define HOTSPOT_SUCCESS_LINGER_US (15LL * 1000 * 1000)
#define HOTSPOT_SUCCESS_ACK_US (2LL * 1000 * 1000)
#define MAX_SCAN_SHOWN 16

static SemaphoreHandle_t s_lock;
/* Serializes AP/HTTP/DNS up/down now that the join task, watchdog,
 * and worker can all restart services. s_lock is never held while
 * taking this one (field copies happen before, under s_lock alone). */
static SemaphoreHandle_t s_services_lock;
static wifi_hotspot_state_t s_state = WIFI_HOTSPOT_OFF;
static char s_ap_ssid[33];
static char s_ap_password[16];
static char s_message[64];
static int64_t s_deadline_us;
static int64_t s_stop_at_us;      /* success linger, then stop */
static int64_t s_success_at_us;
static volatile bool s_success_ack;
static httpd_handle_t s_httpd;
static TaskHandle_t s_worker;
static TaskHandle_t s_watchdog;
/* Join attempt in flight: deadline armed at submit, generation
 * claimed by whoever terminates it first (join task, watchdog, or
 * worker), so a late join task cannot clobber the result. */
static int64_t s_join_deadline_us;
static uint32_t s_join_gen;
static char s_join_ssid[WIFI_FILE_SSID_MAX + 1];
/* Failure-path AP restart retry (the restart itself can fail). */
static int64_t s_ap_restart_at_us;
static int s_dns_sock = -1;
static volatile bool s_dns_run;

/* Submitted credentials awaiting the join task, tagged with the
 * attempt generation (password wiped after use). */
static bool s_pending;
static uint32_t s_pending_gen;
static char s_pending_ssid[WIFI_FILE_SSID_MAX + 1];
static char s_pending_password[WIFI_FILE_PASS_MAX + 1];
static bool s_scan_req;

static void lock(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    xSemaphoreTake(s_lock, portMAX_DELAY);
}
static void unlock(void) { xSemaphoreGive(s_lock); }

static void services_lock(void) {
    if (!s_services_lock) s_services_lock = xSemaphoreCreateMutex();
    xSemaphoreTake(s_services_lock, portMAX_DELAY);
}
static void services_unlock(void) { xSemaphoreGive(s_services_lock); }

static void set_message(const char *message) {
    lock();
    strlcpy(s_message, message, sizeof(s_message));
    unlock();
}

static void set_state(wifi_hotspot_state_t state, const char *message) {
    lock();
    s_state = state;
    if (message) strlcpy(s_message, message, sizeof(s_message));
    unlock();
}

/* ---------- captive-portal DNS: every name resolves to the gadget ---------- */

static void dns_task(void *arg) {
    (void)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGW(TAG, "captive DNS socket failed");
        vTaskDelete(NULL);
        return;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGW(TAG, "captive DNS bind failed");
        close(sock);
        vTaskDelete(NULL);
        return;
    }
    struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    s_dns_sock = sock;

    uint8_t buf[512];
    while (s_dns_run) {
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        int n = recvfrom(sock, buf, sizeof(buf), 0,
                         (struct sockaddr *)&from, &from_len);
        if (n < 12) continue;
        uint16_t qdcount = (buf[4] << 8) | buf[5];
        if (qdcount < 1) continue;
        /* Find the end of the question (labels + type + class). */
        int pos = 12;
        while (pos < n && buf[pos] != 0) pos += buf[pos] + 1;
        pos += 1 + 4;
        if (pos > n || pos + 16 > (int)sizeof(buf)) continue;
        uint16_t qtype = (buf[pos - 4] << 8) | buf[pos - 3];
        /* Response: same id/question. Only an A query gets the A
         * answer -> 192.168.4.1. iOS also asks AAAA (and HTTPS/SVCB)
         * for captive.apple.com; answering those with an A record is
         * malformed and can make the resolver give up on the name
         * instead of falling back to A. Empty NOERROR for the rest. */
        buf[2] = 0x81;
        buf[3] = 0x80;
        buf[6] = 0;
        buf[7] = qtype == 1 ? 1 : 0;   /* ancount */
        buf[8] = 0;
        buf[9] = 0;   /* nscount */
        buf[10] = 0;
        buf[11] = 0;  /* arcount */
        uint8_t *ans = buf + pos;
        ans[0] = 0xc0;
        ans[1] = 0x0c;              /* name pointer to the question */
        ans[2] = 0;
        ans[3] = 1;                 /* type A */
        ans[4] = 0;
        ans[5] = 1;                 /* class IN */
        ans[6] = 0;
        ans[7] = 0;
        ans[8] = 0;
        ans[9] = 0;                 /* TTL 0: never cache the portal IP */
        ans[10] = 0;
        ans[11] = 4;                /* rdlength */
        ans[12] = 192;
        ans[13] = 168;
        ans[14] = 4;
        ans[15] = 1;
        sendto(sock, buf, qtype == 1 ? pos + 16 : pos, 0,
               (struct sockaddr *)&from, from_len);
    }
    close(sock);
    s_dns_sock = -1;
    vTaskDelete(NULL);
}

/* ---------- setup page ---------- */

static void html_escape(char *out, size_t cap, const char *in) {
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 7 < cap; i++) {
        const char *rep = NULL;
        switch (in[i]) {
        case '&': rep = "&amp;"; break;
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '"': rep = "&quot;"; break;
        case '\'': rep = "&#39;"; break;
        default: break;
        }
        if (rep) {
            size_t rlen = strlen(rep);
            memcpy(out + o, rep, rlen);
            o += rlen;
        } else {
            out[o++] = in[i];
        }
    }
    out[o] = '\0';
}

static esp_err_t page_handler(httpd_req_t *req) {
    wifi_scan_entry_t scans[MAX_SCAN_SHOWN];
    int n = wifi_mgr_get_cached_scan(scans, MAX_SCAN_SHOWN);
    wifi_hotspot_status_t st;
    wifi_hotspot_status(&st);

    size_t cap = 8192;
    char *page = malloc(cap);
    if (!page) return httpd_resp_send_500(req);
    size_t o = 0;
    o += snprintf(page + o, cap - o,
        "<!doctype html><html><head><meta charset=utf-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>Muse Wi-Fi setup</title><style>"
        "body{font-family:sans-serif;margin:24px;background:#14101f;color:#f2efff}"
        "label{display:block;margin:16px 0 6px}select,input{width:100%%;padding:12px;"
        "font-size:16px;border-radius:10px;border:1px solid #554a80;"
        "background:#1a1530;color:#f2efff;box-sizing:border-box}"
        "button{width:100%%;padding:14px;margin-top:20px;font-size:17px;border:0;"
        "border-radius:12px;background:#a77dff;color:#fff}"
        ".msg{color:#ffb45c}</style></head><body>"
        "<h2>Muse Wi-Fi setup</h2>");
    if (st.message[0]) {
        char esc[128];
        html_escape(esc, sizeof(esc), st.message);
        o += snprintf(page + o, cap - o, "<p class=msg>%s</p>", esc);
    }
    o += snprintf(page + o, cap - o,
        "<form method=post action=/connect>"
        "<label>Network</label><select name=ssid>"
        "<option value=\"\">No Wi-Fi now (token only)</option>");
    for (int i = 0; i < n && o < cap - 256; i++) {
        char esc[160];
        html_escape(esc, sizeof(esc), scans[i].ssid);
        o += snprintf(page + o, cap - o,
                      "<option value=\"%s\">%s (%d dBm%s)</option>", esc, esc,
                      scans[i].rssi, scans[i].auth_mode == 0 ? ", open" : "");
    }
    if (n == 0) {
        o += snprintf(page + o, cap - o,
                      "<option value=\"\">No networks found yet</option>");
    }
    o += snprintf(page + o, cap - o,
        "</select><label>Or type a network name</label>"
        "<input name=custom_ssid maxlength=32 autocomplete=off>"
        "<label>Password</label>"
        "<input name=password type=password maxlength=63 "
        "autocomplete=off placeholder='Empty for an open network'>"
        "<label>Muse SDK token (optional)</label>"
        "<input name=token type=password maxlength=63 autocomplete=off "
        "placeholder='Paste your token, or leave empty'>"
        "<p>Paste your token here instead of putting token.txt on the "
        "SD card. It is stored on the gadget only and never shown "
        "again. You can save the token on its own: leave the network "
        "on \"No Wi-Fi now\" and tap Connect.</p>"
        "<button type=submit>Connect</button></form>"
        "<p>2.4 GHz networks only: the gadget cannot see or join 5 GHz.</p>"
        "<p><a href=/rescan style='color:#a77dff'>Rescan networks</a></p>"
        "</body></html>");
    httpd_resp_set_type(req, "text/html");
    esp_err_t err = httpd_resp_send(req, page, o);
    free(page);
    return err;
}

static esp_err_t rescan_handler(httpd_req_t *req) {
    lock();
    s_scan_req = true;
    unlock();
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t status_handler(httpd_req_t *req) {
    wifi_hotspot_status_t st;
    wifi_hotspot_status(&st);
    const char *state = st.state == WIFI_HOTSPOT_CONNECTING ? "connecting"
                        : st.state == WIFI_HOTSPOT_SUCCESS  ? "success"
                        : st.state == WIFI_HOTSPOT_FAILED   ? "failed"
                        : st.state == WIFI_HOTSPOT_ACTIVE   ? "active"
                                                            : "off";
    char esc[160];
    html_escape(esc, sizeof(esc), st.message);
    char body[256];
    snprintf(body, sizeof(body),
             "{\"state\":\"%s\",\"message\":\"%s\"}", state, esc);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, body);
}

static void join_task(void *arg);

/* Small standalone result page. Never carries the token or password. */
static esp_err_t send_result_page(httpd_req_t *req, const char *title,
                                  const char *message) {
    char page[1024];
    snprintf(page, sizeof(page),
             "<!doctype html><html><head><meta charset=utf-8>"
             "<meta name=viewport content='width=device-width,initial-scale=1'>"
             "<title>Muse setup</title></head>"
             "<body style='font-family:sans-serif;margin:24px'>"
             "<h2>%s</h2><p>%s</p>"
             "<p><a href=/>Back to setup</a></p></body></html>",
             title, message);
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_sendstr(req, page);
}

static const char *token_error_message(sdk_token_import_result_t result,
                                       bool too_long) {
    if (too_long || result == SDK_TOKEN_IMPORT_INVALID_TOO_LONG) {
        return "Token not saved: it is too long. Paste the whole token "
               "and nothing else, or clear the field.";
    }
    switch (result) {
    case SDK_TOKEN_IMPORT_INVALID_PREFIX:
        return "Token not saved: it does not look like a Muse SDK "
               "token. Check the paste, or clear the field.";
    case SDK_TOKEN_IMPORT_INVALID_WHITESPACE:
    case SDK_TOKEN_IMPORT_INVALID_CHARACTER:
    case SDK_TOKEN_IMPORT_INVALID_EMPTY:
        return "Token not saved: it contains spaces or other invalid "
               "characters. Paste the token on its own, or clear the "
               "field.";
    default:
        return "Token could not be stored on the gadget. Try again, "
               "or use token.txt on the SD card.";
    }
}

static esp_err_t connect_handler(httpd_req_t *req) {
    /* Sized for worst-case URL-encoding of ssid + password + token. */
    char body[1024];
    int total = 0;
    while (total < (int)sizeof(body) - 1) {
        int r = httpd_req_recv(req, body + total, sizeof(body) - 1 - total);
        if (r <= 0) break;
        total += r;
    }
    body[total] = '\0';

    hotspot_form_t form;
    hotspot_form_result_t result =
        hotspot_form_parse_all(body, total, &form);
    memset(body, 0, sizeof(body));

    /* One join at a time, and no token writes from a page that only
     * stayed up because httpd is not stopped mid-join. */
    lock();
    wifi_hotspot_state_t state = s_state;
    unlock();
    if (state == WIFI_HOTSPOT_CONNECTING || state == WIFI_HOTSPOT_SUCCESS) {
        memset(&form, 0, sizeof(form));
        return send_result_page(
            req, "Already joining",
            "A join is already in progress. Watch the gadget screen; "
            "if it shows a failure, rejoin the setup hotspot and open "
            "http://192.168.4.1 to retry.");
    }

    /* Token first: an invalid token rejects the whole submit (nothing
     * is stored, no join starts) so the owner fixes one thing at a
     * time. The token is never echoed or logged. */
    bool token_saved = false;
    if (form.token_present) {
        char parsed[SDK_TOKEN_BUF_SIZE] = {0};
        sdk_token_import_result_t valid =
            form.token_too_long
                ? SDK_TOKEN_IMPORT_INVALID_TOO_LONG
                : sdk_token_parse(form.token, strlen(form.token), parsed);
        if (valid != SDK_TOKEN_IMPORT_OK) {
            const char *why = token_error_message(valid, form.token_too_long);
            memset(parsed, 0, sizeof(parsed));
            memset(&form, 0, sizeof(form));
            set_state(WIFI_HOTSPOT_FAILED, "Token not saved. See setup page.");
            ESP_LOGW(TAG, "setup page token rejected: %s",
                     sdk_token_import_result_name(valid));
            return send_result_page(req, "Token not saved", why);
        }
        sdk_token_store_result_t stored =
            sdk_token_store_in_nvs(parsed, NULL);
        if (stored == SDK_TOKEN_STORE_ERROR ||
            !identity_set_imported_sdk_token(parsed)) {
            memset(parsed, 0, sizeof(parsed));
            memset(&form, 0, sizeof(form));
            set_state(WIFI_HOTSPOT_FAILED, "Token could not be stored.");
            ESP_LOGW(TAG, "setup page token store failed");
            return send_result_page(
                req, "Token not saved",
                token_error_message(SDK_TOKEN_IMPORT_STORE_ERROR, false));
        }
        memset(parsed, 0, sizeof(parsed));
        token_saved = true;
        ESP_LOGI(TAG, "setup page token %s",
                 stored == SDK_TOKEN_STORE_UNCHANGED ? "already stored"
                                                     : "saved");
    }
    memset(form.token, 0, sizeof(form.token));

    if (!form.wifi_present) {
        memset(&form, 0, sizeof(form));
        if (token_saved) {
            set_message("Token saved. Pick a network, or continue in the app.");
            return send_result_page(
                req, "Token saved",
                "Your token is stored on the gadget. You can pick a "
                "Wi-Fi network next, or go back to the gadget screen "
                "and pair in the Muse app.");
        }
        set_state(WIFI_HOTSPOT_FAILED,
                  "Pick or type a network name, or paste a token.");
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/");
        return httpd_resp_send(req, NULL, 0);
    }

    if (result != HOTSPOT_FORM_OK) {
        char msg[64];
        snprintf(msg, sizeof(msg), "%s%s",
                 token_saved ? "Token saved. " : "",
                 result == HOTSPOT_FORM_INVALID_PASSWORD
                     ? "Password must be empty or 8-63 characters."
                     : "Pick or type a network name.");
        memset(&form, 0, sizeof(form));
        set_state(WIFI_HOTSPOT_FAILED, msg);
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/");
        return httpd_resp_send(req, NULL, 0);
    }

    /* Arm the join deadline and generation at submit, before any
     * teardown, so termination never depends on the join task. */
    lock();
    if (s_state == WIFI_HOTSPOT_CONNECTING ||
        s_state == WIFI_HOTSPOT_SUCCESS) {
        unlock();
        memset(&form, 0, sizeof(form));
        return send_result_page(req, "Already joining",
                                "A join is already in progress. Watch "
                                "the gadget screen.");
    }
    s_join_gen++;
    if (s_join_gen == 0) s_join_gen = 1;
    uint32_t gen = s_join_gen;
    s_join_deadline_us = hotspot_join_deadline_us(esp_timer_get_time());
    strlcpy(s_join_ssid, form.ssid, sizeof(s_join_ssid));
    strlcpy(s_pending_ssid, form.ssid, sizeof(s_pending_ssid));
    strlcpy(s_pending_password, form.password,
            sizeof(s_pending_password));
    s_pending = true;
    s_pending_gen = gen;
    s_ap_restart_at_us = 0;
    s_state = WIFI_HOTSPOT_CONNECTING;
    snprintf(s_message, sizeof(s_message), "Joining %s...", form.ssid);
    unlock();
    char ssid[WIFI_FILE_SSID_MAX + 1];
    strlcpy(ssid, form.ssid, sizeof(ssid));
    memset(&form, 0, sizeof(form));
    ESP_LOGI(TAG, "setup form submitted for %s", ssid);

    if (xTaskCreate(join_task, "hotspot_join", 6144,
                    (void *)(uintptr_t)gen, 4, NULL) != pdPASS) {
        /* The pollers still terminate this attempt at the deadline;
         * say so plainly instead of pretending a join is running. */
        ESP_LOGW(TAG, "join task create failed; deadline still armed");
    }

    httpd_resp_set_type(req, "text/html");
    /* The AP goes down while the STA joins (single radio; AP+STA
     * channel hops dropped the phone mid-join, 2026-12-09), so this
     * page usually cannot poll its way to the answer. Say so up
     * front, bound the polling, and give the retry path instead of
     * spinning on "Connecting..." forever. */
    char page[2048];
    snprintf(page, sizeof(page),
        "<!doctype html><html><head><meta charset=utf-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>Muse setup</title></head>"
        "<body style='font-family:sans-serif;margin:24px'>"
        "<h2>Connecting...</h2>%s<p id=m>Joining your network. The setup "
        "hotspot will disappear while it joins -- watch the gadget "
        "screen. If it fails, the hotspot comes back with the same "
        "name and password: rejoin it and open http://192.168.4.1 "
        "to retry.</p><script>"
        "let errs=0,t0=Date.now();"
        "let iv=setInterval(async()=>{"
        "if(Date.now()-t0>45000){clearInterval(iv);"
        "document.getElementById('m').textContent='Still no answer. "
        "Check the gadget screen: if it shows a failure, rejoin the "
        "setup hotspot and open http://192.168.4.1 to retry.';return;}"
        "try{let r=await fetch('/status');let j=await r.json();errs=0;"
        "if(j.state=='success'){clearInterval(iv);"
        "document.getElementById('m').textContent="
        "'Connected. Pair in the Muse app.';}"
        "else if(j.state=='failed')location.href='/';}"
        "catch(e){if(++errs>=8){clearInterval(iv);"
        "document.getElementById('m').textContent='The hotspot went "
        "away while joining, which is expected. Watch the gadget "
        "screen; if it shows a failure, rejoin the setup hotspot "
        "and open http://192.168.4.1 to retry.';}}},2000);"
        "</script></body></html>",
        token_saved ? "<p>Token saved.</p>" : "");
    return httpd_resp_sendstr(req, page);
}

/* Captive-portal probes and anything else: bounce to the setup page. */
static esp_err_t captive_handler(httpd_req_t *req) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, NULL, 0);
}

static bool http_start(void) {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    /* HTTPD_DEFAULT_CONFIG leaves uri_match_fn NULL (exact match), so
     * the wildcard captive handler below never matched a probe path
     * (/hotspot-detect.html, /generate_204) and probes got a bare
     * 404 instead of the 302 that pops the portal sheet
     * (2026-12-09). Wildcard matching makes it catch them; the
     * exact routes registered before it still win. */
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.max_uri_handlers = 8;
    cfg.lru_purge_enable = true;
    if (httpd_start(&s_httpd, &cfg) != ESP_OK) return false;
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = page_handler},
        {.uri = "/rescan", .method = HTTP_GET, .handler = rescan_handler},
        {.uri = "/status", .method = HTTP_GET, .handler = status_handler},
        {.uri = "/connect", .method = HTTP_POST, .handler = connect_handler},
        {.uri = "/*", .method = HTTP_GET, .handler = captive_handler},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        httpd_register_uri_handler(s_httpd, &routes[i]);
    }
    return true;
}

static void hotspot_stop_reason(const char *reason);

/* ---------- worker: scan, connect, timeout ---------- */

static bool connected_to(const char *ssid) {
    if (!wifi_mgr_is_connected()) return false;
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
           strcmp((const char *)ap.ssid, ssid) == 0;
}

/* AP + HTTP + captive DNS up/down, separate from the hotspot state:
 * the AP goes down while the STA joins (below) and comes back, with
 * the same name/password, if the join fails. All three entry points
 * take the services lock; callers must not hold s_lock. */

static void wait_dns_closed(void) {
    /* The DNS task polls its run flag on a 1 s recv timeout and
     * closes its socket on the way out; wait (bounded) for that
     * before a restart binds port 53 again. */
    for (int i = 0; i < 30 && s_dns_sock >= 0; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static bool services_start(void) {
    char ssid[33], password[16];
    lock();
    strlcpy(ssid, s_ap_ssid, sizeof(ssid));
    strlcpy(password, s_ap_password, sizeof(password));
    unlock();
    if (!ssid[0]) return false;   /* stopped under us; nothing to start */
    services_lock();
    if (!wifi_mgr_ap_start(ssid, password)) {
        services_unlock();
        return false;
    }
    /* httpd stays up across a join (join_ap_down), so on the failure
     * path it is usually already running. */
    if (!s_httpd && !http_start()) {
        wifi_mgr_ap_stop();
        services_unlock();
        return false;
    }
    if (!s_dns_run) {
        wait_dns_closed();
        s_dns_run = true;
        xTaskCreate(dns_task, "hotspot_dns", 4096, NULL, 4, NULL);
    }
    services_unlock();
    return true;
}

static void services_stop(bool wait_dns) {
    services_lock();
    s_dns_run = false;
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    wifi_mgr_ap_stop();
    if (wait_dns) wait_dns_closed();
    services_unlock();
}

/* Join path teardown: AP + captive DNS down, httpd deliberately left
 * up. httpd_stop() waits unboundedly for the HTTP thread; keeping it
 * out of the join path removes the named Joining-hang wedge. The
 * full stop (httpd included) happens in finish_join() on success,
 * after the state has left CONNECTING, and on stop/skip/timeout. */
static void join_ap_down(void) {
    services_lock();
    s_dns_run = false;
    wifi_mgr_ap_stop();
    wait_dns_closed();
    services_unlock();
}

static const char *join_failure_message(void) {
    switch (wifi_mgr_last_disconnect_reason()) {
    case 15:    /* 4-way handshake timeout */
    case 202:   /* auth fail */
    case 204:   /* handshake timeout */
        return "Could not join: wrong password?";
    case 201:   /* no AP found */
    case 210:   /* no AP with compatible security */
    case 211:   /* no AP in authmode threshold */
    case 212:   /* no AP in RSSI threshold */
        return "Network not found (2.4 GHz only).";
    default:
        return "Could not join. Check password (2.4 GHz only).";
    }
}

/* Terminate a join attempt exactly once. Whoever gets here first
 * (join task on early success, watchdog/worker at the deadline)
 * claims the generation; everyone else is a no-op. The terminal
 * state and message are set before any service work, so the screen
 * always leaves "Joining ..." even if restarting the AP blocks. */
static void finish_join(uint32_t gen, bool joined) {
    char ssid[WIFI_FILE_SSID_MAX + 1];
    lock();
    if (!hotspot_join_is_current(gen, s_join_gen,
                                 s_state == WIFI_HOTSPOT_CONNECTING)) {
        unlock();
        return;
    }
    s_join_gen++;               /* claim: supersede the join task */
    if (s_join_gen == 0) s_join_gen = 1;
    s_join_deadline_us = 0;
    strlcpy(ssid, s_join_ssid, sizeof(ssid));
    if (joined) {
        s_success_at_us = esp_timer_get_time();
        s_stop_at_us = s_success_at_us + HOTSPOT_SUCCESS_LINGER_US;
        s_success_ack = false;
        s_state = WIFI_HOTSPOT_SUCCESS;
        snprintf(s_message, sizeof(s_message), "Connected to %s", ssid);
    } else {
        s_state = WIFI_HOTSPOT_FAILED;
        strlcpy(s_message, join_failure_message(), sizeof(s_message));
        s_deadline_us = esp_timer_get_time() + HOTSPOT_TIMEOUT_US;
        /* No rescan here: the cached list stands, and a scan under
         * the returned AP would hop channels while the phone is
         * trying to rejoin it. Rescan stays a manual page action. */
    }
    unlock();

    if (joined) {
        ESP_LOGI(TAG, "setup hotspot joined %s", ssid);
        services_stop(false);
    } else {
        ESP_LOGW(TAG, "setup hotspot join failed for %s", ssid);
        if (!services_start()) {
            ESP_LOGW(TAG, "setup hotspot AP restart failed; retrying");
            lock();
            if (s_state == WIFI_HOTSPOT_FAILED) {
                s_ap_restart_at_us = esp_timer_get_time() + 2000000;
            }
            unlock();
        }
    }
}

/* Dedicated join handling: AP down (httpd stays up), save the
 * credentials (the keeper joins them), poll for the connection
 * until the submit-armed deadline. Early success finishes here;
 * failure is finished here at the deadline or by a poller, whichever
 * claims the generation first. */
static void join_task(void *arg) {
    uint32_t gen = (uint32_t)(uintptr_t)arg;
    char ssid[WIFI_FILE_SSID_MAX + 1] = {0};
    char password[WIFI_FILE_PASS_MAX + 1] = {0};
    int64_t deadline = 0;
    lock();
    bool current = hotspot_join_is_current(
        gen, s_join_gen, s_state == WIFI_HOTSPOT_CONNECTING);
    if (current && s_pending && s_pending_gen == gen) {
        strlcpy(ssid, s_pending_ssid, sizeof(ssid));
        strlcpy(password, s_pending_password, sizeof(password));
        s_pending = false;
        memset(s_pending_password, 0, sizeof(s_pending_password));
        deadline = s_join_deadline_us;
    }
    unlock();
    if (!ssid[0]) {
        memset(password, 0, sizeof(password));
        vTaskDelete(NULL);
        return;
    }

    {
        uint8_t primary = 0;
        wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
        esp_wifi_get_channel(&primary, &second);
        wifi_scan_entry_t scans[MAX_SCAN_SHOWN];
        int n = wifi_mgr_get_cached_scan(scans, MAX_SCAN_SHOWN);
        int rssi = 0, auth = -1;
        for (int i = 0; i < n; i++) {
            if (strcmp(scans[i].ssid, ssid) == 0) {
                rssi = scans[i].rssi;
                auth = scans[i].auth_mode;
            }
        }
        ESP_LOGI(TAG,
                 "hotspot submit ssid=%s ap_ch=%u scan_rssi=%d "
                 "scan_auth_mode=%d (auth -1 = not in scan list)",
                 ssid, primary, rssi, auth);
    }
    /* Single radio: the AP goes down first and the STA joins in pure
     * STA mode -- the proven settings/BLE provisioning path. The
     * phone was told on the submit page; the gadget screen carries
     * the result and the countdown. On failure the AP returns with
     * the same name/password for a retry; on success it stays down. */
    join_ap_down();
    lock();
    current = hotspot_join_is_current(
        gen, s_join_gen, s_state == WIFI_HOTSPOT_CONNECTING);
    unlock();
    if (current) {
        muse_settings_set_wifi(ssid, password);
    }
    memset(password, 0, sizeof(password));

    bool joined = false;
    while (esp_timer_get_time() < deadline) {
        if (connected_to(ssid)) {
            joined = true;
            break;
        }
        lock();
        current = hotspot_join_is_current(
            gen, s_join_gen, s_state == WIFI_HOTSPOT_CONNECTING);
        unlock();
        if (!current) {
            vTaskDelete(NULL);   /* a poller already terminated us */
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    if (!joined) joined = connected_to(ssid);
    finish_join(gen, joined);
    vTaskDelete(NULL);
}

/* Shared by the watchdog and the worker: at the deadline, terminate
 * the join (success only if the STA really is on the network), and
 * retry a failed failure-path AP restart. */
static void poll_join_termination(void) {
    lock();
    wifi_hotspot_state_t state = s_state;
    int64_t deadline = s_join_deadline_us;
    uint32_t gen = s_join_gen;
    char ssid[WIFI_FILE_SSID_MAX + 1];
    strlcpy(ssid, s_join_ssid, sizeof(ssid));
    int64_t restart_at = s_ap_restart_at_us;
    int64_t now = esp_timer_get_time();
    bool restart_due = state == WIFI_HOTSPOT_FAILED && restart_at &&
                       now >= restart_at;
    if (restart_due) {
        s_ap_restart_at_us = now + 2000000;   /* claim this retry */
    }
    unlock();

    hotspot_join_decision_t decision = hotspot_join_decide(
        state == WIFI_HOTSPOT_CONNECTING, deadline, now,
        ssid[0] && connected_to(ssid));
    if (decision == HOTSPOT_JOIN_SUCCEED ||
        decision == HOTSPOT_JOIN_FAIL) {
        ESP_LOGW(TAG, "join deadline reached; terminating attempt");
        finish_join(gen, decision == HOTSPOT_JOIN_SUCCEED);
        return;
    }
    if (restart_due && services_start()) {
        lock();
        if (s_state == WIFI_HOTSPOT_FAILED) s_ap_restart_at_us = 0;
        unlock();
        ESP_LOGI(TAG, "setup hotspot AP restart recovered");
    }
}

/* Dedicated watchdog: termination must not depend on the worker,
 * the join task, the HTTP thread, the keeper, or Wi-Fi events. */
static void watchdog_task(void *arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        poll_join_termination();
    }
}

static void worker_task(void *arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        /* Backstop poller, in case the watchdog is ever wedged in a
         * service restart. */
        poll_join_termination();
        lock();
        wifi_hotspot_state_t state = s_state;
        bool scan_req = s_scan_req;
        s_scan_req = false;
        int64_t deadline = s_deadline_us;
        int64_t stop_at = s_stop_at_us;
        int64_t success_at = s_success_at_us;
        unlock();

        if (state == WIFI_HOTSPOT_OFF) continue;
        int64_t now = esp_timer_get_time();

        if (scan_req && (state == WIFI_HOTSPOT_ACTIVE ||
                         state == WIFI_HOTSPOT_FAILED)) {
            wifi_mgr_scan_and_cache();
        }
        if (state == WIFI_HOTSPOT_SUCCESS && stop_at &&
            (now >= stop_at ||
             (s_success_ack && now >= success_at + HOTSPOT_SUCCESS_ACK_US))) {
            hotspot_stop_reason(s_success_ack ? "success, wizard acked"
                                              : "success linger elapsed");
            continue;
        }
        if ((state == WIFI_HOTSPOT_ACTIVE || state == WIFI_HOTSPOT_FAILED) &&
            deadline && now >= deadline) {
            hotspot_stop_reason("10 minute timeout");
        }
    }
}

static void make_password(char out[16]) {
    static const char chars[] = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < 8; i++) {
        out[i] = chars[esp_random() % (sizeof(chars) - 1)];
    }
    out[8] = '\0';
}

bool wifi_hotspot_start(void) {
    lock();
    bool already = s_state != WIFI_HOTSPOT_OFF;
    unlock();
    if (already) return true;

    lock();
    strlcpy(s_ap_ssid, identity_ble_name(), sizeof(s_ap_ssid));
    make_password(s_ap_password);
    s_state = WIFI_HOTSPOT_ACTIVE;
    strlcpy(s_message, "Join the hotspot, then pick your network.",
            sizeof(s_message));
    s_deadline_us = esp_timer_get_time() + HOTSPOT_TIMEOUT_US;
    s_stop_at_us = 0;
    s_success_at_us = 0;
    s_success_ack = false;
    s_join_deadline_us = 0;
    s_join_ssid[0] = '\0';
    s_ap_restart_at_us = 0;
    s_scan_req = true;   /* populate the network list */
    unlock();
    if (!services_start()) {
        lock();
        s_state = WIFI_HOTSPOT_OFF;
        s_ap_ssid[0] = '\0';
        memset(s_ap_password, 0, sizeof(s_ap_password));
        unlock();
        return false;
    }
    if (!s_worker) {
        xTaskCreate(worker_task, "hotspot", 6144, NULL, 4, &s_worker);
    }
    if (!s_watchdog) {
        xTaskCreate(watchdog_task, "hotspot_wd", 6144, NULL, 4,
                    &s_watchdog);
    }
    ESP_LOGI(TAG, "setup hotspot started");
    return true;
}

void wifi_hotspot_ack_success(void) {
    s_success_ack = true;
}

static void hotspot_stop_reason(const char *reason) {
    ESP_LOGI(TAG, "hotspot stop: %s", reason);
    wifi_hotspot_stop();
}

void wifi_hotspot_stop(void) {
    lock();
    bool was = s_state != WIFI_HOTSPOT_OFF;
    s_state = WIFI_HOTSPOT_OFF;
    s_ap_ssid[0] = '\0';
    memset(s_ap_password, 0, sizeof(s_ap_password));
    s_message[0] = '\0';
    s_deadline_us = 0;
    s_stop_at_us = 0;
    s_success_at_us = 0;
    s_success_ack = false;
    s_join_gen++;               /* supersede any join task */
    if (s_join_gen == 0) s_join_gen = 1;
    s_join_deadline_us = 0;
    s_join_ssid[0] = '\0';
    s_ap_restart_at_us = 0;
    s_pending = false;
    memset(s_pending_password, 0, sizeof(s_pending_password));
    unlock();
    if (!was) return;
    services_stop(false);
}

bool wifi_hotspot_active(void) {
    lock();
    bool active = s_state != WIFI_HOTSPOT_OFF;
    unlock();
    return active;
}

void wifi_hotspot_status(wifi_hotspot_status_t *out) {
    memset(out, 0, sizeof(*out));
    lock();
    out->state = s_state;
    strlcpy(out->ssid, s_ap_ssid, sizeof(out->ssid));
    strlcpy(out->password, s_ap_password, sizeof(out->password));
    strlcpy(out->message, s_message, sizeof(out->message));
    if (s_state == WIFI_HOTSPOT_CONNECTING && s_join_deadline_us) {
        /* The screen counts the join deadline down next to
         * "Joining ...", so a stuck join is visibly bounded. */
        out->seconds_left = hotspot_join_seconds_left(
            s_join_deadline_us, esp_timer_get_time());
    } else if (s_deadline_us) {
        int64_t left = (s_deadline_us - esp_timer_get_time()) / 1000000;
        out->seconds_left = left > 0 ? (int)left : 0;
    }
    unlock();
}

bool wifi_hotspot_setup_done(void) {
    char v[4] = {0};
    return config_get_str(WIFI_SETUP_DONE_KEY, v, sizeof(v)) && v[0] == '1';
}

void wifi_hotspot_mark_setup_done(void) {
    if (!wifi_hotspot_setup_done()) {
        config_set_str(WIFI_SETUP_DONE_KEY, "1");
    }
}

void wifi_hotspot_skip(void) {
    wifi_hotspot_mark_setup_done();
    ESP_LOGI(TAG, "Wi-Fi setup skipped; hotspot will not auto-start");
    wifi_hotspot_stop();
}
