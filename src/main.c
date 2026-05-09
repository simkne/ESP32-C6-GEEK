/**
 * @file main.c
 *
 * Three full-screen pages (LVGL objects), switched with the onboard button:
 *   0 — Clock (SNTP) + home icon + Wi-Fi / RSSI + device hostname
 *   1 — I2C sensor checker (BME280 / BMP / BH1750; extend in i2c_sensor_hub.c)
 *   2 — Short help (button map)
 *
 * Button (vendor `04_button` pattern, GPIO9): short = next screen, double = refresh I2C report,
 * long-press start = jump home (screen 0).
 */

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_button.h"
#include "i2c_sensor_hub.h"
#include "lcd_st7789.h"
#include "LVGL_Driver.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "wifi_station.h"

LV_IMG_DECLARE(home_nebula_img);

static const char *TAG = "main";

#define WIFI_CONNECT_TIMEOUT_MS (60000U)
#define HOME_UI_REFRESH_MS      (1000U)
#define HEARTBEAT_LOG_MS        (30000U)

#define SCREEN_COUNT 3U

static unsigned s_screen_idx;
static lv_obj_t *s_layers[SCREEN_COUNT];
static lv_obj_t *s_home_time;
static lv_obj_t *s_home_date;
static lv_obj_t *s_home_icon;
static lv_obj_t *s_home_wifi;
static lv_obj_t *s_home_devname;
/** Scroll area for I2C text: cleared on each refresh so the small panel does not keep old pixels. */
static lv_obj_t *s_i2c_area;
static lv_obj_t *s_i2c_body;
static char s_i2c_report[640];

static void layer_style_screen(lv_obj_t *layer)
{
    lv_obj_set_style_pad_all(layer, 0, 0);
    lv_obj_set_style_border_width(layer, 0, 0);
    lv_obj_set_style_radius(layer, 0, 0);
    lv_obj_set_style_bg_color(layer, lv_color_hex(0xD8DADE), 0);
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
}

static void style_text_body(lv_obj_t *lbl)
{
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x1a1a22), 0);
}

static void style_card(lv_obj_t *o)
{
    lv_obj_set_style_bg_color(o, lv_color_hex(0xF6F6FA), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(0xB8BCC8), 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_radius(o, 10, 0);
    lv_obj_set_style_pad_hor(o, 6, 0);
    lv_obj_set_style_pad_ver(o, 6, 0);
}

static const char *month_de(int mon0_11)
{
    static const char *const m[] = {"Jan", "Feb", "Mar", "Apr", "Mai", "Jun",
                                    "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"};
    if (mon0_11 < 0 || mon0_11 > 11) {
        return "?";
    }
    return m[mon0_11];
}

/** SNTP sets time; before that `time()` is tiny. */
static bool wall_clock_ready(void)
{
    return (time(NULL) > (time_t)1577836800); /* 2020-01-01 */
}

static void home_clock_labels_update(void)
{
    if (s_home_time == NULL || s_home_date == NULL) {
        return;
    }
    if (!wall_clock_ready()) {
        lv_label_set_text(s_home_time, "--:--");
        lv_label_set_text(s_home_date, "…");
        return;
    }
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    lv_label_set_text_fmt(s_home_time, "%02d:%02d", tm.tm_hour, tm.tm_min);
    lv_label_set_text_fmt(s_home_date, "%d. %s", tm.tm_mday, month_de(tm.tm_mon));
}

static void home_wifi_row_update(void)
{
    if (s_home_wifi == NULL || s_home_devname == NULL) {
        return;
    }
    char dev[48];
    (void)wifi_station_get_sta_hostname(dev, sizeof dev);
    lv_label_set_text(s_home_devname, (dev[0] != '\0') ? dev : "…");

    if (wifi_station_has_ip()) {
        int8_t rssi = 0;
        if (wifi_station_get_rssi(&rssi) == ESP_OK) {
            lv_label_set_text_fmt(s_home_wifi, "Wi-Fi: %d dBm", (int)rssi);
        } else {
            lv_label_set_text(s_home_wifi, "Wi-Fi: ON");
        }
    } else {
        lv_label_set_text(s_home_wifi, "Wi-Fi: OFF");
    }
}

static void home_screen_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (s_screen_idx != 0U) {
        return;
    }
    if (!lvgl_port_lock(0)) {
        return;
    }
    home_clock_labels_update();
    home_wifi_row_update();
    lvgl_port_unlock();
}

/**
 * Rebuild I2C screen text. Caller must already hold `lvgl_port_lock` (same as button callback).
 */
