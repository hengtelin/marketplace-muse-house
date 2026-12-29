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

/*
 * LCDWiki ES3C28P (generic 2.8" ESP32-S3 display board, sold as Hosyond and
 * as the "XiaoZhi AI" board): ESP32-S3R8 with 16 MB flash and 8 MB octal
 * PSRAM (N16R8), 240x320 ILI9341 SPI LCD, FT6336G capacitive touch, ES8311
 * codec with one mic and an FM8002E speaker amp, WS2812 LED (unused here;
 * status is on the screen), battery ADC, BOOT button. No other user button:
 * BOOT is push-to-talk and pairing confirmation, settings are on the touch
 * screen.
 *
 * Pin map and panel quirks follow the LCDWiki ES3C28P specification
 * (www.lcdwiki.com/res/ES3C28P/ES3C28P_ES2N28P_Specification_V1.0.pdf and
 * the ES3C28P MicroPython demo instructions) and
 * hugochf/esp32-radiko-player-pro docs/board-lcdwiki-ES3C28P.md, which
 * verified them on hardware; the arduino-audio-tools ESP32S3HosyondDisplay
 * header agrees. Hand-driven esp_lcd + ES8311 like the AIPI Lite board; no
 * vendor BSP exists for this board.
 *
 * Not yet verified on the owner's board (first flash): display/touch orientation
 * (the references' landscape mapping below), mic slot, and the battery
 * divider curve. If touch lands rotated, flip the tp_cfg flags; if colours
 * swap, the panel still wants the other rgb_ele_order.
 */
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "driver/usb_serial_jtag.h"
#if !CONFIG_MUSE_QEMU_SMOKE
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#endif
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_codec_dev_defaults.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_ft6x36.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "muse_audio.h"
#include "muse_board.h"
#include "muse_mem.h"

static const char *TAG = "board";

/* The UI draws landscape; the panel is natively 240x320 portrait. */
#define LCD_H_RES 320
#define LCD_V_RES 240
#define LCD_HOST SPI2_HOST
#define LCD_SCLK GPIO_NUM_12
#define LCD_MOSI GPIO_NUM_11
#define LCD_MISO GPIO_NUM_13
#define LCD_CS GPIO_NUM_10
#define LCD_DC GPIO_NUM_46   /* strapping pin; driven as an output after boot */
#define LCD_BL GPIO_NUM_45   /* strapping pin; active high */
#define DRAW_BUF_LINES 20

/* One I2C bus: the ES8311 (0x18) and the FT6336G (0x38) share it. */
#define I2C_SDA GPIO_NUM_16
#define I2C_SCL GPIO_NUM_15
#define TP_INT GPIO_NUM_17
#define TP_RST GPIO_NUM_18

#define I2S_MCLK GPIO_NUM_4
#define I2S_BCLK GPIO_NUM_5
#define I2S_WS GPIO_NUM_7
#define I2S_DIN GPIO_NUM_6    /* codec ADC out -> ESP in (the mic) */
#define I2S_DOUT GPIO_NUM_8   /* ESP out -> codec DAC in (the speaker) */
#define PA_EN GPIO_NUM_1      /* FM8002E enable, active low */

#define TALK_GPIO GPIO_NUM_0  /* BOOT */
#define BATT_ADC ADC_CHANNEL_8   /* GPIO9, through a x2 divider */

static i2c_master_bus_handle_t s_i2c;
static esp_lcd_panel_handle_t s_panel;
static muse_gpio_button_t s_talk;
#if !CONFIG_MUSE_QEMU_SMOKE
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
#endif

static esp_err_t init(void)
{
    const i2c_master_bus_config_t i2c_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c_cfg, &s_i2c), TAG, "i2c");
    ESP_RETURN_ON_ERROR(muse_gpio_button_init(&s_talk, TALK_GPIO), TAG, "talk button");
    /* BOOT is held to enter download mode; don't count that as a press. */
    s_talk.pressed = gpio_get_level(TALK_GPIO) == 0;

#if !CONFIG_MUSE_QEMU_SMOKE
    const adc_oneshot_unit_init_cfg_t adc_cfg = { .unit_id = ADC_UNIT_1 };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&adc_cfg, &s_adc), TAG, "adc");
    const adc_oneshot_chan_cfg_t ch_cfg = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc, BATT_ADC, &ch_cfg), TAG, "adc channel");
    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .chan = BATT_ADC,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) != ESP_OK) {
        ESP_LOGW(TAG, "no ADC calibration: battery level disabled");
    }
