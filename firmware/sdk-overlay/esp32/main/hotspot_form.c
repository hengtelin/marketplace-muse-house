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

#include "hotspot_form.h"

#include <string.h>

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

typedef enum {
    DECODE_OK = 0,
    DECODE_TOO_LONG,   /* decoded value does not fit out */
    DECODE_MALFORMED,  /* bad % escape */
} decode_result_t;

/* URL-decode src[0..len) into out (still NUL-terminated on failure). */
static decode_result_t url_decode(const char *src, size_t len, char *out,
                                  size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < len; i++) {
        char c = src[i];
        if (c == '+') {
            c = ' ';
        } else if (c == '%') {
            if (i + 2 >= len) return DECODE_MALFORMED;
            int hi = hex_val(src[i + 1]);
            int lo = hex_val(src[i + 2]);
            if (hi < 0 || lo < 0) return DECODE_MALFORMED;
            c = (char)(hi * 16 + lo);
            i += 2;
        }
        if (o + 1 >= cap) {
            out[cap - 1] = '\0';
            return DECODE_TOO_LONG;
        }
        out[o++] = c;
    }
    out[o] = '\0';
    return DECODE_OK;
}

hotspot_form_result_t hotspot_form_parse_all(const char *body,
                                             size_t body_len,
                                             hotspot_form_t *out) {
    memset(out, 0, sizeof(*out));
    if (!body) return HOTSPOT_FORM_MALFORMED;

    char picked[WIFI_FILE_SSID_MAX + 1] = {0};
    char custom[WIFI_FILE_SSID_MAX + 1] = {0};
    /* Wider than any valid token, so an over-long paste is reported
     * as too long instead of silently truncated into a valid-looking
     * one. Wiped before return. */
    char token_big[192] = {0};
    bool picked_ok = true, custom_ok = true, password_ok = true;
    decode_result_t token_decode = DECODE_OK;

    size_t pos = 0;
    while (pos < body_len) {
        size_t pair_end = pos;
        while (pair_end < body_len && body[pair_end] != '&') pair_end++;
        size_t eq = pos;
        while (eq < pair_end && body[eq] != '=') eq++;
        if (eq < pair_end) {
            char name[24];
            if (url_decode(body + pos, eq - pos, name, sizeof(name)) ==
                DECODE_OK) {
                const char *value = body + eq + 1;
                size_t value_len = pair_end - eq - 1;
                if (strcmp(name, "ssid") == 0) {
                    picked_ok = url_decode(value, value_len, picked,
                                           sizeof(picked)) == DECODE_OK;
                } else if (strcmp(name, "custom_ssid") == 0) {
                    custom_ok = url_decode(value, value_len, custom,
                                           sizeof(custom)) == DECODE_OK;
                } else if (strcmp(name, "password") == 0) {
                    password_ok =
                        url_decode(value, value_len, out->password,
                                   WIFI_FILE_PASS_MAX + 1) == DECODE_OK;
                } else if (strcmp(name, "token") == 0) {
                    token_decode = url_decode(value, value_len, token_big,
                                              sizeof(token_big));
                }
            }
        }
        pos = pair_end + 1;
    }

    out->wifi_present = picked[0] || custom[0] || out->password[0] ||
                        !password_ok;
    out->token_present = token_big[0] != '\0' || token_decode != DECODE_OK;
    out->token_too_long =
        token_decode == DECODE_TOO_LONG ||
        strlen(token_big) > SDK_TOKEN_MAX_LEN;
    if (out->token_present && !out->token_too_long &&
        token_decode == DECODE_OK) {
        memcpy(out->token, token_big, strlen(token_big) + 1);
    }
    memset(token_big, 0, sizeof(token_big));

    if (!password_ok) return HOTSPOT_FORM_INVALID_PASSWORD;
    const char *chosen = custom[0] ? custom : picked;
    bool chosen_ok = custom[0] ? custom_ok : picked_ok;
    if (!chosen_ok || !chosen[0]) return HOTSPOT_FORM_INVALID_SSID;
    memcpy(out->ssid, chosen, strlen(chosen) + 1);

    wifi_file_import_result_t valid =
        wifi_credentials_validate(out->ssid, out->password);
    if (valid == WIFI_FILE_IMPORT_INVALID_SSID) {
        return HOTSPOT_FORM_INVALID_SSID;
    }
    if (valid != WIFI_FILE_IMPORT_OK) return HOTSPOT_FORM_INVALID_PASSWORD;
    return HOTSPOT_FORM_OK;
}

hotspot_form_result_t hotspot_form_parse(
    const char *body, size_t body_len, char ssid[WIFI_FILE_SSID_MAX + 1],
    char password[WIFI_FILE_PASS_MAX + 1]) {
    hotspot_form_t form;
    hotspot_form_result_t result =
        hotspot_form_parse_all(body, body_len, &form);
    memcpy(ssid, form.ssid, sizeof(form.ssid));
    memcpy(password, form.password, sizeof(form.password));
    memset(&form, 0, sizeof(form));
    return result;
}
