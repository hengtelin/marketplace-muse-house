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

#include "sdk_token.h"
#include "wifi_file.h"

/*
 * Setup-hotspot form parsing (application/x-www-form-urlencoded).
 * Fields: ssid (picked from the scan list), custom_ssid (typed, wins
 * when non-empty), password, and the optional token (the owner's SDK
 * token, pasted on the setup page instead of token.txt on the SD
 * card). Pure logic, host-tested; the password and token are never
 * logged or echoed by callers, and callers wipe them after use. Token
 * *validation* is sdk_token_parse()'s job; this only decodes the field
 * and reports whether Wi-Fi fields were submitted at all, so a
 * token-only submit (no network picked, no password) is possible.
 */

typedef enum {
    HOTSPOT_FORM_OK = 0,
    HOTSPOT_FORM_INVALID_SSID,
    HOTSPOT_FORM_INVALID_PASSWORD,
    HOTSPOT_FORM_MALFORMED,
} hotspot_form_result_t;

hotspot_form_result_t hotspot_form_parse(
    const char *body, size_t body_len, char ssid[WIFI_FILE_SSID_MAX + 1],
    char password[WIFI_FILE_PASS_MAX + 1]);

typedef struct {
    char ssid[WIFI_FILE_SSID_MAX + 1];
    char password[WIFI_FILE_PASS_MAX + 1];
    /* Raw decoded token field (unvalidated; wipe after use). Empty
     * when absent or when token_too_long is set. */
    char token[SDK_TOKEN_BUF_SIZE];
    bool token_present;   /* token field submitted non-empty */
    bool token_too_long;  /* decoded token longer than any valid token */
    bool wifi_present;    /* any of ssid/custom_ssid/password non-empty */
} hotspot_form_t;

/* Parse every field. The return value is the Wi-Fi verdict (same as
 * hotspot_form_parse); when wifi_present is false the caller ignores
 * it (token-only submit). */
hotspot_form_result_t hotspot_form_parse_all(const char *body,
                                             size_t body_len,
                                             hotspot_form_t *out);