#endif
    return ESP_OK;
}

/* fix3 test aid: process_coordinates runs before the driver's
 * mirror/swap adjustment, so this logs the controller's raw point. */
static void touch_log_raw(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y,
                          uint16_t *strength, uint8_t *point_num,
                          uint8_t max_point_num)
{
    (void)tp; (void)strength; (void)max_point_num;
    if (point_num && *point_num > 0) {
        ESP_LOGI(TAG, "touch raw x=%u y=%u", (unsigned)x[0], (unsigned)y[0]);
    }
}

static lv_display_t *display_start(lv_indev_t **touch)
{
    const ledc_timer_config_t bl_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 20000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t bl_ch = {
        .gpio_num = LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
    };
    if (ledc_timer_config(&bl_timer) != ESP_OK || ledc_channel_config(&bl_ch) != ESP_OK) {
        ESP_LOGE(TAG, "display: backlight LEDC config failed");
        return NULL;
    }

    const spi_bus_config_t bus = {
        .sclk_io_num = LCD_SCLK,
        .mosi_io_num = LCD_MOSI,
        .miso_io_num = LCD_MISO,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = LCD_H_RES * DRAW_BUF_LINES * 2,
    };
    if (spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
        ESP_LOGE(TAG, "display: SPI bus init failed (DMA channel/heap?)");
        return NULL;
    }
    esp_lcd_panel_io_handle_t io;
    const esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = LCD_CS,
        .dc_gpio_num = LCD_DC,
        .spi_mode = 0,
        .pclk_hz = 40 * 1000 * 1000,
        .trans_queue_depth = 10,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    if (esp_lcd_new_panel_io_spi(LCD_HOST, &io_cfg, &io) != ESP_OK) {
        ESP_LOGE(TAG, "display: panel IO alloc failed");
        return NULL;
    }
    /* RST is tied to the board's EN line, so the driver gets no reset pin:
     * a software reset in esp_lcd_panel_reset() stands in. */
    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = GPIO_NUM_NC,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    if (esp_lcd_new_panel_ili9341(io, &panel_cfg, &s_panel) != ESP_OK) {
        ESP_LOGE(TAG, "display: ILI9341 panel alloc failed");
        return NULL;
    }
    esp_lcd_panel_reset(s_panel);
    esp_lcd_panel_init(s_panel);
    /* The references require colour inversion on and swap_xy for
     * 320x240 landscape. The panel is mounted upside-down, which the
     * original mapping cancelled with both mirrors on; the owner asked to
     * rotate the whole UI 180 degrees (2026-10-10), so both mirrors are
     * now off — the picture flips on both axes versus the fix3 build. */
    esp_lcd_panel_invert_color(s_panel, true);
    esp_lcd_panel_swap_xy(s_panel, true);
    esp_lcd_panel_mirror(s_panel, false, false);
    esp_lcd_panel_disp_on_off(s_panel, true);

    esp_lv_adapter_config_t adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    adapter_cfg.task_core_id = MUSE_UI_CORE;
    adapter_cfg.task_priority = MUSE_UI_PRIORITY;
    adapter_cfg.stack_in_psram = true;   /* Step 0d: LVGL task stack 8 KB internal -> PSRAM (adapter falls back to internal) */
    if (esp_lv_adapter_init(&adapter_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "display: LVGL adapter init failed (task stack heap?)");
        return NULL;
    }
    const esp_lv_adapter_display_config_t disp_cfg = {
        .panel = s_panel,
        .panel_io = io,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = ESP_LV_ADAPTER_ROTATE_0,
            .hor_res = LCD_H_RES,
            .ver_res = LCD_V_RES,
            .buffer_height = DRAW_BUF_LINES,
            .use_psram = true,
            .require_double_buffer = true,
        },
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
    };
    lv_display_t *disp = esp_lv_adapter_register_display(&disp_cfg);
    if (!disp) {
        ESP_LOGE(TAG, "display: LVGL display register failed (draw buffers)");
        return NULL;
    }
    /* BGR above pairs with byte-swapped RGB565, per the references; only
     * one of the two swaps red and blue. */
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565_SWAPPED);

    /* The FT6336G needs a long settle after reset before its registers
     * read back valid IDs: with the touch driver's own reset (10 ms low,
     * 10 ms high) every register read 0x00 and it rejected vendor ID 0x00
     * (seen on hardware 2026-10-07, fix1 build). Pulse RST here, wait
     * 300 ms, and pass NC below so the driver skips its short reset. */
    const gpio_config_t tp_rst_cfg = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = BIT64(TP_RST),
    };
    if (gpio_config(&tp_rst_cfg) == ESP_OK) {
        gpio_set_level(TP_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(20));
        gpio_set_level(TP_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    /* Probe both devices on the shared bus so a dead bus shows in the log
     * directly instead of masquerading as a touch fault. */
    ESP_LOGI(TAG, "i2c probe: touch 0x38 %s, codec 0x18 %s",
             i2c_master_probe(s_i2c, 0x38, 100) == ESP_OK ? "ACK" : "no ACK",
             i2c_master_probe(s_i2c, 0x18, 100) == ESP_OK ? "ACK" : "no ACK");

    esp_lcd_panel_io_handle_t tp_io;
    /* The FT6x36 macro leaves scl_speed_hz at 0, which IDF 6's i2c master
     * rejects ("invalid scl frequency"); set it like the Watcher board does. */
    esp_lcd_panel_io_i2c_config_t tp_io_cfg = ESP_LCD_TOUCH_IO_I2C_FT6x36_CONFIG();
    tp_io_cfg.scl_speed_hz = 400000;
    if (esp_lcd_new_panel_io_i2c(s_i2c, &tp_io_cfg, &tp_io) != ESP_OK) {
        ESP_LOGE(TAG, "display: touch panel IO alloc failed");
        return NULL;
    }
    /* Native touch is 240x320 portrait. esp_lcd_touch applies the
     * mirrors BEFORE swap_xy (mirror_x on raw x with x_max, mirror_y on
     * raw y with y_max, then swap), despite its header wording. The fix3
     * mapping was x = 319 - raw_y, y = raw_x (swap_xy plus mirror_y).
     * The display is now rotated 180 degrees (both panel mirrors off,
     * above), so touch rotates with it: x = raw_y, y = 239 - raw_x,
     * which is swap_xy plus mirror_x. The raw point is still logged in
     * process_coordinates (called pre-adjustment) so one serial capture
     * settles the transform if this is wrong. */
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = 239,
        .y_max = 319,
        .rst_gpio_num = GPIO_NUM_NC,   /* reset pulsed above, with settle */
        .int_gpio_num = TP_INT,
        .flags = { .swap_xy = 1, .mirror_x = 1, .mirror_y = 0 },
        .process_coordinates = touch_log_raw,
    };
    esp_lcd_touch_handle_t tp = NULL;
    for (int attempt = 1; attempt <= 3 && !tp; attempt++) {
        if (esp_lcd_touch_new_i2c_ft6x36(tp_io, &tp_cfg, &tp) != ESP_OK) {
            tp = NULL;
            ESP_LOGW(TAG, "touch init attempt %d failed", attempt);
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }
    if (tp) {
        /* the owner: the cfscn driver hard-codes the touch threshold register
         * (0x80) to 128 and the point rate register (0x88) to 0x0E at
         * create time; with threshold 128, light taps were being missed
         * on hardware (seen 2026-10-14). Write saner values AFTER create
         * so ours win over the driver's, using the same tx_param register
         * write the driver itself uses: lower threshold (40) hears
         * lighter touches, faster point rate (20) catches shorter taps. */
        esp_lcd_panel_io_tx_param(tp_io, 0x80, (uint8_t[]){ 40 }, 1);
        esp_lcd_panel_io_tx_param(tp_io, 0x88, (uint8_t[]){ 20 }, 1);
        ESP_LOGI(TAG, "touch tuning: threshold 0x80=40, point rate 0x88=20");
    }
    *touch = NULL;
    if (tp) {
        const esp_lv_adapter_touch_config_t lv_tp_cfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, tp);
        *touch = esp_lv_adapter_register_touch(&lv_tp_cfg);
        if (!*touch) {
            ESP_LOGW(TAG, "touch present but LVGL registration failed");
        }
    } else {
        /* Touch must not take the whole gadget down with it: boot without
         * it (screen and audio still work, BOOT still confirms pairing)
         * rather than returning NULL and aborting muse_ui_start(). */
        ESP_LOGE(TAG, "touch unavailable; continuing without touch");
    }
    if (esp_lv_adapter_start() != ESP_OK) {
        ESP_LOGE(TAG, "display: LVGL adapter start failed");
        return NULL;
    }
    return disp;
}

