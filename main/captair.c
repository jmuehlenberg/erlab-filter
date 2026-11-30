#include "captair.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_client.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "captair";

#define XML_BUF_SIZE (16 * 1024)

/* Copy the text of the first <tag>...</tag> into dst (trimmed). Returns false if not found. */
static bool xml_get(const char *xml, const char *tag, char *dst, size_t dst_len)
{
    char open[48], close[48];
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close, sizeof(close), "</%s>", tag);

    const char *start = strstr(xml, open);
    if (!start) {
        if (dst_len) dst[0] = '\0';
        return false;
    }
    start += strlen(open);
    const char *end = strstr(start, close);
    if (!end) {
        if (dst_len) dst[0] = '\0';
        return false;
    }
    while (start < end && (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')) start++;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) end--;

    size_t n = (size_t)(end - start);
    if (n >= dst_len) n = dst_len - 1;
    memcpy(dst, start, n);
    dst[n] = '\0';
    return true;
}

static int xml_get_int(const char *xml, const char *tag)
{
    char buf[16];
    if (!xml_get(xml, tag, buf, sizeof(buf))) return 0;
    return atoi(buf);
}

/* The device reports LED states as image paths, e.g. "images/Alarm-green.png". */
static captair_led_t xml_get_led(const char *xml, const char *tag)
{
    char buf[64];
    if (!xml_get(xml, tag, buf, sizeof(buf))) return LED_UNKNOWN;
    if (strstr(buf, "green")) return LED_GREEN;
    if (strstr(buf, "red")) return LED_RED;
    if (strstr(buf, "orange") || strstr(buf, "yellow")) return LED_ORANGE;
    return LED_UNKNOWN;
}

static void parse(const char *xml, captair_status_t *s)
{
    memset(s, 0, sizeof(*s));
    xml_get(xml, "DeviceName", s->device_name, sizeof(s->device_name));
    xml_get(xml, "sn", s->serial, sizeof(s->serial));
    xml_get(xml, "CPUVersion", s->firmware, sizeof(s->firmware));
    xml_get(xml, "dateFr", s->date, sizeof(s->date));
    xml_get(xml, "dateFiltre", s->filter_date, sizeof(s->filter_date));
    xml_get(xml, "dateCapteur", s->sensor_date, sizeof(s->sensor_date));
    xml_get(xml, "FType", s->filter_type, sizeof(s->filter_type));
    s->filter_type_value = xml_get_int(xml, "FTypeValue");
    xml_get(xml, "cell", s->cell, sizeof(s->cell));

    s->solvent = xml_get_int(xml, "SolventSg");
    s->fan_rpm = xml_get_int(xml, "Vmoy");
    s->fan_setpoint = xml_get_int(xml, "Setpoint");
    xml_get(xml, "VStatSg", s->fan_state, sizeof(s->fan_state));
    s->air_velocity = xml_get_int(xml, "WreadSg");
    s->temperature = xml_get_int(xml, "TempSg");
    s->usage_days = xml_get_int(xml, "AcrDaySg");
    s->usage_hours = xml_get_int(xml, "AcrHoursSg");
    s->usage_minutes = xml_get_int(xml, "AcrMinutesSg");

    s->sensitivity = xml_get_int(xml, "ThresholdSg2");
    s->filter_test_h = xml_get_int(xml, "seuil60");
    s->sound_volume = xml_get_int(xml, "SoundVolume");
    s->background = xml_get_int(xml, "BgV");

    s->overall = xml_get_led(xml, "ColorAll");
    static const char *const led_tags[ALARM_COUNT] = {
        "ColorFanR", "ColorFanS", "ColorFilter", "Color60H",
        "ColorAnem", "ColorPoll", "ColorSensor", "ColorDoor",
    };
    for (int i = 0; i < ALARM_COUNT; i++) {
        s->alarm[i] = xml_get_led(xml, led_tags[i]);
    }

    for (int i = 0; i < CAPTAIR_HIST_MAX; i++) {
        char tag[12];
        snprintf(tag, sizeof(tag), "Hist%d", i + 1);
        if (!xml_get(xml, tag, s->hist[s->hist_count], sizeof(s->hist[0]))) break;
        if (s->hist[s->hist_count][0]) s->hist_count++;
    }
}

bool captair_fetch(const char *host, captair_status_t *out)
{
    char url[96];
    snprintf(url, sizeof(url), "http://%s/status.xml", host);

    char *buf = malloc(XML_BUF_SIZE);
    if (!buf) return false;

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 4000,
        .disable_auto_redirect = true,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    bool ok = false;
    int total = 0;

    if (esp_http_client_open(client, 0) != ESP_OK) {
        ESP_LOGW(TAG, "connect to %s failed", url);
        goto done;
    }
    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status != 200) {
        ESP_LOGW(TAG, "HTTP %d", status);
        goto done;
    }
    while (total < XML_BUF_SIZE - 1) {
        int r = esp_http_client_read(client, buf + total, XML_BUF_SIZE - 1 - total);
        if (r <= 0) break;
        total += r;
    }
    buf[total] = '\0';

    if (total > 0 && strstr(buf, "<response>")) {
        parse(buf, out);
        ok = true;
    } else {
        ESP_LOGW(TAG, "unexpected response (%d bytes)", total);
    }

done:
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    free(buf);
    return ok;
}

