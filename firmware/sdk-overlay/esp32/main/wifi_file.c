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

#include "wifi_file.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static bool is_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' ||
           c == '\f';
}

wifi_file_import_result_t wifi_credentials_validate(const char *ssid,
                                                    const char *password) {
    if (!ssid) return WIFI_FILE_IMPORT_INVALID_SSID;
    size_t ssid_len = strlen(ssid);
    if (ssid_len == 0 || ssid_len > WIFI_FILE_SSID_MAX) {
        return WIFI_FILE_IMPORT_INVALID_SSID;
    }
    for (size_t i = 0; i < ssid_len; i++) {
        unsigned char c = (unsigned char)ssid[i];
        if (c < 0x20 || c == 0x7f) return WIFI_FILE_IMPORT_INVALID_SSID;
    }
    size_t pass_len = password ? strlen(password) : 0;
    if (pass_len != 0 && (pass_len < 8 || pass_len > WIFI_FILE_PASS_MAX)) {
        return WIFI_FILE_IMPORT_INVALID_PASSWORD;
    }
    for (size_t i = 0; i < pass_len; i++) {
        unsigned char c = (unsigned char)password[i];
        if (c < 0x20 || c == 0x7f) return WIFI_FILE_IMPORT_INVALID_PASSWORD;
    }
    return WIFI_FILE_IMPORT_OK;
}

/* Copy input[start..end) trimmed of surrounding whitespace into out.
 * Returns the trimmed length, or (size_t)-1 when it exceeds cap - 1. */
static size_t copy_trimmed(const char *input, size_t start, size_t end,
                           char *out, size_t cap) {
    while (start < end && is_space((unsigned char)input[start])) start++;
    while (end > start && is_space((unsigned char)input[end - 1])) end--;
    size_t len = end - start;
    if (len >= cap) return (size_t)-1;
    memcpy(out, input + start, len);
    out[len] = '\0';
    return len;
}

wifi_file_import_result_t wifi_file_parse(
    const char *input, size_t input_len, char ssid[WIFI_FILE_SSID_MAX + 1],
    char password[WIFI_FILE_PASS_MAX + 1]) {
    ssid[0] = '\0';
    password[0] = '\0';
    if (!input) return WIFI_FILE_IMPORT_INVALID_EMPTY;

    size_t start = 0;
    if (input_len >= 3 && (unsigned char)input[0] == 0xef &&
        (unsigned char)input[1] == 0xbb && (unsigned char)input[2] == 0xbf) {
        start = 3;
    }
    /* Skip leading blank lines, then line 1 is the SSID. */
    while (start < input_len &&
           (input[start] == '\r' || input[start] == '\n')) {
        start++;
    }
    size_t line1_end = start;
    while (line1_end < input_len && input[line1_end] != '\n') line1_end++;
    size_t ssid_len = copy_trimmed(input, start, line1_end, ssid,
                                   WIFI_FILE_SSID_MAX + 1);
    if (ssid_len == (size_t)-1) return WIFI_FILE_IMPORT_INVALID_SSID;
    if (ssid_len == 0) return WIFI_FILE_IMPORT_INVALID_EMPTY;

    /* The rest is the password line; anything beyond trailing whitespace
     * after a second newline is a format error. */
    size_t rest = line1_end < input_len ? line1_end + 1 : input_len;
    size_t line2_end = rest;
    while (line2_end < input_len && input[line2_end] != '\n') line2_end++;
    for (size_t i = line2_end; i < input_len; i++) {
        if (!is_space((unsigned char)input[i])) {
            return WIFI_FILE_IMPORT_INVALID_FORMAT;
        }
    }
    size_t pass_len = copy_trimmed(input, rest, line2_end, password,
                                   WIFI_FILE_PASS_MAX + 1);
    if (pass_len == (size_t)-1) return WIFI_FILE_IMPORT_INVALID_PASSWORD;
    return wifi_credentials_validate(ssid, password);
}

wifi_file_import_result_t wifi_file_import_file(const char *path,
                                                wifi_file_store_fn store,
                                                void *ctx) {
    if (!path || !store) return WIFI_FILE_IMPORT_IO_ERROR;
    FILE *f = fopen(path, "rb");
    if (!f) {
        return errno == ENOENT ? WIFI_FILE_IMPORT_NOT_FOUND
                               : WIFI_FILE_IMPORT_IO_ERROR;
    }
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf), f);
    bool more = n == sizeof(buf) && fgetc(f) != EOF;
    bool read_error = ferror(f) != 0;
    fclose(f);
    if (read_error) return WIFI_FILE_IMPORT_IO_ERROR;
    if (more) return WIFI_FILE_IMPORT_INVALID_FORMAT;

    char ssid[WIFI_FILE_SSID_MAX + 1];
    char password[WIFI_FILE_PASS_MAX + 1];
    wifi_file_import_result_t result = wifi_file_parse(buf, n, ssid, password);
    memset(buf, 0, sizeof(buf));
    if (result != WIFI_FILE_IMPORT_OK) {
        memset(password, 0, sizeof(password));
        return result;
    }
    wifi_file_store_result_t stored = store(ssid, password, ctx);
    memset(password, 0, sizeof(password));
    if (stored == WIFI_FILE_STORE_ERROR) return WIFI_FILE_IMPORT_STORE_ERROR;
    return stored == WIFI_FILE_STORE_UNCHANGED ? WIFI_FILE_IMPORT_UNCHANGED
                                               : WIFI_FILE_IMPORT_OK;
}

const char *wifi_file_import_result_name(wifi_file_import_result_t result) {
    switch (result) {
    case WIFI_FILE_IMPORT_OK: return "imported";
    case WIFI_FILE_IMPORT_UNCHANGED: return "unchanged";
    case WIFI_FILE_IMPORT_NOT_FOUND: return "no wifi.txt";
    case WIFI_FILE_IMPORT_INVALID_EMPTY: return "wifi.txt is empty";
    case WIFI_FILE_IMPORT_INVALID_SSID: return "wifi.txt SSID is invalid";
    case WIFI_FILE_IMPORT_INVALID_PASSWORD:
        return "wifi.txt password must be empty or 8-63 characters";
    case WIFI_FILE_IMPORT_INVALID_FORMAT:
        return "wifi.txt must be two lines: SSID, then password";
    case WIFI_FILE_IMPORT_IO_ERROR: return "wifi.txt could not be read";
    case WIFI_FILE_IMPORT_STORE_ERROR: return "wifi network could not be saved";
    }
    return "unknown";
}
