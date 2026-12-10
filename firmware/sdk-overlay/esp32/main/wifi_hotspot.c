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
#include "muse_settings.h"
#include "muse_wifi.h"
#include "wifi_mgr.h"
#include "wifi_setup.h"

static const char *TAG = "link.hotspot";

#define HOTSPOT_TIMEOUT_US (10LL * 60 * 1000 * 1000)
/* The join task polls for success until this long before the
 * submit-armed deadline (hotspot_join.h); the watchdog terminates
 * the attempt at the deadline itself, whatever is blocked. */
#define HOTSPOT_JOIN_POLL_MARGIN_US (2LL * 1000 * 1000)
/* After success the AP is already down (see join_task); this linger
 * only bounds how long the SUCCESS state stays readable before OFF.
 * The wizard's ack stops it sooner. */
#define HOTSPOT_SUCCESS_LINGER_US (15LL * 1000 * 1000)
#define HOTSPOT_SUCCESS_ACK_US (2LL * 1000 * 1000)
#define MAX_SCAN_SHOWN 16

static SemaphoreHandle_t s_lock;
static SemaphoreHandle_t s_services_lock;  /* serializes AP/HTTP/DNS up/down */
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
static int s_dns_sock = -1;
static volatile bool s_dns_run;
static bool s_scan_req;

/* The in-flight join attempt. The deadline is armed in the submit
 * handler, before any blocking teardown, and the generation is
 * bumped when the watchdog terminates the attempt (or the hotspot
 * stops) so a late join task cannot clobber the outcome. */
static uint32_t s_join_gen;
static int64_t s_join_deadline_us;
static char s_join_ssid[WIFI_FILE_SSID_MAX + 1];

static void lock(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    xSemaphoreTake(s_lock, portMAX_DELAY);
}
static void unlock(void) { xSemaphoreGive(s_lock); }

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
        "<label>Network</label><select name=ssid>");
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

typedef struct {
    uint32_t gen;
    char ssid[WIFI_FILE_SSID_MAX + 1];
    char password[WIFI_FILE_PASS_MAX + 1];  /* wiped by the join task */
} join_arg_t;

static void join_task(void *arg);
static void ensure_watchdog(void);

