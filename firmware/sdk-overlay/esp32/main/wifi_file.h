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
 * wifi.txt on the SD card: line 1 is the SSID, line 2 the password
 * (empty or missing second line = open network). Same pattern as
 * token.txt: imported at boot, idempotent, file left in place.
 * The password is never logged.
 */

#define WIFI_FILE_SSID_MAX 32
#define WIFI_FILE_PASS_MAX 63

typedef enum {
    WIFI_FILE_IMPORT_OK = 0,       /* saved (new or changed) */
    WIFI_FILE_IMPORT_UNCHANGED,    /* already the saved network; no-op */
    WIFI_FILE_IMPORT_NOT_FOUND,
    WIFI_FILE_IMPORT_INVALID_EMPTY,
    WIFI_FILE_IMPORT_INVALID_SSID,
    WIFI_FILE_IMPORT_INVALID_PASSWORD,
    WIFI_FILE_IMPORT_INVALID_FORMAT,
    WIFI_FILE_IMPORT_IO_ERROR,
    WIFI_FILE_IMPORT_STORE_ERROR,
} wifi_file_import_result_t;

typedef enum {
    WIFI_FILE_STORE_ERROR = -1,
    WIFI_FILE_STORE_UNCHANGED = 0,
    WIFI_FILE_STORE_STORED = 1,
} wifi_file_store_result_t;

typedef wifi_file_store_result_t (*wifi_file_store_fn)(const char *ssid,
                                                       const char *password,
                                                       void *ctx);

/* Validate credentials from any source (wifi.txt, hotspot form):
 * SSID 1..32 bytes, password empty (open) or 8..63 bytes, no control
 * characters. Returns OK or the invalid reason. */
wifi_file_import_result_t wifi_credentials_validate(const char *ssid,
                                                    const char *password);

/* Parse wifi.txt contents. Surrounding whitespace/CRLF is trimmed per
 * line; a UTF-8 BOM is skipped. Extra non-empty lines are a format
 * error. Outputs are NUL-terminated. */
wifi_file_import_result_t wifi_file_parse(
    const char *input, size_t input_len, char ssid[WIFI_FILE_SSID_MAX + 1],
    char password[WIFI_FILE_PASS_MAX + 1]);

/* Read path, parse, and hand the credentials to store(). The file is
 * never deleted or modified. */
wifi_file_import_result_t wifi_file_import_file(const char *path,
                                                wifi_file_store_fn store,
                                                void *ctx);

const char *wifi_file_import_result_name(wifi_file_import_result_t result);
