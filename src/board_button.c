/**
 * @file board_button.c
 *
 * Wraps Espressif `iot_button` (same stack as vendor `04_button` / `espressif/button`).
 */

#include "board_button.h"

#include "button_gpio.h"
#include "esp_check.h"
#include "iot_button.h"

static board_button_user_cb_t s_cb;
static button_handle_t s_btn;

static void event_cb(void *arg, void *data)
{
    (void)data;
    button_handle_t h = (button_handle_t)arg;
    if (s_cb == NULL) {
        return;
    }
    switch (iot_button_get_event(h)) {
        case BUTTON_SINGLE_CLICK:
            s_cb(0);
            break;
        case BUTTON_DOUBLE_CLICK:
            s_cb(1);
            break;
        case BUTTON_LONG_PRESS_START:
            s_cb(2);
            break;
        default:
            break;
    }
}

void board_button_init(board_button_user_cb_t cb)
{
    s_cb = cb;

    button_config_t btn_cfg = {0};
    button_gpio_config_t gpio_cfg = {
        .gpio_num = BOARD_BOOT_BUTTON_GPIO,
        .active_level = 0,
        .enable_power_save = true,
    };

    ESP_ERROR_CHECK(iot_button_new_gpio_device(&btn_cfg, &gpio_cfg, &s_btn));
    ESP_ERROR_CHECK(iot_button_register_cb(s_btn, BUTTON_SINGLE_CLICK, NULL, event_cb, NULL));
    ESP_ERROR_CHECK(iot_button_register_cb(s_btn, BUTTON_DOUBLE_CLICK, NULL, event_cb, NULL));
    ESP_ERROR_CHECK(iot_button_register_cb(s_btn, BUTTON_LONG_PRESS_START, NULL, event_cb, NULL));
}
