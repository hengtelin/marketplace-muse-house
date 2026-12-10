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

#include "sd_setup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"

#include "sdk_token.h"
#include "wifi_file.h"
#include "wifi_known.h"

static const char *TAG = "link.sd_setup";

/* Save as the first (preferred) network unless it already is, exactly.
 * The password is never logged. */
static wifi_file_store_result_t store_wifi(const char *ssid,
                                           const char *password, void *ctx) {
    (void)ctx;
    wifi_known_list_t *list = malloc(sizeof(*list));
    if (!list) return WIFI_FILE_STORE_ERROR;
    int n = wifi_known_load(list);
    bool unchanged = n > 0 && strcmp(list->nets[0].ssid, ssid) == 0 &&
                     strcmp(list->nets[0].password, password) == 0;
    wifi_known_wipe(list);
    free(list);
    if (unchanged) return WIFI_FILE_STORE_UNCHANGED;
    return wifi_known_remember(ssid, password, -1) ? WIFI_FILE_STORE_STORED
                                                    : WIFI_FILE_STORE_ERROR;
}

static void import_both(const char *mount) {
    char path[64];

    snprintf(path, sizeof(path), "%s/token.txt", mount);
    sdk_token_import_result_t token =
        sdk_token_import_file(path, sdk_token_store_in_nvs, NULL, NULL);
    if (token == SDK_TOKEN_IMPORT_OK) {
        ESP_LOGI(TAG, "SDK token imported from SD card");
    } else if (token == SDK_TOKEN_IMPORT_UNCHANGED) {
        ESP_LOGI(TAG, "SD card SDK token already stored");
    } else if (token != SDK_TOKEN_IMPORT_NOT_FOUND) {
        ESP_LOGW(TAG, "SD token import skipped: %s",
                 sdk_token_import_result_name(token));
    }

    snprintf(path, sizeof(path), "%s/wifi.txt", mount);
    wifi_file_import_result_t wifi =
        wifi_file_import_file(path, store_wifi, NULL);
    if (wifi == WIFI_FILE_IMPORT_OK) {
        ESP_LOGI(TAG, "Wi-Fi network imported from SD card");
    } else if (wifi == WIFI_FILE_IMPORT_UNCHANGED) {
        ESP_LOGI(TAG, "SD card Wi-Fi network already saved");
    } else if (wifi != WIFI_FILE_IMPORT_NOT_FOUND) {
        ESP_LOGW(TAG, "SD wifi import skipped: %s",
                 wifi_file_import_result_name(wifi));
    }
}

#if CONFIG_MUSE_BOARD_LCDWIKI_ES3C28P

#include "driver/sdmmc_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

/* ES3C28P/FNK0104B microSD slot (SDMMC, 4-bit). Keep in sync with
 * components/muse/muse_sdplay.c, which mounts the same card lazily for
 * music; this boot mount unmounts before that ever runs. */
#define SD_PIN_CLK 38
#define SD_PIN_CMD 40
#define SD_PIN_D0 39
#define SD_PIN_D1 41
#define SD_PIN_D2 48
#define SD_PIN_D3 47
#define SD_MOUNT "/sdcard"

void sd_setup_import_from_sd(void) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = SD_PIN_CLK;
    slot.cmd = SD_PIN_CMD;
    slot.d0 = SD_PIN_D0;
    slot.d1 = SD_PIN_D1;
    slot.d2 = SD_PIN_D2;
    slot.d3 = SD_PIN_D3;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    esp_vfs_fat_mount_config_t cfg = {
        .format_if_mount_failed = false,
        .max_files = 2,
        .allocation_unit_size = 16 * 1024,
    };
    sdmmc_card_t *card = NULL;
    esp_err_t err = esp_vfs_fat_sdmmc_mount(SD_MOUNT, &host, &slot, &cfg, &card);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "no SD card for setup import (%s)", esp_err_to_name(err));
        return;
    }
    import_both(SD_MOUNT);
    esp_vfs_fat_sdcard_unmount(SD_MOUNT, card);
}

#else

void sd_setup_import_from_sd(void) {}

#endif /* CONFIG_MUSE_BOARD_LCDWIKI_ES3C28P */
