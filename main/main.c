#include <string.h>

#include "board.h"
#include "captair.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "net.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "ui.h"

static const char *TAG = "main";

#define SCREEN_TIMEOUT_MS ((int64_t)CONFIG_CAPTAIR_SCREEN_TIMEOUT_MIN * 60 * 1000)

/* Last time the hood was running or showed an alarm (ms since boot). Written by poll_task. */
static volatile int64_t s_last_active_ms;

typedef struct {
    captair_setting_t which;
    int value;
} write_req_t;

static QueueHandle_t s_write_q;

/* Runs in the LVGL task: hand the request to poll_task, which owns the network. */
static void on_ui_write(captair_setting_t which, int value)
{
    write_req_t req = {.which = which, .value = value};
    if (xQueueSend(s_write_q, &req, 0) != pdTRUE) {
        ui_settings_write_result(which, false); /* LVGL lock is already held here */
    }
}

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static bool hood_needs_screen(const captair_status_t *s)
{
    if (strncmp(s->fan_state, "ON", 2) == 0 || s->overall == LED_GREEN) return true; /* running */
    for (int i = 0; i < ALARM_COUNT; i++) {
        if (s->alarm[i] == LED_RED) return true;                                     /* alarm */
    }
    return false;
}

/*
 * Backlight control against burn-in: the screen stays on while the hood runs or shows an alarm,
 * and for SCREEN_TIMEOUT_MS after that or after the last touch. A touch wakes a dark screen.
 */
static void screen_task(void *arg)
{
    bool on = true;
    while (true) {
        uint32_t idle_ms = UINT32_MAX;
        if (lvgl_port_lock(100)) {
            idle_ms = lv_display_get_inactive_time(NULL);
            lvgl_port_unlock();
        }
        bool want = (now_ms() - s_last_active_ms) < SCREEN_TIMEOUT_MS || idle_ms < SCREEN_TIMEOUT_MS;
        if (want != on) {
            on = want;
            ESP_LOGI(TAG, "screen %s", on ? "on" : "off");
            board_backlight_set(on ? 100 : 0);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

static void poll_task(void *arg)
{
    static captair_status_t status; /* large, keep it off the stack */
    char ip[20];
    int failures = 0;
    bool have_status = false;

    while (true) {
        bool link = net_link_up();
        bool reachable = false;

        if (link && net_has_ip()) {
            if (captair_fetch(CONFIG_CAPTAIR_HOST, &status)) {
                failures = 0;
                reachable = true;
                have_status = true;
                ESP_LOGI(TAG, "%s: Filtration=%d Ventilation=%d/%d U/min (%s) Luft=%d cm/s Gesamt=%d Alarme=%d%d%d%d%d%d%d%d Hist=%d",
                         status.device_name, status.solvent, status.fan_rpm, status.fan_setpoint, status.fan_state, status.air_velocity, status.overall,
                         status.alarm[0], status.alarm[1], status.alarm[2], status.alarm[3], status.alarm[4],
                         status.alarm[5], status.alarm[6], status.alarm[7], status.hist_count);
                if (hood_needs_screen(&status)) {
                    s_last_active_ms = now_ms();
                }
                if (lvgl_port_lock(1000)) {
                    ui_update(&status);
                    lvgl_port_unlock();
                }
            } else {
                failures++;
                /* Tolerate a single missed poll before flagging the connection. */
                reachable = failures < 2;
            }
        }

        net_get_ip(ip, sizeof(ip));
        if (lvgl_port_lock(1000)) {
            ui_set_connection(link, reachable, ip);
            lvgl_port_unlock();
        }
        /* Wait for the next poll, or handle a settings change right away. */
        write_req_t req;
        if (xQueueReceive(s_write_q, &req, pdMS_TO_TICKS(CONFIG_CAPTAIR_POLL_MS)) == pdTRUE) {
            bool ok = have_status && net_has_ip() &&
                      captair_write_setting(CONFIG_CAPTAIR_HOST, req.which, req.value, &status);
            if (lvgl_port_lock(1000)) {
                ui_settings_write_result(req.which, ok);
                lvgl_port_unlock();
            }
            vTaskDelay(pdMS_TO_TICKS(500)); /* give the device a moment before reading back */
        }
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    s_write_q = xQueueCreate(4, sizeof(write_req_t));
    ESP_ERROR_CHECK(board_display_init());
    if (lvgl_port_lock(0)) {
        ui_init(CONFIG_CAPTAIR_HOST);
        ui_set_write_handler(on_ui_write);
        lvgl_port_unlock();
    }

    s_last_active_ms = now_ms(); /* screen stays on for the timeout after power-up */
    xTaskCreate(screen_task, "screen", 4096, NULL, 3, NULL);

    net_init();
    ESP_LOGI(TAG, "polling http://%s/status.xml every %d ms", CONFIG_CAPTAIR_HOST, CONFIG_CAPTAIR_POLL_MS);
    xTaskCreatePinnedToCore(poll_task, "captair", 8192, NULL, 5, NULL, 0);
}