static bool display_lock(int timeout_ms)
{
    return esp_lv_adapter_lock(timeout_ms) == ESP_OK;
}

static void set_brightness(int pct)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, pct * 1023 / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static void panel_sleep(bool sleep)
{
    esp_lcd_panel_disp_sleep(s_panel, sleep);   /* SLPIN/SLPOUT; GRAM is kept */
}

static void display_pause(bool pause)
{
    if (pause) {
        esp_lv_adapter_pause(-1);
    } else {
        esp_lv_adapter_resume();
    }
}

/* One ES8311 does both directions over a duplex I2S bus. Its amp enable is
 * active low, which the codec driver's pa_pin handling doesn't express, so
 * the pin is driven here and the driver gets no pa_pin.
 *
 * Init must clean up after itself and retry: this runs once at boot,
 * concurrently with Wi-Fi/BLE bring-up in the main task, so a transient
 * internal/DMA heap shortage or an I2C NACK from the codec used to leave
 * the gadget in a permanent ERROR state (seen 2026-12-09, wizardfix5
 * era, no SD card inserted). Worse, the old code leaked the claimed I2S
 * channel on any post-allocation failure, so even a retry could never
 * succeed. Every failure path below releases what it took, in reverse
 * order, and the wrapper retries a few times before giving up; the
 * caller degrades gracefully (face usable, no sound) if it still fails.
 *
 * The ES8311's I2C address is strap-dependent (CE pin): 0x18 is this
 * board's documented address, 0x19 is the other strap. The touch
 * controller shares the bus, so touch working proves the bus is alive
 * but says nothing about the codec. Probe both and use whichever ACKs,
 * logging it, so a board variant strapped the other way still gets
 * audio instead of a silent permanent failure. */
