#pragma once

#include "esp_err.h"

/* Bring up backlight, MIPI-DSI panel, touch and the LVGL port. */
esp_err_t board_display_init(void);

/* Backlight brightness 0..100 %. */
void board_backlight_set(int percent);
