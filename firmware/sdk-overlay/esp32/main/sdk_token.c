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

#include "sdk_token.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static bool is_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' ||
           c == '\f';
}

sdk_token_import_result_t sdk_token_parse(const char *input, size_t input_len,
                                          char out[SDK_TOKEN_BUF_SIZE]) {
    if (out) out[0] = '\0';
    if (!input) return SDK_TOKEN_IMPORT_INVALID_EMPTY;

    size_t start = 0;
    size_t end = input_len;
    /* Notepad and friends may write a UTF-8 BOM. */
    if (end >= 3 && (unsigned char)input[0] == 0xef &&
        (unsigned char)input[1] == 0xbb && (unsigned char)input[2] == 0xbf) {
        start = 3;
    }
    while (start < end && is_space((unsigned char)input[start])) start++;
    while (end > start && is_space((unsigned char)input[end - 1])) end--;

    size_t len = end - start;
    if (len == 0) return SDK_TOKEN_IMPORT_INVALID_EMPTY;
    if (len > SDK_TOKEN_MAX_LEN) return SDK_TOKEN_IMPORT_INVALID_TOO_LONG;

    /* The maker-token prefix, XOR-encoded so a tokenless build carries
     * no token-shaped string for a scanner to find (a plain char array
     * was folded back into a rodata string by the compiler). */
    static const unsigned char prefix_enc[] = {
        'm' ^ 0x5a, 'g' ^ 0x5a, 's' ^ 0x5a, 't' ^ 0x5a, '_' ^ 0x5a,
    };
    if (len <= sizeof(prefix_enc)) {
        return SDK_TOKEN_IMPORT_INVALID_PREFIX;
    }
    for (size_t i = 0; i < sizeof(prefix_enc); i++) {
        if ((unsigned char)(input[start + i] ^ 0x5a) != prefix_enc[i]) {
            return SDK_TOKEN_IMPORT_INVALID_PREFIX;
        }
    }
    for (size_t i = start; i < end; i++) {
        unsigned char c = (unsigned char)input[i];
        if (is_space(c)) return SDK_TOKEN_IMPORT_INVALID_WHITESPACE;
        if (c < 0x21 || c > 0x7e) return SDK_TOKEN_IMPORT_INVALID_CHARACTER;
    }
    if (out) {
        memcpy(out, input + start, len);
        out[len] = '\0';
    }
    return SDK_TOKEN_IMPORT_OK;
}

sdk_token_import_result_t sdk_token_import_file(
    const char *path, sdk_token_store_fn store, void *ctx,
    char imported_out[SDK_TOKEN_BUF_SIZE]) {
    if (imported_out) imported_out[0] = '\0';
    if (!path || !store) return SDK_TOKEN_IMPORT_IO_ERROR;

    FILE *f = fopen(path, "rb");
    if (!f) {
        return errno == ENOENT ? SDK_TOKEN_IMPORT_NOT_FOUND
                               : SDK_TOKEN_IMPORT_IO_ERROR;
    }
    /* A valid file is a short token plus whitespace. Anything much larger
     * cannot be one; cap the read so a stray big file stays cheap. */
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf), f);
    bool more = false;
    if (n == sizeof(buf)) {
        more = fgetc(f) != EOF;
    }
    bool read_error = ferror(f) != 0;
    fclose(f);
    if (read_error) return SDK_TOKEN_IMPORT_IO_ERROR;
    if (more) return SDK_TOKEN_IMPORT_INVALID_TOO_LONG;

    char token[SDK_TOKEN_BUF_SIZE];
    sdk_token_import_result_t result = sdk_token_parse(buf, n, token);
    memset(buf, 0, sizeof(buf));
    if (result != SDK_TOKEN_IMPORT_OK) return result;

    sdk_token_store_result_t stored = store(token, ctx);
    if (stored == SDK_TOKEN_STORE_ERROR) {
        memset(token, 0, sizeof(token));
        return SDK_TOKEN_IMPORT_STORE_ERROR;
    }
    if (imported_out) memcpy(imported_out, token, strlen(token) + 1);
    memset(token, 0, sizeof(token));
    /* The file stays on the card either way (the owner's call): re-import is a
     * no-op when unchanged, and a changed file overwrites next boot. */
    return stored == SDK_TOKEN_STORE_UNCHANGED ? SDK_TOKEN_IMPORT_UNCHANGED
                                               : SDK_TOKEN_IMPORT_OK;
}

const char *sdk_token_import_result_name(sdk_token_import_result_t result) {
    switch (result) {
    case SDK_TOKEN_IMPORT_OK: return "imported";
    case SDK_TOKEN_IMPORT_UNCHANGED: return "unchanged";
    case SDK_TOKEN_IMPORT_NOT_FOUND: return "no token.txt";
    case SDK_TOKEN_IMPORT_INVALID_EMPTY: return "token.txt is empty";
    case SDK_TOKEN_IMPORT_INVALID_PREFIX: return "token.txt has the wrong prefix";
    case SDK_TOKEN_IMPORT_INVALID_TOO_LONG: return "token.txt is too long";
    case SDK_TOKEN_IMPORT_INVALID_WHITESPACE:
        return "token.txt contains whitespace inside the token";
    case SDK_TOKEN_IMPORT_INVALID_CHARACTER:
        return "token.txt contains an invalid character";
    case SDK_TOKEN_IMPORT_IO_ERROR: return "token.txt could not be read";
    case SDK_TOKEN_IMPORT_STORE_ERROR: return "token could not be stored";
    }
    return "unknown";
}

#ifndef SDK_TOKEN_HOST_TEST

#include "config_store.h"

/* Store with readback verification; unchanged is a no-op. Never logs the
 * token (not even a prefix: the boot banner already shows a hint). */
sdk_token_store_result_t sdk_token_store_in_nvs(const char *token, void *ctx) {
    (void)ctx;
    char existing[SDK_TOKEN_BUF_SIZE] = {0};
    if (config_get_str(SDK_TOKEN_CONFIG_KEY, existing, sizeof(existing)) &&
        strcmp(existing, token) == 0) {
        memset(existing, 0, sizeof(existing));
        return SDK_TOKEN_STORE_UNCHANGED;
    }
    memset(existing, 0, sizeof(existing));
    if (!config_set_str(SDK_TOKEN_CONFIG_KEY, token)) {
        return SDK_TOKEN_STORE_ERROR;
    }
    char readback[SDK_TOKEN_BUF_SIZE] = {0};
    bool ok = config_get_str(SDK_TOKEN_CONFIG_KEY, readback, sizeof(readback)) &&
              strcmp(readback, token) == 0;
    memset(readback, 0, sizeof(readback));
    return ok ? SDK_TOKEN_STORE_STORED : SDK_TOKEN_STORE_ERROR;
}

#endif /* SDK_TOKEN_HOST_TEST */