static esp_err_t audio_init_once(esp_codec_dev_handle_t *spk, esp_codec_dev_handle_t *mic)
{
    *spk = NULL;
    *mic = NULL;
    ESP_LOGI(TAG, "audio init: heap internal %u (largest %u), dma %u (largest %u), psram %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    ESP_LOGI(TAG, "audio init: stage codec probe");
    esp_err_t probe18 = i2c_master_probe(s_i2c, 0x18, 100);
    esp_err_t probe19 = probe18 == ESP_OK ? ESP_ERR_NOT_FOUND
                                          : i2c_master_probe(s_i2c, 0x19, 100);
    ESP_LOGI(TAG, "audio init: codec probe 0x18 %s, 0x19 %s",
             probe18 == ESP_OK ? "ACK" : esp_err_to_name(probe18),
             probe18 == ESP_OK ? "not probed"
                               : probe19 == ESP_OK ? "ACK" : esp_err_to_name(probe19));
    if (probe18 != ESP_OK && probe19 == ESP_OK) {
        ESP_LOGW(TAG, "audio init: ES8311 answers at 0x19, not the documented 0x18; using 0x19");
    }
    /* esp_codec_dev wants the 8-bit form (0x30 = 0x18 << 1). */
    uint8_t codec_addr = probe18 == ESP_OK ? ES8311_CODEC_DEFAULT_ADDR : 0x19 << 1;

    const gpio_config_t pa_cfg = {
        .pin_bit_mask = 1ULL << PA_EN,
        .mode = GPIO_MODE_OUTPUT,
    };
    esp_err_t err = gpio_config(&pa_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "audio init: amp pin: %s", esp_err_to_name(err));
        return err;
    }
    gpio_set_level(PA_EN, 0);   /* unmute */

    i2s_chan_handle_t tx = NULL, rx = NULL;
    bool tx_on = false, rx_on = false;
    const audio_codec_data_if_t *data_if = NULL;
    const audio_codec_ctrl_if_t *ctrl_if = NULL;
    const audio_codec_gpio_if_t *gpio_if = NULL;
    const audio_codec_if_t *codec = NULL;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;
    /* DMA buffers are internal/DMA-capable RAM, the scarce pool at boot:
     * the default 6 descriptors x 240 frames x 4 B is ~5.8 KB per
     * direction (~11.5 KB duplex). 4 descriptors still queue 960 frames
     * (60 ms at 16 kHz) per direction against 20 ms read/write chunks,
     * and save ~3.8 KB of DMA heap for Wi-Fi/BLE. */
    chan_cfg.dma_desc_num = 4;
    ESP_LOGI(TAG, "audio init: stage i2s channel");
    err = i2s_new_channel(&chan_cfg, &tx, &rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "audio init: i2s channel: %s", esp_err_to_name(err));
        goto fail;
    }
    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MUSE_AUDIO_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_MCLK,
            .bclk = I2S_BCLK,
            .ws = I2S_WS,
            .dout = I2S_DOUT,
            .din = I2S_DIN,
        },
    };
    err = i2s_channel_init_std_mode(tx, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "audio init: i2s tx: %s", esp_err_to_name(err));
        goto fail;
    }
    err = i2s_channel_init_std_mode(rx, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "audio init: i2s rx: %s", esp_err_to_name(err));
        goto fail;
    }
    ESP_LOGI(TAG, "audio init: stage i2s enable");
    err = i2s_channel_enable(tx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "audio init: i2s tx on: %s", esp_err_to_name(err));
        goto fail;
    }
    tx_on = true;
    err = i2s_channel_enable(rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "audio init: i2s rx on: %s", esp_err_to_name(err));
        goto fail;
    }
    rx_on = true;

    audio_codec_i2s_cfg_t i2s_cfg = { .port = I2S_NUM_0, .rx_handle = rx, .tx_handle = tx };
    data_if = audio_codec_new_i2s_data(&i2s_cfg);
    audio_codec_i2c_cfg_t i2c_cfg = { .port = I2C_NUM_0, .addr = codec_addr, .bus_handle = s_i2c };
    ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    gpio_if = audio_codec_new_gpio();
    if (!data_if || !ctrl_if || !gpio_if) {
        ESP_LOGE(TAG, "audio init: codec interfaces out of memory (data %p ctrl %p gpio %p)",
                 (const void *)data_if, (const void *)ctrl_if, (const void *)gpio_if);
        err = ESP_ERR_NO_MEM;
        goto fail;
    }

    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH,
        .pa_pin = GPIO_NUM_NC,   /* driven above: active low */
        .use_mclk = true,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
    };
    ESP_LOGI(TAG, "audio init: stage es8311 new (I2C)");
    codec = es8311_codec_new(&es_cfg);
    if (!codec) {
        ESP_LOGE(TAG, "audio init: ES8311 not responding at 0x%02x (probe 0x18 %s)",
                 codec_addr >> 1, probe18 == ESP_OK ? "ACK" : "no ACK");
        err = ESP_FAIL;
        goto fail;
    }

    esp_codec_dev_cfg_t out_cfg = { .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = codec, .data_if = data_if };
    esp_codec_dev_cfg_t in_cfg = { .dev_type = ESP_CODEC_DEV_TYPE_IN, .codec_if = codec, .data_if = data_if };
    *spk = esp_codec_dev_new(&out_cfg);
    *mic = esp_codec_dev_new(&in_cfg);
    if (!*spk || !*mic) {
        ESP_LOGE(TAG, "audio init: codec devices out of memory (spk %p mic %p)",
                 (void *)*spk, (void *)*mic);
        err = ESP_ERR_NO_MEM;
        goto fail;
    }
    return ESP_OK;

