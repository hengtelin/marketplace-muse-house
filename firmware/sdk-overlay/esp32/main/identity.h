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

// Both buffers must be at least 32 bytes. XXXXXX = last 3 WiFi STA MAC octets.
// node_id "homelink-XXXXXX" (lower) is the backend device identifier (used by
// device-token mint/refresh); ble_name "MuseGadget-XXXXXX" (upper) is the
// advertised BLE name.
void identity_init(void);
const char *identity_node_id(void);
const char *identity_ble_name(void);
const char *identity_mac(void);
const char *identity_device_id(void);
// The maker's SDK token in use, or NULL when there is none. A compiled-in
// CONFIG_GADGET_SDK_TOKEN wins; only a tokenless build falls back to the
// token imported from the SD card into NVS (sdk_token.h).
const char *identity_sdk_token(void);

typedef enum {
    IDENTITY_SDK_TOKEN_NONE = 0,
    IDENTITY_SDK_TOKEN_BUILT_IN,
    IDENTITY_SDK_TOKEN_SD_CARD,
} identity_sdk_token_source_t;

/* Which token identity_sdk_token() returns, and whether an SD-imported
 * token is stored (it may be shadowed by a built-in one). last4 buffers
 * are 5 bytes and receive only the final four characters ("" if none),
 * so Settings can show state without revealing the token. */
identity_sdk_token_source_t identity_sdk_token_source(void);
bool identity_sdk_token_imported_stored(char last4[5]);
void identity_sdk_token_active_last4(char last4[5]);

/* Forget the in-memory imported token after a full setup reset erased it
 * from NVS. A built-in token, if any, is unaffected. */
void identity_clear_imported_sdk_token(void);

/* Adopt a token just stored in NVS by the setup-hotspot page, so it is
 * active (and shown in Settings) without a reboot, with the same
 * semantics as the SD import: same NVS key, and a built-in token still
 * wins. Returns false (keeping the previous token) if it does not
 * validate. The token is never logged. */
bool identity_set_imported_sdk_token(const char *token);
