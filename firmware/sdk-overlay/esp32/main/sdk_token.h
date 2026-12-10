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
 * SD-card SDK-token import.
 *
 * The group firmware is built without a maker token. Each owner may put
 * token.txt in the microSD card root; at boot the firmware validates it and
 * stores it in NVS under SDK_TOKEN_CONFIG_KEY. The file is deliberately left
 * in place (the owner's call): re-import is idempotent, a changed file overwrites
 * the stored token, and after a full reset the same card can provision the
 * gadget again. A compiled-in CONFIG_GADGET_SDK_TOKEN, when a build has
 * one, always wins over the imported fallback (see identity.c).
 *
 * The token itself is never logged or shown in full.
 */

#define SDK_TOKEN_CONFIG_KEY "sdk_token"
#define SDK_TOKEN_MAX_LEN 63
#define SDK_TOKEN_BUF_SIZE (SDK_TOKEN_MAX_LEN + 1)

typedef enum {
    SDK_TOKEN_IMPORT_OK = 0,       /* stored (new or changed) */
    SDK_TOKEN_IMPORT_UNCHANGED,    /* already stored; no-op */
    SDK_TOKEN_IMPORT_NOT_FOUND,    /* no token.txt */
    SDK_TOKEN_IMPORT_INVALID_EMPTY,
    SDK_TOKEN_IMPORT_INVALID_PREFIX,
    SDK_TOKEN_IMPORT_INVALID_TOO_LONG,
    SDK_TOKEN_IMPORT_INVALID_WHITESPACE,
    SDK_TOKEN_IMPORT_INVALID_CHARACTER,
    SDK_TOKEN_IMPORT_IO_ERROR,
    SDK_TOKEN_IMPORT_STORE_ERROR,
} sdk_token_import_result_t;

typedef enum {
    SDK_TOKEN_STORE_ERROR = -1,
    SDK_TOKEN_STORE_UNCHANGED = 0,
    SDK_TOKEN_STORE_STORED = 1,
} sdk_token_store_result_t;

/* Store callback: persist token (with readback verification) unless the
 * stored value already matches. */
typedef sdk_token_store_result_t (*sdk_token_store_fn)(const char *token,
                                                       void *ctx);

/* Validate raw file contents: optional UTF-8 BOM, surrounding ASCII
 * whitespace trimmed, then the maker-token prefix, total length
 * 6..SDK_TOKEN_MAX_LEN, no embedded whitespace or control characters.
 * On success writes the NUL-terminated token to out. */
sdk_token_import_result_t sdk_token_parse(const char *input, size_t input_len,
                                          char out[SDK_TOKEN_BUF_SIZE]);

/* Read path, validate, and hand the token to store(). The file is never
 * deleted or modified, whatever the outcome. imported_out (optional)
 * receives the validated token on OK/UNCHANGED. */
sdk_token_import_result_t sdk_token_import_file(
    const char *path, sdk_token_store_fn store, void *ctx,
    char imported_out[SDK_TOKEN_BUF_SIZE]);

const char *sdk_token_import_result_name(sdk_token_import_result_t result);

#ifndef SDK_TOKEN_HOST_TEST
/* NVS store callback for sdk_token_import_file (sd_setup.c): readback-
 * verified, unchanged is a no-op. */
sdk_token_store_result_t sdk_token_store_in_nvs(const char *token, void *ctx);
#endif