fail:
    /* Release everything, reverse order, so a retry starts clean. The
     * shared codec/data interfaces are deleted only after both devices
     * that reference them. */
    if (*mic) esp_codec_dev_delete(*mic);
    if (*spk) esp_codec_dev_delete(*spk);
    *spk = NULL;
    *mic = NULL;
    if (codec) audio_codec_delete_codec_if(codec);
    if (data_if) audio_codec_delete_data_if(data_if);
    if (ctrl_if) audio_codec_delete_ctrl_if(ctrl_if);
    if (gpio_if) audio_codec_delete_gpio_if(gpio_if);
    if (rx_on) i2s_channel_disable(rx);
    if (tx_on) i2s_channel_disable(tx);
    if (rx) i2s_del_channel(rx);
    if (tx) i2s_del_channel(tx);
    gpio_set_level(PA_EN, 1);   /* mute the amp while there is no codec */
    return err;
}

static esp_err_t audio_init(esp_codec_dev_handle_t *spk, esp_codec_dev_handle_t *mic)
{
    static const int retry_delay_ms[] = { 250, 750 };
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= 3; attempt++) {
        err = audio_init_once(spk, mic);
        if (err == ESP_OK) {
            if (attempt > 1) {
                ESP_LOGI(TAG, "audio init: succeeded on attempt %d", attempt);
            }
            return ESP_OK;
        }
        ESP_LOGW(TAG, "audio init: attempt %d/3 failed: %s", attempt, esp_err_to_name(err));
        if (attempt <= 2) {
            vTaskDelay(pdMS_TO_TICKS(retry_delay_ms[attempt - 1]));
        }
    }
    return err;
}

