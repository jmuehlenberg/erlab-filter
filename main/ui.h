#pragma once

#include <stdbool.h>
#include "captair.h"

/* Build all screens. Call once with the LVGL port lock held. */
void ui_init(const char *captair_host);

/* Show fresh data. Call with the LVGL port lock held. */
void ui_update(const captair_status_t *s);

/* Called (from the LVGL task) when the user confirmed a new setting value. */
typedef void (*ui_write_cb_t)(captair_setting_t which, int value);
void ui_set_write_handler(ui_write_cb_t cb);

/* Report whether sending a setting succeeded. Call with the LVGL port lock held. */
void ui_settings_write_result(captair_setting_t which, bool ok);

/* Show connection state: link_up = Ethernet cable/link, reachable = last fetch succeeded. */
void ui_set_connection(bool link_up, bool reachable, const char *own_ip);
