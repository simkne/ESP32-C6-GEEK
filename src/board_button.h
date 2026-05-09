/**
 * @file board_button.h
 *
 * Boot / user button on ESP32-C6-GEEK (same GPIO as Waveshare ESP-IDF `04_button` example).
 */

#pragma once

#include "driver/gpio.h"

/** Vendor `Button_Driver/button_driver.h` uses GPIO9 for `BOOT_BUTTON_NUM`. */
#define BOARD_BOOT_BUTTON_GPIO GPIO_NUM_9

/**
 * @param kind 0 = single click, 1 = double click, 2 = long-press start.
 * Called from the button library task; keep work short and use `lvgl_port_lock` for LVGL.
 */
typedef void (*board_button_user_cb_t)(int kind);

void board_button_init(board_button_user_cb_t cb);