static esp_err_t connect_handler(httpd_req_t *req) {
    char body[512];
    int total = 0;
    while (total < (int)sizeof(body) - 1) {
        int r = httpd_req_recv(req, body + total, sizeof(body) - 1 - total);
        if (r <= 0) break;
        total += r;
    }
    body[total] = '\0';

    /* One join at a time. This also closes the setup page while it
     * is briefly reachable on the home network during the join
     * (the HTTP server stays up; only the AP goes down). Checked
     * before parsing so an invalid submit cannot clobber the
     * CONNECTING state either. */
    lock();
    bool busy = s_state == WIFI_HOTSPOT_CONNECTING ||
                s_state == WIFI_HOTSPOT_SUCCESS;
    unlock();
    if (busy) {
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/");
        return httpd_resp_send(req, NULL, 0);
    }

    char ssid[WIFI_FILE_SSID_MAX + 1];
    char password[WIFI_FILE_PASS_MAX + 1];
    hotspot_form_result_t result =
        hotspot_form_parse(body, total, ssid, password);
    memset(body, 0, sizeof(body));
    if (result != HOTSPOT_FORM_OK) {
        memset(password, 0, sizeof(password));
        set_state(WIFI_HOTSPOT_FAILED,
                  result == HOTSPOT_FORM_INVALID_PASSWORD
                      ? "Password must be empty or 8-63 characters."
                      : "Pick or type a network name.");
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/");
        return httpd_resp_send(req, NULL, 0);
    }

    join_arg_t *arg = malloc(sizeof(*arg));
    if (!arg) {
        memset(password, 0, sizeof(password));
        set_state(WIFI_HOTSPOT_FAILED, "Could not start join. Retry.");
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/");
        return httpd_resp_send(req, NULL, 0);
    }
    lock();
    arg->gen = ++s_join_gen;
    s_join_deadline_us = hotspot_join_deadline_us(esp_timer_get_time());
    strlcpy(s_join_ssid, ssid, sizeof(s_join_ssid));
    strlcpy(arg->ssid, ssid, sizeof(arg->ssid));
    strlcpy(arg->password, password, sizeof(arg->password));
    s_state = WIFI_HOTSPOT_CONNECTING;
    snprintf(s_message, sizeof(s_message), "Joining %s...", ssid);
    unlock();
    memset(password, 0, sizeof(password));
    ensure_watchdog();
    ESP_LOGI(TAG,
             "setup form submitted ssid=%s gen=%u join_deadline_in_s=%d",
             ssid, (unsigned)arg->gen,
             (int)(HOTSPOT_JOIN_WAIT_US / 1000000));
    if (xTaskCreate(join_task, "hotspot_join", 6144, arg, 5, NULL) != pdPASS) {
        ESP_LOGW(TAG, "join task spawn failed gen=%u", (unsigned)arg->gen);
        uint32_t gen = arg->gen;
        memset(arg->password, 0, sizeof(arg->password));
        free(arg);
        lock();
        if (s_join_gen == gen) {
            s_join_deadline_us = 0;
            s_state = WIFI_HOTSPOT_FAILED;
            strlcpy(s_message, "Could not start join. Retry.",
                    sizeof(s_message));
        }
        unlock();
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/");
        return httpd_resp_send(req, NULL, 0);
    }

    httpd_resp_set_type(req, "text/html");
    /* The AP goes down while the STA joins (single radio; AP+STA
     * channel hops dropped the phone mid-join, 2026-12-09), so this
     * page usually cannot poll its way to the answer. Say so up
     * front, bound the polling, and give the retry path instead of
     * spinning on "Connecting..." forever. */
    return httpd_resp_sendstr(req,
        "<!doctype html><html><head><meta charset=utf-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>Muse Wi-Fi setup</title></head>"
        "<body style='font-family:sans-serif;margin:24px'>"
        "<h2>Connecting...</h2><p id=m>Joining your network. The setup "
        "hotspot will disappear while it joins -- watch the gadget "
        "screen. If it fails, the hotspot comes back with the same "
        "name and password: rejoin it and open http://192.168.4.1 "
        "to retry.</p><script>"
        "let errs=0,t0=Date.now();"
        "let iv=setInterval(async()=>{"
        "if(Date.now()-t0>50000){clearInterval(iv);"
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
        "</script></body></html>");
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
 * the AP goes down while the STA joins and comes back, with the
 * same name/password, if the join fails. The HTTP server is NOT
 * stopped for a join: httpd_stop() waits unboundedly for the HTTP
 * thread (ESP-IDF httpd_main.c), and wizardfix2 called it from the
 * one worker task before arming any join deadline, so a wedged
 * HTTP thread left "Joining ..." on screen for 5 minutes with no
 * timeout able to fire (2026-12-09). Keeping httpd up also means
 * the phone's /status poll works again the moment the AP returns.
 * Submissions are rejected while CONNECTING/SUCCESS, so the page
 * being briefly reachable on the home network cannot start a
 * second join. Full stop (success teardown, skip, timeout) still
 * stops httpd, after the state has already left CONNECTING. */
static bool services_start_locked(void) {
    char ssid[33], password[16];
    lock();
    strlcpy(ssid, s_ap_ssid, sizeof(ssid));
    strlcpy(password, s_ap_password, sizeof(password));
    unlock();
    bool ok = true;
    if (!wifi_mgr_ap_active() && !wifi_mgr_ap_start(ssid, password)) {
        ESP_LOGW(TAG, "services_start: AP start failed");
        ok = false;
    }
    if (!s_httpd && !http_start()) {
        ESP_LOGW(TAG, "services_start: HTTP start failed");
        ok = false;
    }
    if (!s_dns_run) {
        s_dns_run = true;
        if (xTaskCreate(dns_task, "hotspot_dns", 4096, NULL, 4, NULL) != pdPASS) {
            s_dns_run = false;
            ESP_LOGW(TAG, "services_start: DNS task spawn failed");
            ok = false;
        }
    }
    ESP_LOGI(TAG, "services_start ok=%d ap_active=%d httpd=%d dns=%d",
             ok, wifi_mgr_ap_active(), s_httpd != NULL, s_dns_run);
    return ok;
}

static void dns_stop_wait(void) {
    s_dns_run = false;
    /* The DNS task polls its run flag on a 1 s recv timeout and
     * closes its socket on the way out; wait (bounded) for that
     * before a restart binds port 53 again. */
    for (int i = 0; i < 30 && s_dns_sock >= 0; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/* Join path teardown: AP + captive DNS down, HTTP stays up. */
static void join_ap_down_locked(void) {
    dns_stop_wait();
    wifi_mgr_ap_stop();
    ESP_LOGI(TAG, "join_ap_down done ap_active=%d", wifi_mgr_ap_active());
}

static void services_stop_locked(bool wait_dns) {
    s_dns_run = false;
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    wifi_mgr_ap_stop();
    if (wait_dns) dns_stop_wait();
}

/* State is always set before these run, so blocking here on a
 * wedged teardown cannot block the screen result or the watchdog
 * termination; it only serializes the restart itself. */
static bool services_start(void) {
    if (s_services_lock) xSemaphoreTake(s_services_lock, portMAX_DELAY);
    bool ok = services_start_locked();
    if (s_services_lock) xSemaphoreGive(s_services_lock);
    return ok;
}

static void join_ap_down(void) {
    if (s_services_lock) xSemaphoreTake(s_services_lock, portMAX_DELAY);
    join_ap_down_locked();
    if (s_services_lock) xSemaphoreGive(s_services_lock);
}

static void services_stop(bool wait_dns) {
    if (s_services_lock) xSemaphoreTake(s_services_lock, portMAX_DELAY);
    services_stop_locked(wait_dns);
    if (s_services_lock) xSemaphoreGive(s_services_lock);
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

/* Claim the outcome of attempt gen. Returns false when the attempt
 * was already terminated (watchdog) or superseded, in which case
 * the caller must not touch state or services. On failure the AP
 * returns with the same name/password for a retry; on success it
 * stays down. State is set before services restart, so the screen
 * shows the result even if restarting the AP blocks. */
static bool finish_join(uint32_t gen, bool joined, const char *why,
                        const char *source) {
    char ssid[WIFI_FILE_SSID_MAX + 1];
    lock();
    if (!hotspot_join_is_current(gen, s_join_gen,
                                 s_state == WIFI_HOTSPOT_CONNECTING)) {
        unlock();
        ESP_LOGW(TAG, "finish_join gen=%u from %s superseded; ignoring",
                 (unsigned)gen, source);
        return false;
    }
    strlcpy(ssid, s_join_ssid, sizeof(ssid));
    s_join_deadline_us = 0;
    if (joined) {
        s_success_at_us = esp_timer_get_time();
        s_stop_at_us = s_success_at_us + HOTSPOT_SUCCESS_LINGER_US;
        s_success_ack = false;
        s_state = WIFI_HOTSPOT_SUCCESS;
        snprintf(s_message, sizeof(s_message), "Connected to %s", ssid);
    } else {
        s_deadline_us = esp_timer_get_time() + HOTSPOT_TIMEOUT_US;
        s_scan_req = true;   /* fresh list for the retry */
        s_state = WIFI_HOTSPOT_FAILED;
        strlcpy(s_message, why, sizeof(s_message));
    }
    unlock();
    ESP_LOGI(TAG, "join finished gen=%u ssid=%s joined=%d source=%s why=%s",
             (unsigned)gen, ssid, joined, source, joined ? "-" : why);
    if (!joined && !services_start()) {
        ESP_LOGW(TAG, "setup hotspot AP restart failed after join failure");
    }
    return true;
}

/* Backstop termination, polled by the watchdog task and the worker
 * task independently of the join task, the keeper, Wi-Fi events,
 * and the HTTP client. At the submit-armed deadline the attempt
 * ends: success if the STA is on the network by then, failure with
 * the AP back otherwise. Bumping the generation first means a join
 * task that later unblocks cannot overwrite this outcome. */
static void terminate_join_if_expired(const char *source) {
    lock();
    bool connecting = s_state == WIFI_HOTSPOT_CONNECTING;
    uint32_t gen = s_join_gen;
    int64_t deadline = s_join_deadline_us;
    char ssid[WIFI_FILE_SSID_MAX + 1];
    strlcpy(ssid, s_join_ssid, sizeof(ssid));
    unlock();
    if (!connecting) return;
    int64_t now = esp_timer_get_time();
    if (hotspot_join_decide(true, deadline, now, false) == HOTSPOT_JOIN_WAIT) {
        return;
    }
    bool joined = connected_to(ssid);
    hotspot_join_decision_t decision =
        hotspot_join_decide(true, deadline, esp_timer_get_time(), joined);
    if (decision == HOTSPOT_JOIN_WAIT || decision == HOTSPOT_JOIN_IDLE) return;
    ESP_LOGW(TAG,
             "join watchdog terminating gen=%u ssid=%s joined=%d "
             "disconnect_reason=%u source=%s",
             (unsigned)gen, ssid, joined,
             wifi_mgr_last_disconnect_reason(), source);
    /* Claim by generation bump under the lock, then finish with the
     * new generation so finish_join's currency check passes exactly
     * once, for this terminator. */
    lock();
    if (!hotspot_join_is_current(gen, s_join_gen,
                                 s_state == WIFI_HOTSPOT_CONNECTING)) {
        unlock();
        return;
    }
    uint32_t claimed = ++s_join_gen;
    unlock();
    finish_join(claimed, joined,
                joined ? NULL : "Join timed out. Retry (2.4 GHz only).",
                source);
}

static void join_task(void *argp) {
    join_arg_t *arg = argp;
    int64_t started = esp_timer_get_time();
    {
        uint8_t primary = 0;
        wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
        esp_wifi_get_channel(&primary, &second);
        wifi_scan_entry_t scans[MAX_SCAN_SHOWN];
        int n = wifi_mgr_get_cached_scan(scans, MAX_SCAN_SHOWN);
        int rssi = 0, auth = -1;
        for (int i = 0; i < n; i++) {
            if (strcmp(scans[i].ssid, arg->ssid) == 0) {
                rssi = scans[i].rssi;
                auth = scans[i].auth_mode;
            }
        }
        ESP_LOGI(TAG,
                 "hotspot submit ssid=%s gen=%u ap_ch=%u scan_rssi=%d "
                 "scan_auth_mode=%d (auth -1 = not in scan list; "
                 "3=WPA2 6=WPA3 7=WPA2/WPA3)",
                 arg->ssid, (unsigned)arg->gen, primary, rssi, auth);
    }
    /* Single radio: AP+STA joining a network on another channel hops
     * the AP channel through the STA scan/join and drops the phone,
     * so the AP goes down first and the STA joins in pure STA mode
     * -- the proven settings/BLE provisioning path. The phone was
     * told on the submit page; the gadget screen carries the
     * result. HTTP stays up (see services_start comment). */
    join_ap_down();
    ESP_LOGI(TAG, "join gen=%u ap down after %lld ms; saving credentials",
             (unsigned)arg->gen,
             (long long)((esp_timer_get_time() - started) / 1000));
    lock();
    bool current = hotspot_join_is_current(
        arg->gen, s_join_gen, s_state == WIFI_HOTSPOT_CONNECTING);
    int64_t deadline = s_join_deadline_us;
    unlock();
    if (!current) {
        ESP_LOGW(TAG, "join gen=%u superseded before save; abandoning",
                 (unsigned)arg->gen);
        memset(arg->password, 0, sizeof(arg->password));
        free(arg);
        vTaskDelete(NULL);
        return;
    }
    /* Submitting credentials means Wi-Fi on and awake: a persisted
     * wifi_on=false or a stuck nap would make the keeper refuse
     * the join while the screen says Joining. */
    if (!muse_settings_wifi_on()) {
        ESP_LOGW(TAG, "join gen=%u wifi was off; turning on",
                 (unsigned)arg->gen);
        muse_settings_set_wifi_on(true);
    }
    muse_wifi_nap(false);
    muse_settings_set_wifi(arg->ssid, arg->password);
    memset(arg->password, 0, sizeof(arg->password));
    ESP_LOGI(TAG, "join gen=%u credentials saved after %lld ms; "
                  "polling keeper join",
             (unsigned)arg->gen,
             (long long)((esp_timer_get_time() - started) / 1000));
    bool joined = false;
    int64_t poll_until = deadline - HOTSPOT_JOIN_POLL_MARGIN_US;
    int64_t next_log = esp_timer_get_time() + 5LL * 1000 * 1000;
    while (esp_timer_get_time() < poll_until) {
        if (connected_to(arg->ssid)) {
            joined = true;
            break;
        }
        lock();
        current = hotspot_join_is_current(
            arg->gen, s_join_gen, s_state == WIFI_HOTSPOT_CONNECTING);
        unlock();
        if (!current) break;   /* watchdog terminated it */
        if (esp_timer_get_time() >= next_log) {
            next_log += 5LL * 1000 * 1000;
            char joining[WIFI_FILE_SSID_MAX + 1] = {0};
            ESP_LOGI(TAG,
                     "join gen=%u still joining after %lld ms "
                     "keeper_joining=%s disconnect_reason=%u",
                     (unsigned)arg->gen,
                     (long long)((esp_timer_get_time() - started) / 1000),
                     wifi_mgr_joining(joining, sizeof(joining)) ? joining : "-",
                     wifi_mgr_last_disconnect_reason());
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    if (!joined) joined = connected_to(arg->ssid);
    ESP_LOGI(TAG, "join gen=%u poll done joined=%d after %lld ms",
             (unsigned)arg->gen, joined,
             (long long)((esp_timer_get_time() - started) / 1000));
    finish_join(arg->gen, joined,
                joined ? NULL : join_failure_message(), "join_task");
    free(arg);
    vTaskDelete(NULL);
}

/* Independent of the worker (which can block in a scan), the join
 * task (which can block in radio teardown), the keeper, and the
 * HTTP client. Priority above all three so it cannot be starved
 * by them; it only polls state and, at the deadline, terminates. */
static void watchdog_task(void *arg) {
    (void)arg;
    int64_t next_ap_retry = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        terminate_join_if_expired("watchdog");
        /* Failure shown but AP restart failed/blocked: keep trying
         * so the retry hotspot does come back. */
        lock();
        bool failed = s_state == WIFI_HOTSPOT_FAILED;
        unlock();
        int64_t now = esp_timer_get_time();
        if (failed && !wifi_mgr_ap_active() && now >= next_ap_retry) {
            next_ap_retry = now + 5LL * 1000 * 1000;
            ESP_LOGW(TAG, "watchdog retrying hotspot AP restart");
            services_start();
        }
    }
}

static void ensure_watchdog(void) {
    if (!s_watchdog &&
        xTaskCreate(watchdog_task, "hotspot_wd", 4096, NULL, 6,
                    &s_watchdog) != pdPASS) {
        s_watchdog = NULL;
        ESP_LOGW(TAG, "watchdog spawn failed; worker backstop only");
    }
}

static void worker_task(void *arg) {
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        /* Second backstop poller, in case the watchdog task could
         * not be created. */
        terminate_join_if_expired("worker");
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
            /* The list scan hops the single radio off the AP
             * channel. Once at start / after a failure, before the
             * phone rejoins, that is invisible; under an associated
             * phone it can drop the very session using the list.
             * Skip it then -- the cached list is already shown. */
            int stations = wifi_mgr_ap_station_count();
            if (stations > 0) {
                ESP_LOGI(TAG, "hotspot list scan skipped: %d station(s) associated",
                         stations);
            } else {
                wifi_mgr_ap_scan_allow(true);
                wifi_mgr_scan_and_cache();
                wifi_mgr_ap_scan_allow(false);
            }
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

/* Stable per-device hotspot password: generated once, stored in
 * NVS, reused on every start (first, retry after a failed join,
 * manual Settings start, wizard re-run), so the QR code, the
 * on-screen text, and the running AP always agree and a phone's
 * saved network never goes stale between attempts. Trade-off:
 * anyone who has seen the password once (screen/QR photo) could
 * join a future setup hotspot if in range while it is up (only
 * when the user opens setup, 10-minute windows); the gate remains
 * physical presence at the screen, as with the QR code itself.
 * Each unit generates its own, so the group shares nothing.
 * Never log the password. */
#define HOTSPOT_PASSWORD_KEY "hotspot_pw"
static void load_or_make_password(char out[16]) {
    char stored[16] = {0};
    if (config_get_str(HOTSPOT_PASSWORD_KEY, stored, sizeof(stored)) &&
        strlen(stored) == 8) {
        strlcpy(out, stored, 16);
        ESP_LOGI(TAG, "hotspot password source=nvs (stable per device)");
        return;
    }
    make_password(out);
    if (config_set_str(HOTSPOT_PASSWORD_KEY, out)) {
        ESP_LOGI(TAG, "hotspot password source=new, stored for reuse");
    } else {
        ESP_LOGW(TAG, "hotspot password could not be stored; this start only");
    }
}

bool wifi_hotspot_start(void) {
    if (!s_services_lock) s_services_lock = xSemaphoreCreateMutex();
    lock();
    bool already = s_state != WIFI_HOTSPOT_OFF;
    unlock();
    if (already) return true;

    lock();
    strlcpy(s_ap_ssid, identity_ble_name(), sizeof(s_ap_ssid));
    load_or_make_password(s_ap_password);
    s_state = WIFI_HOTSPOT_ACTIVE;
    strlcpy(s_message, "Join the hotspot, then pick your network.",
            sizeof(s_message));
    s_deadline_us = esp_timer_get_time() + HOTSPOT_TIMEOUT_US;
    s_stop_at_us = 0;
    s_success_at_us = 0;
    s_success_ack = false;
    s_join_deadline_us = 0;
    s_join_ssid[0] = '\0';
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
    ensure_watchdog();
    if (!s_worker &&
        xTaskCreate(worker_task, "hotspot", 6144, NULL, 4, &s_worker) != pdPASS) {
        s_worker = NULL;
        ESP_LOGW(TAG, "hotspot worker spawn failed; watchdog still guards joins");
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
    s_join_gen++;            /* a join task in flight is superseded */
    s_join_deadline_us = 0;
    s_join_ssid[0] = '\0';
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
    if (s_state == WIFI_HOTSPOT_CONNECTING) {
        /* The screen counts the join deadline down, so a join that
         * is going to be terminated visibly reaches zero. */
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