static void i2c_report_refresh(void)
{
    i2c_sensor_hub_fill_report(s_i2c_report, sizeof(s_i2c_report));
    if (s_i2c_area != NULL) {
        lv_obj_clean(s_i2c_area);
        s_i2c_body = lv_label_create(s_i2c_area);
        lv_label_set_long_mode(s_i2c_body, LV_LABEL_LONG_WRAP);
        lv_coord_t cw = lv_obj_get_content_width(s_i2c_area);
        if (cw < 20) {
            cw = EXAMPLE_LCD_H_RES - 12;
        }
        lv_obj_set_width(s_i2c_body, cw);
        lv_obj_set_height(s_i2c_body, LV_SIZE_CONTENT);
        lv_label_set_text(s_i2c_body, s_i2c_report);
        lv_obj_align(s_i2c_body, LV_ALIGN_TOP_LEFT, 0, 0);
        style_text_body(s_i2c_body);
        lv_obj_scroll_to_y(s_i2c_area, 0, LV_ANIM_OFF);
        lv_obj_update_layout(s_i2c_area);
    } else if (s_i2c_body != NULL) {
        lv_label_set_text(s_i2c_body, s_i2c_report);
    }
}

/** Show one layer; call with LVGL lock held. */
static void layers_apply_visible(void)
{
    for (unsigned i = 0; i < SCREEN_COUNT; i++) {
        if (i == s_screen_idx) {
            lv_obj_clear_flag(s_layers[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_layers[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void on_board_button(int kind)
{
    if (!lvgl_port_lock(0)) {
        return;
    }

    if (kind == 0) {
        s_screen_idx = (s_screen_idx + 1U) % SCREEN_COUNT;
        layers_apply_visible();
        if (s_screen_idx == 1U) {
            i2c_report_refresh();
        }
    } else if (kind == 2) {
        s_screen_idx = 0U;
        layers_apply_visible();
    } else if (kind == 1) {
        if (s_screen_idx == 1U) {
            i2c_report_refresh();
        }
    }

    lvgl_port_unlock();
}

/** Build three stacked full-screen panels (only one visible). */
static void ui_build_three_screens(lv_obj_t *root)
{
    for (unsigned i = 0; i < SCREEN_COUNT; i++) {
        s_layers[i] = lv_obj_create(root);
        lv_obj_set_size(s_layers[i], EXAMPLE_LCD_H_RES, EXAMPLE_LCD_V_RES);
        lv_obj_set_pos(s_layers[i], 0, 0);
        lv_obj_add_flag(s_layers[i], LV_OBJ_FLAG_HIDDEN);
        layer_style_screen(s_layers[i]);
    }
    lv_obj_clear_flag(s_layers[0], LV_OBJ_FLAG_HIDDEN);

    /* --- Screen 0: home --- */
    lv_obj_t *h = s_layers[0];

    s_home_time = lv_label_create(h);
    lv_obj_set_style_text_font(s_home_time, &lv_font_montserrat_26, 0);
    lv_obj_set_style_text_align(s_home_time, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_home_time, "--:--");
    lv_obj_set_width(s_home_time, EXAMPLE_LCD_H_RES - 8);
    lv_label_set_long_mode(s_home_time, LV_LABEL_LONG_CLIP);
    lv_obj_align(s_home_time, LV_ALIGN_TOP_MID, 0, 10);
    style_text_body(s_home_time);

    s_home_date = lv_label_create(h);
    lv_obj_set_style_text_font(s_home_date, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_align(s_home_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_home_date, "…");
    lv_obj_set_width(s_home_date, EXAMPLE_LCD_H_RES - 8);
    lv_label_set_long_mode(s_home_date, LV_LABEL_LONG_CLIP);
    lv_obj_align_to(s_home_date, s_home_time, LV_ALIGN_OUT_BOTTOM_MID, 0, 4);
    style_text_body(s_home_date);

    s_home_icon = lv_img_create(h);
    lv_img_set_src(s_home_icon, &home_nebula_img);
    lv_obj_align_to(s_home_icon, s_home_date, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

    s_home_devname = lv_label_create(h);
    lv_label_set_text(s_home_devname, "…");
    lv_obj_set_style_text_align(s_home_devname, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_home_devname, EXAMPLE_LCD_H_RES - 8);
    lv_label_set_long_mode(s_home_devname, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_home_devname, LV_ALIGN_BOTTOM_MID, 0, -4);
    style_text_body(s_home_devname);

    s_home_wifi = lv_label_create(h);
    lv_obj_set_style_text_align(s_home_wifi, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_home_wifi, "Wi-Fi: …");
    lv_obj_set_width(s_home_wifi, EXAMPLE_LCD_H_RES - 8);
    lv_label_set_long_mode(s_home_wifi, LV_LABEL_LONG_CLIP);
    lv_obj_align_to(s_home_wifi, s_home_devname, LV_ALIGN_OUT_TOP_MID, 0, -6);
    style_text_body(s_home_wifi);

    /* --- Screen 1: I2C --- */
    lv_obj_t *s1 = s_layers[1];
    lv_obj_t *t1 = lv_label_create(s1);
    lv_label_set_text(t1, "I2C sensors");
    lv_obj_set_width(t1, EXAMPLE_LCD_H_RES - 6);
    lv_obj_align(t1, LV_ALIGN_TOP_MID, 0, 2);
    style_text_body(t1);

    s_i2c_area = lv_obj_create(s1);
    lv_obj_set_size(s_i2c_area, EXAMPLE_LCD_H_RES - 4, EXAMPLE_LCD_V_RES - 52);
    lv_obj_align_to(s_i2c_area, t1, LV_ALIGN_OUT_BOTTOM_MID, 0, 2);
    lv_obj_set_style_border_width(s_i2c_area, 0, 0);
    lv_obj_set_style_pad_all(s_i2c_area, 2, 0);
    lv_obj_set_style_bg_color(s_i2c_area, lv_color_hex(0xFAFAFC), 0);
    lv_obj_set_style_bg_opa(s_i2c_area, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_i2c_area, 8, 0);
    lv_obj_add_flag(s_i2c_area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_i2c_area, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_i2c_area, LV_SCROLLBAR_MODE_AUTO);

    s_i2c_body = lv_label_create(s_i2c_area);
    lv_label_set_text(s_i2c_body, "tap / dbl to scan");
    lv_label_set_long_mode(s_i2c_body, LV_LABEL_LONG_WRAP);
    lv_coord_t cw = lv_obj_get_content_width(s_i2c_area);
    if (cw < 20) {
        cw = EXAMPLE_LCD_H_RES - 12;
    }
    lv_obj_set_width(s_i2c_body, cw);
    lv_obj_set_height(s_i2c_body, LV_SIZE_CONTENT);
    lv_obj_align(s_i2c_body, LV_ALIGN_TOP_LEFT, 0, 0);
    style_text_body(s_i2c_body);

    lv_obj_t *hint1 = lv_label_create(s1);
    lv_label_set_text(hint1, "dbl = re-scan");
    lv_obj_align(hint1, LV_ALIGN_BOTTOM_MID, 0, -2);
    style_text_body(hint1);

    /* --- Screen 2: help --- */
    lv_obj_t *s2 = s_layers[2];
    lv_obj_t *help_card = lv_obj_create(s2);
    style_card(help_card);
    lv_obj_set_width(help_card, EXAMPLE_LCD_H_RES - 8);
    lv_obj_set_height(help_card, LV_SIZE_CONTENT);
    lv_obj_align(help_card, LV_ALIGN_TOP_MID, 0, 6);

    lv_obj_t *t2 = lv_label_create(help_card);
    lv_label_set_text(t2, "Screens");
    lv_obj_align(t2, LV_ALIGN_TOP_MID, 0, 0);
    style_text_body(t2);

    lv_obj_t *b2 = lv_label_create(help_card);
    lv_label_set_text(b2,
                       "0 Status Wi-Fi\n"
                       "1 I2C checks\n"
                       "2 This help\n\n"
                       "Btn: short next\n"
                       "long home\ndbl refresh (scr1)");
    lv_obj_set_width(b2, EXAMPLE_LCD_H_RES - 20);
    lv_label_set_long_mode(b2, LV_LABEL_LONG_WRAP);
    lv_obj_align_to(b2, t2, LV_ALIGN_OUT_BOTTOM_MID, 0, 4);
    style_text_body(b2);
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP32-C6-GEEK multi-screen %s %s ===", __DATE__, __TIME__);

    ESP_ERROR_CHECK(i2c_sensor_hub_init());

    ESP_ERROR_CHECK(app_lcd_init());
    ESP_ERROR_CHECK(app_lvgl_init());

    if (!lvgl_port_lock(0)) {
        ESP_LOGE(TAG, "lvgl_port_lock failed");
        return;
    }

    s_screen_idx = 0U;
    ui_build_three_screens(lv_scr_act());
    board_button_init(on_board_button);

    if (lv_timer_create(home_screen_timer_cb, HOME_UI_REFRESH_MS, NULL) == NULL) {
        ESP_LOGE(TAG, "lv_timer_create failed");
    }

    lvgl_port_unlock();

    ESP_LOGI(TAG, "Wi-Fi STA...");
    wifi_sta_app_start();

    esp_err_t w = wifi_station_wait_for_ip(pdMS_TO_TICKS(WIFI_CONNECT_TIMEOUT_MS));

    if (!lvgl_port_lock(0)) {
        ESP_LOGE(TAG, "lvgl_port_lock failed (post-wifi)");
        return;
    }

    if (w == ESP_OK) {
        wifi_station_start_sntp();
        home_wifi_row_update();
        home_clock_labels_update();
    } else {
        ESP_LOGW(TAG, "DHCP timeout");
        home_wifi_row_update();
        home_clock_labels_update();
    }

    lvgl_port_unlock();

    ESP_LOGI(TAG, "setup done (RESET with monitor open for full log)");

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_LOG_MS));
        ESP_LOGI(TAG, "heartbeat screen=%u ms=%lu", s_screen_idx, (unsigned long)esp_log_timestamp());
    }
}
