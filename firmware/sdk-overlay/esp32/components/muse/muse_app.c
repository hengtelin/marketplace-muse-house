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

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "muse_audio.h"
#include "muse_battery.h"
#include "muse_board.h"
#include "muse_ble.h"
#include "muse_chat.h"
#include "muse_input.h"
#include "muse_settings.h"
#include "muse_state.h"
#include "muse_ui.h"
#include "muse_voice.h"
#include "muse_wifi.h"

static const char *TAG = "muse";

/* Applies saved settings to hardware; runs in whichever task changed them. */
static void on_setting(muse_setting_t what)
{
    switch (what) {
    case MUSE_SETTING_VOLUME:
        muse_audio_set_volume(muse_settings_volume());
        break;
    case MUSE_SETTING_MIC_GAIN:
        muse_audio_set_mic_gain(muse_settings_mic_gain());
        break;
    case MUSE_SETTING_WIFI:
        muse_wifi_apply();
        break;
    case MUSE_SETTING_BLE:
        muse_ble_apply();
        break;
    case MUSE_SETTING_HATCH:
        muse_hatch_config_changed();
        break;
    default:
        break;   /* brightness, sleep and the speaker are polled where they're used */
    }
}

const muse_board_t *muse_board;

/* Boot heap budget, stage by stage: internal RAM is the scarce pool
 * (Wi-Fi/BLE/LVGL task stacks, I2S DMA), so log free + largest block at
 * each init stage to see who takes it and whether fragmentation bites. */
static void heap_stage(const char *stage)
{
    ESP_LOGI(TAG, "heap %-12s internal %u (largest %u), dma %u (largest %u), psram %u",
             stage,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void muse_app_run(const muse_board_t *board)
{
    muse_board = board;
    ESP_LOGI(TAG, "board: %s", board->name);
    heap_stage("start");
    ESP_ERROR_CHECK(board->init());
    ESP_ERROR_CHECK(muse_settings_init());
    muse_settings_set_listener(on_setting);
    muse_state_init();
    muse_battery_init();
    heap_stage("board+cfg");
    /* Display first, audio second, full UI build third (Step 0d).
     * Step 0c put audio before ALL of muse_ui_start() to claim its
     * DMA-capable internal RAM before the UI build + 1.4 s delay let
     * Wi-Fi/BLE/LVGL fragment the heap (Step 0b ESP_ERR_NO_MEM), but
     * that made any audio-init hang/crash -- or a display alloc
     * failing after audio took its DMA -- a black screen with no
     * evidence: backlight duty stays 0 until the first frame tick.
     * So: panel + backlight + splash first (visible boot status),
     * then audio (still before the heavy tile/settings/radio/SD UI
     * build and before wifi/ble apply, so its DMA claim still beats
     * the fragmentation), then the UI build. A display failure is
     * logged, not ESP_ERROR_CHECK-aborted into a reboot loop. */
    ESP_LOGI(TAG, "boot stage: display");
    bool display_ok = muse_ui_display_start() == ESP_OK;
    if (!display_ok) {
        ESP_LOGE(TAG, "display start failed; continuing without screen");
    }
    heap_stage("display");
    ESP_LOGI(TAG, "boot stage: audio");
    muse_ui_boot_status("Starting audio...");
    if (muse_audio_init(muse_settings_volume(), muse_settings_mic_gain()) != ESP_OK) {
        ESP_LOGE(TAG, "early audio init failed (%s); voice start will retry",
                 muse_audio_unavailable_reason());
        muse_ui_boot_status("Audio unavailable; continuing...");
    }
    heap_stage("audio");
    ESP_LOGI(TAG, "boot stage: ui build");
    muse_state_set_caption("WAKING UP...");
    if (display_ok && muse_ui_build() != ESP_OK) {
        ESP_LOGE(TAG, "UI build failed; splash stays up");
    }
    heap_stage("ui");

    QueueHandle_t q = xQueueCreate(16, sizeof(muse_input_event_t));
    ESP_ERROR_CHECK(muse_input_start(q));

    /* Let the boot animation (flame ignites, eyes open) play out. */
    vTaskDelay(pdMS_TO_TICKS(1400));
    if (muse_voice_start(q) != ESP_OK) {
        ESP_LOGE(TAG, "voice pipeline unavailable");
        muse_state_set_mode(MUSE_MODE_IDLE);
        if (!muse_audio_available()) {
            muse_state_set_caption("Audio unavailable: %s",
                                   muse_audio_unavailable_reason());
        }
    } else {
        muse_state_set_mode(MUSE_MODE_IDLE);
        if (muse_audio_available()) {
            muse_state_set_caption("%s", "");   /* the button icons say how to talk */
        } else {
            muse_state_set_caption("Audio unavailable: %s",
                                   muse_audio_unavailable_reason());
        }
    }

    heap_stage("voice");
    muse_hatch_start();
    /* Home Link owns the radios; these just hand it the saved settings. */
    muse_wifi_apply();
    muse_ble_apply();
    ESP_LOGI(TAG, "ready: free heap %u internal, %u psram",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
