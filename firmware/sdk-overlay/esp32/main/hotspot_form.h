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

#include <stddef.h>

#include "wifi_file.h"

/*
 * Setup-hotspot form parsing (application/x-www-form-urlencoded).
 * Fields: ssid (picked from the scan list), custom_ssid (typed, wins
 * when non-empty), password. Pure logic, host-tested; the password is
 * never logged by callers.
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