static unsigned poll_buttons(void)
{
    return muse_gpio_button_poll(&s_talk);
}

static void wait_buttons(int timeout_ms)
{
    muse_gpio_buttons_wait((muse_gpio_button_t *const[]){ &s_talk }, 1, timeout_ms);
}

/* Battery voltage through the x2 divider on GPIO9. The TP4054 charger's
 * status drives only an LED (no GPIO), so charging is inferred: on USB
 * with the battery below full. The rough Li-ion curve is the references'. */
static esp_err_t read_power(muse_power_t *out)
{
    out->battery_pct = -1;
    out->battery_mv = 0;
    out->usb = usb_serial_jtag_is_connected();
    out->charging = false;
#if CONFIG_MUSE_QEMU_SMOKE
    return ESP_ERR_NOT_SUPPORTED;  /* no ADC under QEMU */
#else
    ESP_RETURN_ON_FALSE(s_cali, ESP_ERR_INVALID_STATE, TAG, "no ADC calibration");
    int sum = 0;
    for (int i = 0; i < 8; i++) {
        int raw, mv;
        ESP_RETURN_ON_ERROR(adc_oneshot_read(s_adc, BATT_ADC, &raw), TAG, "adc read");
        ESP_RETURN_ON_ERROR(adc_cali_raw_to_voltage(s_cali, raw, &mv), TAG, "adc cali");
        sum += mv;
    }
    int v = sum / 8 * 2;
    out->battery_mv = v;
    int pct = v >= 4200 ? 100 : v <= 3000 ? 0 : (v - 3000) * 100 / 1200;
    out->battery_pct = pct;
    out->charging = out->usb && pct < 100;
    return ESP_OK;
#endif
}

static esp_err_t power_off(void)
{
    set_brightness(0);
    esp_lcd_panel_disp_on_off(s_panel, false);
    gpio_set_level(PA_EN, 1);   /* mute the amp */
    /* No power latch or PMU on this board: deep sleep until BOOT. On USB
     * the board stays powered; the button wakes it either way. */
    while (gpio_get_level(TALK_GPIO) == 0) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    esp_sleep_enable_ext0_wakeup(TALK_GPIO, 0);
    esp_deep_sleep_start();
    return ESP_FAIL;
}

static const muse_board_t s_board = {
    .name = "LCDWiki ES3C28P",
    .width = LCD_H_RES,
    .height = LCD_V_RES,
    .round = false,
    .touch = true,
    .diagonal_in = 2.8f,
    .talk_button = "boot",
    /* BOOT is on the top edge beside the USB-C; the screen is touch, so
     * there is no aux button and no aux hint. */
    .talk_hint = { LV_ALIGN_TOP_RIGHT, -8, 8 },
    .frame_ms = 40,
    .init = init,
    .display_start = display_start,
    .display_lock = display_lock,
    .display_unlock = esp_lv_adapter_unlock,
    .set_brightness = set_brightness,
    .panel_sleep = panel_sleep,
    .display_pause = display_pause,
    .audio_init = audio_init,
    .mic_slot = 0,              /* one mic, on the left slot */
    .poll_buttons = poll_buttons,
    .wait_buttons = wait_buttons,
    .read_power = read_power,
    .power_off = power_off,
};

/* Home Link's app_main starts Muse with this board (main/main.c). */
const muse_board_t *muse_board_get(void)
{
    return &s_board;
}
