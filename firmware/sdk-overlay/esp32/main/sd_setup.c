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

#include "esp_attr.h"
#include "esp_log.h"

#include "muse_sd_character.h"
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
#include <dirent.h>
#include <sys/stat.h>

#include "esp_heap_caps.h"

/* SD-loaded characters: scan /characters/ *.mchar inside this same
 * one mount, before app_run() signals storage-ready to the UI task,
 * so the registry is published before muse_settings_init() resolves
 * the saved selection and before the first render. Bounds: at most
 * 64 directory entries examined; candidates sorted byte-wise and
 * validated in order until 8 are loaded (cap after validation).
 * No card / no directory is normal and silent. Failures log a
 * sanitised filename + reason, record a RAM-only Settings note, and
 * boot continues. */
#define SD_CHAR_DIR_ENTRIES_MAX 64
#define SD_CHAR_NAME_MAX 64

static void sanitise_name(const char *in, char *out, size_t out_len)
{
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 1 < out_len; i++) {
        unsigned char c = (unsigned char)in[i];
        out[o++] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    }
    out[o] = '\0';
}

static bool has_mchar_ext(const char *name, size_t *stem_len)
{
    size_t n = strlen(name);
    if (n <= 6) return false;
    const char *ext = name + n - 6;
    const char *want = ".mchar";
    for (int i = 0; i < 6; i++) {
        char c = ext[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != want[i]) return false;
    }
    *stem_len = n - 6;
    return true;
}

static int cmp_names(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b); /* byte-wise */
}

