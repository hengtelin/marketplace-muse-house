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
#include "qemu_smoke.h"

#include "config_store.h"
#include "identity.h"
#include "muse_glue.h"
#include "muse_link.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

static const char *TAG = "qemu_smoke";
static int s_ota_state;
static unsigned s_heap_free_k;
static unsigned s_heap_largest_k;

/* Poll wizard state from a PSRAM stack, exactly like the LVGL tick
 * did in beta.38: tick_wizard -> setup_wizard_state -> (then) NVS
 * marker read -> cache-disable assert -> reboot loop, but only when
 * the marker existed in NVS. The fixture flash images carry that
 * old data; if this path touches flash again, QEMU shows the assert
 * and the runner's one-boot check fails. */
static void smoke_poll_task(void *arg) {
    (void)arg;
    muse_setup_wizard_state_t st = {0};
    for (int i = 0; i < 20; i++) {
        muse_link_setup_wizard_state(&st);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    ESP_LOGI(TAG, "QEMU_SMOKE wizard setup_done=%d", st.setup_done);
    ESP_LOGI(TAG, "QEMU_SMOKE wizard token_found=%d", st.token_found);
    ESP_LOGI(TAG, "QEMU_SMOKE wizard paired=%d", st.paired);
    ESP_LOGI(TAG, "QEMU_SMOKE wizard wifi_saved=%d", st.wifi_saved);

    /* OTA state / safe mode / heap were read on the internal stack
     * in qemu_smoke_run: esp_ota_get_state_partition reads otadata
     * flash, which asserts from this PSRAM stack -- the first smoke
     * run proved the harness catches exactly that. */
    ESP_LOGI(TAG, "QEMU_SMOKE ota_state=%d", s_ota_state);
    ESP_LOGI(TAG, "QEMU_SMOKE heap int=%uK largest=%uK",
             s_heap_free_k, s_heap_largest_k);
    ESP_LOGI(TAG, "QEMU_SMOKE PASS");
    vTaskDelete(NULL);
}

void qemu_smoke_run(void) {
    config_store_init();
    identity_init();
    ESP_LOGI(TAG, "QEMU_SMOKE node=%s provisioned=%d setup_complete=%d",
             identity_node_id(), config_is_provisioned(),
             config_setup_complete());

    /* Glue start registers the wizard ops; its boot task is stubbed
     * under CONFIG_MUSE_QEMU_SMOKE to refresh the wizard RAM cache
     * and skip the display UI. The keeper stays blocked (BIT_LINK
     * is never set): no Wi-Fi/BLE in QEMU. */
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state = ESP_OTA_IMG_UNDEFINED;
    if (running) {
        esp_ota_get_state_partition(running, &ota_state);
    }
    s_ota_state = (int)ota_state;
    s_heap_free_k =
        (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
    s_heap_largest_k = (unsigned)(
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024);

    muse_glue_start();
    muse_glue_storage_ready();

    if (xTaskCreateWithCaps(smoke_poll_task, "smoke_poll", 8192, NULL,
                            5, NULL, MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGE(TAG, "QEMU_SMOKE FAIL poll task create");
    }
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