int captair_setting_value(const captair_status_t *s, captair_setting_t which)
{
    switch (which) {
    case SET_FAN_SETPOINT: return s->fan_setpoint;
    case SET_SENSITIVITY:  return s->sensitivity;
    case SET_FILTER_TEST:  return s->filter_test_h;
    case SET_SOUND:        return s->sound_volume;
    default:               return 0;
    }
}

bool captair_write_setting(const char *host, captair_setting_t which, int value, const captair_status_t *cur)
{
    /* Same requests the device's own web forms send (method="get"). */
    char url[160];
    switch (which) {
    case SET_FAN_SETPOINT:
        snprintf(url, sizeof(url), "http://%s/setting.htm?SPntMinSg=%d&Validate=Update", host, value);
        break;
    case SET_SENSITIVITY: {
        /* This form also carries the sensor replacement date (SRD, yyyy-mm-dd) and the background
         * noise value; send both unchanged. dateCapteur is dd/mm/yyyy. */
        int d = 0, m = 0, y = 0;
        if (sscanf(cur->sensor_date, "%d/%d/%d", &d, &m, &y) != 3) {
            ESP_LOGE(TAG, "unknown sensor date '%s', not sending", cur->sensor_date);
            return false;
        }
        snprintf(url, sizeof(url), "http://%s/setting.htm?Threshold=%d&BgV=%d%s&SRD=%04d-%02d-%02d&Validate=Update",
                 host, value, cur->background, cur->background ? "&BgN=1" : "", y, m, d);
        break;
    }
    case SET_FILTER_TEST:
        if (value > 0) {
            snprintf(url, sizeof(url), "http://%s/setting.htm?Seuil60H=%d&enableTestFilter=enable60H&Validate=Update",
                     host, value);
        } else {
            snprintf(url, sizeof(url), "http://%s/setting.htm?Seuil60H=0&Validate=Update", host);
        }
        break;
    case SET_SOUND:
        snprintf(url, sizeof(url), "http://%s/status.htm?SoundVolume=%d", host, value);
        break;
    case SET_FILTER_DATE:
        /* Filter replacement form: keep the filter type, set the new date. */
        if (cur->filter_type_value < 1) {
            ESP_LOGE(TAG, "unknown filter type, not sending");
            return false;
        }
        snprintf(url, sizeof(url), "http://%s/setting.htm?Filter=%d&FRD=%04d-%02d-%02d&Validate=Update", host,
                 cur->filter_type_value, value / 10000, (value / 100) % 100, value % 100);
        break;
    default:
        return false;
    }

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 6000,
        .username = CONFIG_CAPTAIR_USER,
        .password = CONFIG_CAPTAIR_PASSWORD,
        .auth_type = HTTP_AUTH_TYPE_BASIC,
        .disable_auto_redirect = true,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    bool ok = false;
    if (esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        /* Only the status code matters; the device resets the connection if we read the 29 KB page. */
        int status = esp_http_client_get_status_code(client);
        ok = status == 200;
        ESP_LOGI(TAG, "write %s -> HTTP %d", url, status);
    } else {
        ESP_LOGW(TAG, "write %s: connect failed", url);
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ok;
}
