#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CAPTAIR_HIST_MAX 40

typedef enum {
    LED_UNKNOWN = 0,
    LED_GREEN,
    LED_ORANGE,
    LED_RED,
} captair_led_t;

/* Indices of the eight alarm LEDs, in the order the original web page shows them. */
typedef enum {
    ALARM_FAN_RPM = 0,  /* ColorFanR   */
    ALARM_FAN_STATUS,   /* ColorFanS   */
    ALARM_FILTER_LIFE,  /* ColorFilter */
    ALARM_FILTER_TEST,  /* Color60H    */
    ALARM_AIR_VELOCITY, /* ColorAnem   */
    ALARM_FILTRATION,   /* ColorPoll   */
    ALARM_SENSOR,       /* ColorSensor */
    ALARM_DOOR,         /* ColorDoor   */
    ALARM_COUNT
} captair_alarm_t;

typedef struct {
    char device_name[40];
    char serial[24];
    char firmware[16];
    char date[24];          /* dateFr, e.g. "30/11/2026, 10:02" */
    char filter_date[16];   /* dateFiltre */
    char sensor_date[16];   /* dateCapteur */
    char filter_type[16];   /* FType */
    int filter_type_value;  /* FTypeValue (1=AS, 2=BE, 3=G, 4=F, 5=K, 6=HP) */
    char cell[24];          /* cell, e.g. "Molecode S" */

    int solvent;            /* SolventSg   - filtration gauge, max 14000 */
    int fan_rpm;            /* Vmoy        - measured fan speed (RPM) */
    int fan_setpoint;       /* Setpoint    - fan speed setpoint (RPM) */
    char fan_state[8];      /* VStatSg     - "ON"/"OFF" */
    int air_velocity;       /* WreadSg     - air face velocity gauge, 0..100 (cm/s) */
    int temperature;        /* TempSg */

    int usage_days, usage_hours, usage_minutes; /* AcrDaySg / AcrHoursSg / AcrMinutesSg */

    captair_led_t overall;  /* ColorAll: green = hood running, red = off */
    captair_led_t alarm[ALARM_COUNT];

    int sensitivity;        /* ThresholdSg2 - filter saturation alarm sensitivity 1..5 */
    int filter_test_h;      /* seuil60      - filter test timer in hours, 0 = off */
    int sound_volume;       /* SoundVolume  - 20..100 */
    int background;         /* BgV          - background noise setting, sent back unchanged */

    int hist_count;
    char hist[CAPTAIR_HIST_MAX][64];
} captair_status_t;

/* Settings the display can change (subset of the device's setting.htm). */
typedef enum {
    SET_FAN_SETPOINT = 0, /* setting.htm?SPntMinSg=   1200..2800 RPM */
    SET_SENSITIVITY,      /* setting.htm?Threshold=   1..5           */
    SET_FILTER_TEST,      /* setting.htm?Seuil60H=    0 or 30..250 h */
    SET_SOUND,            /* status.htm?SoundVolume=  20..100        */
    SET_COUNT,
    SET_FILTER_DATE = SET_COUNT, /* setting.htm?Filter=<type>&FRD=yyyy-mm-dd, value = yyyymmdd */
} captair_setting_t;

/* Current value of a setting as reported in status.xml. */
int captair_setting_value(const captair_status_t *s, captair_setting_t which);

/* Send a new value to the device (HTTP basic auth from menuconfig). Returns true on HTTP 200.
 * `cur` is the latest status; other fields of the same web form are sent back with their current values. */
bool captair_write_setting(const char *host, captair_setting_t which, int value, const captair_status_t *cur);

/* Fetch http://<host>/status.xml and parse it into *out. Returns true on success. */
bool captair_fetch(const char *host, captair_status_t *out);
