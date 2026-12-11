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

#include "identity.h"

#include <stdio.h>
#include <ctype.h>
#include <string.h>

#include "esp_mac.h"
#include "esp_log.h"

#include "config_store.h"
#include "sdk_token.h"

static const char *TAG = "link.identity";

// Device identity. The device advertises over BLE as "MuseGadget-XXXXXX" and
// identifies itself to the remote service as node_id "homelink-XXXXXX"
// (device-token mint/refresh). XXXXXX = last 3 WiFi
// STA MAC octets in hex. Builds may change the visible BLE prefix
// (CONFIG_HOMEHUB_BLE_NAME_PREFIX) and bench boards add a suffix
// (CONFIG_HOMEHUB_BLE_NAME_SUFFIX); the node_id prefix is fixed.
#define BLE_NAME_PREFIX CONFIG_HOMEHUB_BLE_NAME_PREFIX CONFIG_HOMEHUB_BLE_NAME_SUFFIX
#define NODE_ID_PREFIX "homelink"

static char s_node_id[32];
static char s_ble_name[32];
static char s_mac[18];
static char s_device_id[48];
static char s_imported_sdk_token[SDK_TOKEN_BUF_SIZE];

void identity_init(void) {
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
        ESP_LOGW(TAG, "esp_read_mac failed; using zeros");
    }
    snprintf(s_node_id, sizeof(s_node_id),
             NODE_ID_PREFIX "-%02x%02x%02x", mac[3], mac[4], mac[5]);
    snprintf(s_ble_name, sizeof(s_ble_name),
             BLE_NAME_PREFIX "-%02X%02X%02X", mac[3], mac[4], mac[5]);
    snprintf(s_mac, sizeof(s_mac), "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(s_device_id, sizeof(s_device_id), "hatch-link:%s", s_mac);
    ESP_LOGI(TAG, "node_id=%s ble_name=%s", s_node_id, s_ble_name);

    /* SD-imported maker token (fallback only; see identity_sdk_token).
     * config_store_init() and the boot SD import run before this. */
    s_imported_sdk_token[0] = '\0';
    char stored[SDK_TOKEN_BUF_SIZE] = {0};
    if (config_get_str(SDK_TOKEN_CONFIG_KEY, stored, sizeof(stored))) {
        char parsed[SDK_TOKEN_BUF_SIZE] = {0};
        if (sdk_token_parse(stored, strlen(stored), parsed) ==
            SDK_TOKEN_IMPORT_OK) {
            memcpy(s_imported_sdk_token, parsed, strlen(parsed) + 1);
        } else {
            ESP_LOGW(TAG, "stored SD SDK token is invalid; ignoring it");
        }
        memset(parsed, 0, sizeof(parsed));
    }
    memset(stored, 0, sizeof(stored));
}

const char *identity_node_id(void) { return s_node_id; }
const char *identity_ble_name(void) { return s_ble_name; }
const char *identity_mac(void) { return s_mac; }
const char *identity_device_id(void) { return s_device_id; }
const char *identity_sdk_token(void) {
    /* Burned-in wins (the owner's call): the SD-imported token is only the
     * fallback for tokenless builds like the group firmware. */
    if (CONFIG_GADGET_SDK_TOKEN[0]) return CONFIG_GADGET_SDK_TOKEN;
    if (s_imported_sdk_token[0]) return s_imported_sdk_token;
    return NULL;
}

identity_sdk_token_source_t identity_sdk_token_source(void) {
    if (CONFIG_GADGET_SDK_TOKEN[0]) return IDENTITY_SDK_TOKEN_BUILT_IN;
    if (s_imported_sdk_token[0]) return IDENTITY_SDK_TOKEN_SD_CARD;
    return IDENTITY_SDK_TOKEN_NONE;
}

static void last4_of(const char *token, char last4[5]) {
    last4[0] = '\0';
    if (!token) return;
    size_t len = strlen(token);
    if (len < 4) return;
    memcpy(last4, token + len - 4, 4);
    last4[4] = '\0';
}

bool identity_sdk_token_imported_stored(char last4[5]) {
    last4_of(s_imported_sdk_token[0] ? s_imported_sdk_token : NULL, last4);
    return s_imported_sdk_token[0] != '\0';
}

void identity_sdk_token_active_last4(char last4[5]) {
    last4_of(identity_sdk_token(), last4);
}

void identity_clear_imported_sdk_token(void) {
    memset(s_imported_sdk_token, 0, sizeof(s_imported_sdk_token));
}

bool identity_set_imported_sdk_token(const char *token) {
    if (!token) return false;
    char parsed[SDK_TOKEN_BUF_SIZE] = {0};
    bool ok = sdk_token_parse(token, strlen(token), parsed) ==
              SDK_TOKEN_IMPORT_OK;
    if (ok) {
        memset(s_imported_sdk_token, 0, sizeof(s_imported_sdk_token));
        memcpy(s_imported_sdk_token, parsed, strlen(parsed) + 1);
    }
    memset(parsed, 0, sizeof(parsed));
    return ok;
}