static void scan_characters(const char *mount)
{
    char dirpath[64];
    snprintf(dirpath, sizeof(dirpath), "%s/characters", mount);
    DIR *dir = opendir(dirpath);
    if (!dir) return; /* no directory: silent */
    static char names[SD_CHAR_DIR_ENTRIES_MAX][SD_CHAR_NAME_MAX] EXT_RAM_BSS_ATTR;  /* 4,096 B internal -> PSRAM (Step 0d) */
    int ncand = 0, examined = 0;
    struct dirent *ent;
    while (examined < SD_CHAR_DIR_ENTRIES_MAX && (ent = readdir(dir)) != NULL) {
        examined++;
        const char *name = ent->d_name;
        if (name[0] == '.' ) continue; /* ., .., ._* AppleDouble, hidden */
        size_t stem_len;
        if (!has_mchar_ext(name, &stem_len)) continue;
        if (strlen(name) >= SD_CHAR_NAME_MAX) {
            char safe[SD_CHAR_NAME_MAX];
            sanitise_name(name, safe, sizeof(safe));
            ESP_LOGW(TAG, "character file skipped: %s: filename too long", safe);
            muse_sd_character_note_skipped(safe, NULL, "filename too long");
            continue;
        }
        char path[160];
        snprintf(path, sizeof(path), "%s/%s", dirpath, name);
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue; /* subdirs */
        memcpy(names[ncand], name, strlen(name) + 1);
        ncand++;
    }
    if (examined >= SD_CHAR_DIR_ENTRIES_MAX && readdir(dir) != NULL) {
        /* More entries than the examination bound: files beyond it
         * were never looked at, so a saved character there must be
         * reported could-not-load, not missing. */
        ESP_LOGW(TAG, "character folder has more than %d entries; rest not examined",
                 SD_CHAR_DIR_ENTRIES_MAX);
        muse_sd_character_note_scan_truncated();
    }
    closedir(dir);
    if (ncand == 0) return;
    qsort(names, ncand, SD_CHAR_NAME_MAX, cmp_names);

    uint8_t *file_buf = heap_caps_malloc(MCHAR_MAX_FILE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!file_buf) {
        ESP_LOGW(TAG, "character scan skipped: out of memory");
        /* Record each candidate stem, so a saved character among
         * them is reported could-not-load, not missing. */
        for (int i = 0; i < ncand; i++) {
            char safe[SD_CHAR_NAME_MAX], stem[SD_CHAR_NAME_MAX];
            sanitise_name(names[i], safe, sizeof(safe));
            size_t stem_len = strlen(names[i]) - 6;
            memcpy(stem, names[i], stem_len);
            stem[stem_len] = '\0';
            muse_sd_character_note_skipped(safe, stem, "out of memory");
        }
        return;
    }
    ESP_LOGI(TAG, "character scan: %d candidate(s), free PSRAM %u",
             ncand, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    int i = 0;
    for (; i < ncand && muse_sd_character_count() < MUSE_SD_CHARACTER_MAX; i++) {
        const char *name = names[i];
        char safe[SD_CHAR_NAME_MAX];
        sanitise_name(name, safe, sizeof(safe));
        size_t stem_len = strlen(name) - 6;
        char stem[SD_CHAR_NAME_MAX];
        memcpy(stem, name, stem_len);
        stem[stem_len] = '\0';
        char path[160];
        snprintf(path, sizeof(path), "%s/%s", dirpath, name);
        struct stat st;
        const char *reason = NULL;
        uint8_t *idx = NULL, *msk = NULL;
        mchar_character_t parsed;
        if (stat(path, &st) != 0) {
            reason = "cannot stat file";
        } else if (st.st_size == 0) {
            reason = "empty file";
        } else if (st.st_size < 0 || st.st_size > MCHAR_MAX_FILE) {
            reason = "file too large (64 KiB cap)";
        } else {
            FILE *f = fopen(path, "rb");
            if (!f) {
                reason = "cannot open file";
            } else {
                size_t got = fread(file_buf, 1, (size_t)st.st_size, f);
                fclose(f);
                if (got != (size_t)st.st_size) {
                    reason = "short read";
                } else {
                    /* Peek rest dims to size decoded buffers exactly;
                     * the parser re-validates everything. */
                    size_t pixels = MCHAR_MAX_PIXELS;
                    if (got >= MCHAR_HEADER_LEN) {
                        unsigned w = file_buf[22] | (file_buf[23] << 8);
                        unsigned h = file_buf[24] | (file_buf[25] << 8);
                        if (w >= 16 && w <= 192 && h >= 16 && h <= 160 &&
                            (size_t)w * h <= MCHAR_MAX_PIXELS) {
                            pixels = (size_t)w * h;
                        }
                    }
                    idx = heap_caps_malloc(pixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                    msk = heap_caps_malloc(pixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                    if (!idx || !msk) {
                        reason = "out of memory";
                    } else {
                        mchar_err_t err = mchar_parse(file_buf, got, idx, pixels,
                                                      msk, pixels, &parsed);
                        if (err != MCHAR_OK) {
                            reason = mchar_err_str(err);
                        } else if (strcmp(stem, parsed.id) != 0) {
                            reason = "filename does not match character id";
                        } else if (!muse_sd_character_add(&parsed, idx, msk, &reason)) {
                            /* reason set by registry (no-cycle, reserved,
                             * duplicate, limit) */
                        } else {
                            idx = msk = NULL; /* registry owns them now */
                            /* Duplicate display names are allowed; note it. */
                            for (int j = 0; j < muse_sd_character_count() - 1; j++) {
                                if (strcmp(muse_sd_character_display_name(j),
                                           parsed.display_name) == 0) {
                                    ESP_LOGI(TAG, "character %s shares display name '%s'",
                                             safe, parsed.display_name);
                                }
                            }
                            ESP_LOGI(TAG, "SD character loaded: %s (%s) slot %d",
                                     parsed.display_name, parsed.id,
                                     MUSE_SD_CHARACTER_SLOT_BASE +
                                         muse_sd_character_count() - 1);
                        }
                    }
                }
            }
        }
        if (reason) {
            ESP_LOGW(TAG, "character file skipped: %s: %s", safe, reason);
            muse_sd_character_note_skipped(safe, stem, reason);
            free(idx);
            free(msk);
            if (strcmp(reason, "out of memory") == 0) {
                /* Partial registry is allowed; later files are smaller
                 * or larger unpredictably, so keep trying in order. */
                continue;
            }
        }
    }
    /* Cap reached with candidates unexamined: note each stem so a
     * saved character among them reads could-not-load (limit),
     * not missing. */
    for (; i < ncand; i++) {
        char safe[SD_CHAR_NAME_MAX], stem[SD_CHAR_NAME_MAX];
        sanitise_name(names[i], safe, sizeof(safe));
        size_t stem_len = strlen(names[i]) - 6;
        memcpy(stem, names[i], stem_len);
        stem[stem_len] = '\0';
        ESP_LOGW(TAG, "character file skipped: %s: character limit reached (8 loaded)", safe);
        muse_sd_character_note_skipped(safe, stem,
                                       "character limit reached (8 loaded)");
    }
    free(file_buf);
    ESP_LOGI(TAG, "SD characters: %d loaded, %d skipped, free PSRAM %u",
             muse_sd_character_count(), muse_sd_character_skipped_count(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
#endif /* CONFIG_MUSE_BOARD_LCDWIKI_ES3C28P */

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
    scan_characters(SD_MOUNT);
    esp_vfs_fat_sdcard_unmount(SD_MOUNT, card);
}

#else

void sd_setup_import_from_sd(void) {}

#endif /* CONFIG_MUSE_BOARD_LCDWIKI_ES3C28P */
