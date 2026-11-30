#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "sdkconfig.h"

/* Montserrat-Medium.ttf, embedded via EMBED_FILES in main/CMakeLists.txt */
extern const uint8_t ttf_start[] asm("_binary_Montserrat_Medium_ttf_start");
extern const uint8_t ttf_end[] asm("_binary_Montserrat_Medium_ttf_end");

#define COL_BG       lv_color_hex(0xEEF1F5)
#define COL_CARD     lv_color_hex(0xFFFFFF)
#define COL_HEADER   lv_color_hex(0x1F2A36)
#define COL_TEXT     lv_color_hex(0x1F2A36)
#define COL_MUTED    lv_color_hex(0x6B7785)
#define COL_ACCENT   lv_color_hex(0x1C7ED6)
#define COL_GREEN    lv_color_hex(0x2F9E44)
#define COL_ORANGE   lv_color_hex(0xF08C00)
#define COL_RED      lv_color_hex(0xE03131)
#define COL_GREY     lv_color_hex(0xADB5BD)

static lv_font_t *f16, *f20, *f28, *f44;

typedef struct {
    lv_obj_t *arc;
    lv_obj_t *value;
    lv_obj_t *sub;
} gauge_t;

static const char *s_host;
static lv_obj_t *lbl_title, *lbl_subtitle;
static lv_obj_t *pill, *pill_lbl;
static lv_obj_t *lbl_conn;
static lv_obj_t *content;          /* dimmed while offline */
static gauge_t g_filter, g_fan, g_air;
static lv_obj_t *led[ALARM_COUNT];
static lv_obj_t *lbl_usage, *lbl_filter_date, *lbl_sensor_date, *lbl_filter_type, *lbl_date;
static lv_obj_t *hist_list;
static bool s_have_data;

static const char *const alarm_names[ALARM_COUNT] = {
    "Ventilationsgeschwindigkeit",
    "Ventilation",
    "Ablaufdatum der Filter",
    "Filtersättigungsüberprüfung",
    "Luftgeschwindigkeit Frontscheibe",
    "Filtration",
    "Auswechsel des Sensors",
    "Offene Frontscheibe",
};

static lv_color_t led_color(captair_led_t l)
{
    switch (l) {
    case LED_GREEN:  return COL_GREEN;
    case LED_ORANGE: return COL_ORANGE;
    case LED_RED:    return COL_RED;
    default:         return COL_GREY;
    }
}

static lv_obj_t *card(lv_obj_t *parent)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_style_bg_color(c, COL_CARD, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_radius(c, 12, 0);
    lv_obj_set_style_shadow_width(c, 12, 0);
    lv_obj_set_style_shadow_opa(c, LV_OPA_10, 0);
    lv_obj_set_style_pad_all(c, 14, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, text);
    return l;
}

static void gauge_create(gauge_t *g, lv_obj_t *parent, const char *title, int32_t max)
{
    lv_obj_t *c = card(parent);
    lv_obj_set_size(c, 316, 240);

    lv_obj_t *t = label(c, f20, COL_TEXT, title);
    lv_obj_set_width(t, lv_pct(100));
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 0);

    g->arc = lv_arc_create(c);
    lv_obj_set_size(g->arc, 240, 240);
    lv_arc_set_rotation(g->arc, 180);
    lv_arc_set_bg_angles(g->arc, 0, 180);
    lv_arc_set_range(g->arc, 0, max);
    lv_arc_set_value(g->arc, 0);
    lv_obj_remove_style(g->arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(g->arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(g->arc, 22, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g->arc, 22, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g->arc, lv_color_hex(0xE3E7EC), LV_PART_MAIN);
    lv_obj_set_style_arc_color(g->arc, COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(g->arc, false, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(g->arc, false, LV_PART_INDICATOR);
    lv_obj_align(g->arc, LV_ALIGN_TOP_MID, 0, 40);

    g->value = label(c, f44, COL_TEXT, "–");
    lv_obj_align(g->value, LV_ALIGN_TOP_MID, 0, 108);

    g->sub = label(c, f16, COL_MUTED, "");
    lv_obj_align(g->sub, LV_ALIGN_BOTTOM_MID, 0, 0);
}

static lv_obj_t *info_item(lv_obj_t *parent, const char *caption)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    label(box, f16, COL_MUTED, caption);
    return label(box, f20, COL_TEXT, "–");
}

static void build_status_tab(lv_obj_t *tab)
{
    lv_obj_set_style_pad_all(tab, 12, 0);
    lv_obj_set_style_pad_row(tab, 12, 0);
    lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(tab, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *row = lv_obj_create(tab);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    gauge_create(&g_filter, row, "Filtration", 14000);
    gauge_create(&g_fan, row, "Ventilation", 4000);
    gauge_create(&g_air, row, "Luftgeschwindigkeit", 100);

    /* Alarms: 2 rows x 4 columns */
    lv_obj_t *al = card(tab);
    lv_obj_set_size(al, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(al, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(al, 10, 0);
    lv_obj_set_style_pad_column(al, 8, 0);
    lv_obj_t *at = label(al, f20, COL_TEXT, LV_SYMBOL_WARNING "  Alarme");
    lv_obj_set_width(at, lv_pct(100));
    for (int i = 0; i < ALARM_COUNT; i++) {
        lv_obj_t *cell = lv_obj_create(al);
        lv_obj_remove_style_all(cell);
        lv_obj_set_size(cell, lv_pct(24), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(cell, 8, 0);

        led[i] = lv_obj_create(cell);
        lv_obj_remove_style_all(led[i]);
        lv_obj_set_size(led[i], 16, 16);
        lv_obj_set_style_radius(led[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(led[i], LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(led[i], COL_GREY, 0);

        lv_obj_t *l = label(cell, f16, COL_TEXT, alarm_names[i]);
        lv_obj_set_flex_grow(l, 1);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    }

    /* Info strip */
    lv_obj_t *info = card(tab);
    lv_obj_set_size(info, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(info, 12, 0);
    lbl_usage = info_item(info, "Betriebszeit");
    lbl_filter_date = info_item(info, "Ablaufdatum des Filters");
    lbl_sensor_date = info_item(info, "Sensorwechseldatum");
    lbl_filter_type = info_item(info, "Filtertyp / Sensor");
    lbl_date = info_item(info, "Datum/Uhr am Gerät");
}

/* ---------------------------------------------------------------- Settings tab */

typedef struct {
    captair_setting_t which;
    const char *title;
    int min, max, step;
    lv_obj_t *cur_lbl, *new_lbl, *status_lbl, *apply_btn;
    bool have;          /* device value known */
    int device_val;
    int new_val;
    bool dirty;         /* user changed new_val */
    bool pending;       /* sent, waiting for read-back */
    int pending_val;
    int pending_polls;
} setting_row_t;

static setting_row_t rows[SET_COUNT] = {
    {.which = SET_FAN_SETPOINT, .title = "Ventilator-Grenzwert", .min = 1200, .max = 2800, .step = 50},
    {.which = SET_SENSITIVITY, .title = "Empfindlichkeit Filtersättigungsalarm", .min = 1, .max = 5, .step = 1},
    {.which = SET_FILTER_TEST, .title = "Filtertest-Timer (Häufigkeit)", .min = 0, .max = 250, .step = 10},
    {.which = SET_SOUND, .title = "Lautstärke", .min = 20, .max = 100, .step = 5},
};
static lv_obj_t *lbl_filter_expiry, *lbl_filter_remaining, *lbl_filter_kind, *lbl_filter_status;
static lv_obj_t *btn_filter_reset;
static bool s_filter_have;          /* device date and expiry parsed */
static int s_today_y, s_today_m, s_today_d; /* device date */
static int s_filter_new_date;       /* yyyymmdd being sent */
static bool s_filter_pending;
static int s_filter_pending_date;
static int s_filter_pending_polls;
static ui_write_cb_t s_write_cb;
static setting_row_t *s_confirm_row;
static int s_confirm_val;

/* Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm). */
static int days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* Parse "dd/mm/yyyy" (the device's French date format). */
static bool parse_dmy(const char *s, int *d, int *m, int *y)
{
    return sscanf(s, "%d/%d/%d", d, m, y) == 3 && *m >= 1 && *m <= 12 && *d >= 1 && *d <= 31;
}

static void filter_status(const char *text, lv_color_t color)
{
    lv_label_set_text(lbl_filter_status, text);
    lv_obj_set_style_text_color(lbl_filter_status, color, 0);
}

static void filter_update(const captair_status_t *s)
{
    char buf[64];
    int fd, fm, fy, td, tm, ty;
    s_filter_have = false;
    if (!parse_dmy(s->filter_date, &fd, &fm, &fy)) {
        lv_label_set_text(lbl_filter_expiry, s->filter_date[0] ? s->filter_date : "–");
        lv_label_set_text(lbl_filter_remaining, "");
        return;
    }
    snprintf(buf, sizeof(buf), "%02d.%02d.%04d", fd, fm, fy);
    lv_label_set_text(lbl_filter_expiry, buf);

    snprintf(buf, sizeof(buf), "Filtertyp %s  ·  Sensor %s", s->filter_type, s->cell);
    lv_label_set_text(lbl_filter_kind, buf);

    /* Remaining days relative to the device's own clock (dateFr "dd/mm/yyyy, hh:mm"). */
    if (!parse_dmy(s->date, &td, &tm, &ty)) {
        lv_label_set_text(lbl_filter_remaining, "");
        return;
    }
    int left = days_from_civil(fy, fm, fd) - days_from_civil(ty, tm, td);

    s_today_y = ty;
    s_today_m = tm;
    s_today_d = td;
    s_filter_have = true;

    int cur_date = fy * 10000 + fm * 100 + fd;
    if (s_filter_pending) {
        if (cur_date == s_filter_pending_date) {
            s_filter_pending = false;
            filter_status(LV_SYMBOL_OK " Neues Ablaufdatum vom Gerät übernommen", COL_GREEN);
        } else if (++s_filter_pending_polls >= 3) {
            s_filter_pending = false;
            filter_status(LV_SYMBOL_WARNING " Nicht übernommen", COL_RED);
        }
    }
    if (s_filter_pending) lv_obj_add_state(btn_filter_reset, LV_STATE_DISABLED);
    else lv_obj_remove_state(btn_filter_reset, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(btn_filter_reset, left <= 0 ? COL_RED : (left <= 30 ? COL_ORANGE : COL_ACCENT), 0);

    lv_color_t col = COL_GREEN;
    if (left < 0) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " seit %d Tagen abgelaufen", -left);
        col = COL_RED;
    } else if (left == 0) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " läuft heute ab");
        col = COL_RED;
    } else {
        snprintf(buf, sizeof(buf), "noch %d Tage", left);
        if (left <= 30) col = COL_ORANGE;
    }
    lv_label_set_text(lbl_filter_remaining, buf);
    lv_obj_set_style_text_color(lbl_filter_remaining, col, 0);
}

static void fmt_setting(captair_setting_t which, int v, char *buf, size_t len)
{
    static const char *const sens[] = {"Sehr niedrig", "Niedrig", "Mittel", "Hoch", "Sehr hoch"};
    switch (which) {
    case SET_FAN_SETPOINT: snprintf(buf, len, "%d U/min", v); break;
    case SET_SENSITIVITY:  snprintf(buf, len, "%s", (v >= 1 && v <= 5) ? sens[v - 1] : "–"); break;
    case SET_FILTER_TEST:  if (v > 0) snprintf(buf, len, "alle %d h", v); else snprintf(buf, len, "Aus"); break;
    case SET_SOUND:        snprintf(buf, len, "%d %%", v); break;
    default:               snprintf(buf, len, "%d", v); break;
    }
}

static void row_status(setting_row_t *r, const char *text, lv_color_t color)
{
    lv_label_set_text(r->status_lbl, text);
    lv_obj_set_style_text_color(r->status_lbl, color, 0);
}

static void row_refresh(setting_row_t *r)
{
    char buf[48], cur[80];
    fmt_setting(r->which, r->new_val, buf, sizeof(buf));
    lv_label_set_text(r->new_lbl, r->have ? buf : "–");
    fmt_setting(r->which, r->device_val, buf, sizeof(buf));
    snprintf(cur, sizeof(cur), "Aktuell am Gerät: %s", r->have ? buf : "–");
    lv_label_set_text(r->cur_lbl, cur);
    bool can_apply = r->have && !r->pending && r->new_val != r->device_val;
    if (can_apply) lv_obj_remove_state(r->apply_btn, LV_STATE_DISABLED);
    else lv_obj_add_state(r->apply_btn, LV_STATE_DISABLED);
    lv_obj_set_style_text_color(r->new_lbl, r->new_val != r->device_val ? COL_ACCENT : COL_TEXT, 0);
}

static void step_cb(lv_event_t *e)
{
    setting_row_t *r = lv_event_get_user_data(e);
    int dir = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    if (!r->have || r->pending) return;
    int v = r->new_val;
    if (r->which == SET_FILTER_TEST) {
        /* 0 = off, otherwise 30..250 h */
        if (dir > 0) v = (v == 0) ? 30 : v + r->step;
        else v = (v <= 30) ? 0 : v - r->step;
    } else {
        v += dir * r->step;
    }
    if (v < r->min) v = r->min;
    if (v > r->max) v = r->max;
    r->new_val = v;
    r->dirty = true;
    row_status(r, "", COL_MUTED);
    row_refresh(r);
}

static void confirm_cb(lv_event_t *e)
{
    lv_obj_t *mbox = lv_event_get_user_data(e);
    bool yes = (bool)(intptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    setting_row_t *r = s_confirm_row;
    if (yes && r && s_write_cb) {
        r->pending = true;
        r->pending_val = s_confirm_val;
        r->pending_polls = 0;
        row_status(r, "Wird gesendet …", COL_MUTED);
        row_refresh(r);
        s_write_cb(r->which, s_confirm_val);
    }
    s_confirm_row = NULL;
    lv_msgbox_close(mbox);
}

static void apply_cb(lv_event_t *e)
{
    setting_row_t *r = lv_event_get_user_data(e);
    if (!r->have || r->pending || r->new_val == r->device_val) return;

    char from[48], to[48], text[200];
    fmt_setting(r->which, r->device_val, from, sizeof(from));
    fmt_setting(r->which, r->new_val, to, sizeof(to));
    snprintf(text, sizeof(text), "%s\n\nvon  %s\nauf  %s\n\nändern?", r->title, from, to);
    s_confirm_row = r;
    s_confirm_val = r->new_val;

    lv_obj_t *mbox = lv_msgbox_create(NULL);
    lv_obj_set_width(mbox, 520);
    lv_obj_set_style_text_font(mbox, f20, 0);
    lv_msgbox_add_title(mbox, "Einstellung ändern");
    lv_msgbox_add_text(mbox, text);
    lv_obj_t *no = lv_msgbox_add_footer_button(mbox, "Abbrechen");
    lv_obj_set_user_data(no, (void *)(intptr_t)false);
    lv_obj_add_event_cb(no, confirm_cb, LV_EVENT_CLICKED, mbox);
    lv_obj_t *yes = lv_msgbox_add_footer_button(mbox, "Ändern");
    lv_obj_set_user_data(yes, (void *)(intptr_t)true);
    lv_obj_set_style_bg_color(yes, COL_ACCENT, 0);
    lv_obj_add_event_cb(yes, confirm_cb, LV_EVENT_CLICKED, mbox);
    lv_obj_set_height(lv_msgbox_get_footer(mbox), 64);
    lv_obj_set_size(no, 200, 52);
    lv_obj_set_size(yes, 200, 52);
}

/* Device date + n years as yyyymmdd (29 Feb -> 28 Feb in non-leap years). */
static int date_plus_years(int n)
{
    int y = s_today_y + n, d = s_today_d;
    bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (s_today_m == 2 && d == 29 && !leap) d = 28;
    return y * 10000 + s_today_m * 100 + d;
}

static void filter_confirm_cb(lv_event_t *e)
{
    lv_obj_t *mbox = lv_event_get_user_data(e);
    int years = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    if (years > 0 && s_write_cb && s_filter_have && !s_filter_pending) {
        s_filter_new_date = date_plus_years(years);
        s_filter_pending = true;
        s_filter_pending_date = s_filter_new_date;
        s_filter_pending_polls = 0;
        lv_obj_add_state(btn_filter_reset, LV_STATE_DISABLED);
        filter_status("Wird gesendet …", COL_MUTED);
        s_write_cb(SET_FILTER_DATE, s_filter_new_date);
    }
    lv_msgbox_close(mbox);
}

static void filter_reset_cb(lv_event_t *e)
{
    if (!s_filter_have || s_filter_pending) return;

    lv_obj_t *mbox = lv_msgbox_create(NULL);
    lv_obj_set_width(mbox, 820);
    lv_obj_set_style_text_font(mbox, f20, 0);
    lv_msgbox_add_title(mbox, "Filterwechsel");
    lv_msgbox_add_text(mbox, "Wurde der Filter gewechselt?\n\nWann soll der nächste Filterwechsel fällig sein?\n"
                             "Das Ablaufdatum wird ab heute neu gesetzt.");

    lv_obj_t *footer = lv_msgbox_get_footer(mbox);
    lv_obj_set_height(footer, 90);
    lv_obj_t *no = lv_msgbox_add_footer_button(mbox, "Abbrechen");
    lv_obj_set_user_data(no, (void *)(intptr_t)0);
    lv_obj_set_size(no, 150, 72);
    lv_obj_add_event_cb(no, filter_confirm_cb, LV_EVENT_CLICKED, mbox);

    for (int years = 2; years <= 5; years++) {
        int v = date_plus_years(years);
        char txt[48];
        snprintf(txt, sizeof(txt), "%d Jahre\n%02d.%02d.%04d", years, v % 100, (v / 100) % 100, v / 10000);
        lv_obj_t *b = lv_msgbox_add_footer_button(mbox, txt);
        lv_obj_set_user_data(b, (void *)(intptr_t)years);
        lv_obj_set_size(b, 145, 72);
        lv_obj_set_style_bg_color(b, years == CONFIG_CAPTAIR_FILTER_LIFE_YEARS ? COL_GREEN : COL_ACCENT, 0);
        lv_obj_set_style_text_align(lv_obj_get_child(b, 0), LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_event_cb(b, filter_confirm_cb, LV_EVENT_CLICKED, mbox);
    }
}

static lv_obj_t *big_button(lv_obj_t *parent, const char *text, int w)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, 64);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_t *l = label(b, f28, lv_color_white(), text);
    lv_obj_center(l);
    return b;
}

static void build_settings_tab(lv_obj_t *tab)
{
    lv_obj_set_style_pad_all(tab, 12, 0);
    lv_obj_set_style_pad_row(tab, 10, 0);
    lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_COLUMN);

    /* Filter expiry (read-only) */
    lv_obj_t *fc = card(tab);
    lv_obj_set_size(fc, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(fc, 10, 0);
    lv_obj_set_flex_flow(fc, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fc, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fc, 16, 0);
    lv_obj_t *fcol = lv_obj_create(fc);
    lv_obj_remove_style_all(fcol);
    lv_obj_set_flex_grow(fcol, 1);
    lv_obj_set_height(fcol, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(fcol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(fcol, 2, 0);
    label(fcol, f20, COL_TEXT, "Ablaufdatum des Filters");
    lbl_filter_kind = label(fcol, f16, COL_MUTED, "");
    lbl_filter_status = label(fcol, f16, COL_MUTED, "");

    lv_obj_t *dcol = lv_obj_create(fc);
    lv_obj_remove_style_all(dcol);
    lv_obj_set_size(dcol, 260, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dcol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(dcol, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lbl_filter_expiry = label(dcol, f28, COL_TEXT, "–");
    lbl_filter_remaining = label(dcol, f20, COL_MUTED, "");

    btn_filter_reset = lv_button_create(fc);
    lv_obj_set_size(btn_filter_reset, 240, 64);
    lv_obj_set_style_radius(btn_filter_reset, 10, 0);
    lv_obj_set_style_bg_color(btn_filter_reset, COL_GREY, LV_STATE_DISABLED);
    lv_obj_t *bl = label(btn_filter_reset, f20, lv_color_white(), LV_SYMBOL_REFRESH "  Filter gewechselt");
    lv_obj_center(bl);
    lv_obj_add_event_cb(btn_filter_reset, filter_reset_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_state(btn_filter_reset, LV_STATE_DISABLED);

    for (int i = 0; i < SET_COUNT; i++) {
        setting_row_t *r = &rows[i];
        lv_obj_t *c = card(tab);
        lv_obj_set_size(c, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_ver(c, 10, 0);
        lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(c, 12, 0);

        lv_obj_t *col = lv_obj_create(c);
        lv_obj_remove_style_all(col);
        lv_obj_set_flex_grow(col, 1);
        lv_obj_set_height(col, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(col, 2, 0);
        label(col, f20, COL_TEXT, r->title);
        r->cur_lbl = label(col, f16, COL_MUTED, "");
        r->status_lbl = label(col, f16, COL_MUTED, "");

        lv_obj_t *minus = big_button(c, LV_SYMBOL_MINUS, 64);
        lv_obj_set_user_data(minus, (void *)(intptr_t)-1);
        lv_obj_add_event_cb(minus, step_cb, LV_EVENT_CLICKED, r);

        r->new_lbl = label(c, f28, COL_TEXT, "–");
        lv_obj_set_width(r->new_lbl, 190);
        lv_obj_set_style_text_align(r->new_lbl, LV_TEXT_ALIGN_CENTER, 0);

        lv_obj_t *plus = big_button(c, LV_SYMBOL_PLUS, 64);
        lv_obj_set_user_data(plus, (void *)(intptr_t)1);
        lv_obj_add_event_cb(plus, step_cb, LV_EVENT_CLICKED, r);

        r->apply_btn = lv_button_create(c);
        lv_obj_set_size(r->apply_btn, 170, 64);
        lv_obj_set_style_radius(r->apply_btn, 10, 0);
        lv_obj_set_style_bg_color(r->apply_btn, COL_GREEN, 0);
        lv_obj_set_style_bg_color(r->apply_btn, COL_GREY, LV_STATE_DISABLED);
        lv_obj_t *al = label(r->apply_btn, f20, lv_color_white(), "Übernehmen");
        lv_obj_center(al);
        lv_obj_add_event_cb(r->apply_btn, apply_cb, LV_EVENT_CLICKED, r);

        row_refresh(r);
    }
}

static void settings_update(const captair_status_t *s)
{
    filter_update(s);
    for (int i = 0; i < SET_COUNT; i++) {
        setting_row_t *r = &rows[i];
        r->device_val = captair_setting_value(s, r->which);
        r->have = true;
        if (r->pending) {
            if (r->device_val == r->pending_val) {
                r->pending = false;
                r->dirty = false;
                row_status(r, LV_SYMBOL_OK " Vom Gerät übernommen", COL_GREEN);
            } else if (++r->pending_polls >= 3) {
                char buf[48], msg[112];
                fmt_setting(r->which, r->device_val, buf, sizeof(buf));
                snprintf(msg, sizeof(msg), LV_SYMBOL_WARNING " Nicht übernommen, Gerät meldet %s", buf);
                r->pending = false;
                r->dirty = false;
                row_status(r, msg, COL_RED);
            }
        }
        if (!r->dirty && !r->pending) r->new_val = r->device_val;
        row_refresh(r);
    }
}

void ui_set_write_handler(ui_write_cb_t cb) { s_write_cb = cb; }

void ui_settings_write_result(captair_setting_t which, bool ok)
{
    if (which == SET_FILTER_DATE) {
        if (!s_filter_pending) return;
        if (ok) {
            filter_status("Gesendet, warte auf Bestätigung …", COL_MUTED);
        } else {
            s_filter_pending = false;
            lv_obj_remove_state(btn_filter_reset, LV_STATE_DISABLED);
            filter_status(LV_SYMBOL_WARNING " Senden fehlgeschlagen", COL_RED);
        }
        return;
    }
    for (int i = 0; i < SET_COUNT; i++) {
        setting_row_t *r = &rows[i];
        if (r->which != which || !r->pending) continue;
        if (ok) {
            row_status(r, "Gesendet, warte auf Bestätigung …", COL_MUTED);
        } else {
            r->pending = false;
            row_status(r, LV_SYMBOL_WARNING " Senden fehlgeschlagen", COL_RED);
            row_refresh(r);
        }
    }
}

/* ---------------------------------------------------------------- History tab */

static void build_history_tab(lv_obj_t *tab)
{
    lv_obj_set_style_pad_all(tab, 12, 0);
    hist_list = card(tab);
    lv_obj_set_size(hist_list, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(hist_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(hist_list, 0, 0);
    label(hist_list, f16, COL_MUTED, "Noch keine Daten");
}

void ui_init(const char *captair_host)
{
    s_host = captair_host;
    size_t ttf_len = (size_t)(ttf_end - ttf_start);
    f16 = lv_tiny_ttf_create_data(ttf_start, ttf_len, 16);
    f20 = lv_tiny_ttf_create_data(ttf_start, ttf_len, 20);
    f28 = lv_tiny_ttf_create_data(ttf_start, ttf_len, 28);
    f44 = lv_tiny_ttf_create_data(ttf_start, ttf_len, 44);
    /* LV_SYMBOL_* glyphs come from the built-in Montserrat */
    f16->fallback = &lv_font_montserrat_16;
    f20->fallback = &lv_font_montserrat_20;
    f28->fallback = &lv_font_montserrat_28;

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Header */
    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_remove_style_all(hdr);
    lv_obj_set_size(hdr, lv_pct(100), 72);
    lv_obj_set_style_bg_color(hdr, COL_HEADER, 0);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(hdr, 16, 0);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 0);

    lbl_title = label(hdr, f28, lv_color_white(), "Captair");
    lv_obj_align(lbl_title, LV_ALIGN_LEFT_MID, 0, -12);
    lbl_subtitle = label(hdr, f16, lv_color_hex(0xB8C2CC), "Filterabzug ohne Abluftleitung");
    lv_obj_align(lbl_subtitle, LV_ALIGN_LEFT_MID, 0, 18);

    pill = lv_obj_create(hdr);
    lv_obj_remove_style_all(pill);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, 40);
    lv_obj_set_style_pad_hor(pill, 18, 0);
    lv_obj_set_style_radius(pill, 20, 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(pill, COL_GREY, 0);
    lv_obj_align(pill, LV_ALIGN_CENTER, 60, 0);
    pill_lbl = label(pill, f20, lv_color_white(), "Warte auf Daten …");
    lv_obj_center(pill_lbl);

    lbl_conn = label(hdr, f16, lv_color_hex(0xB8C2CC), "");
    lv_obj_set_style_text_align(lbl_conn, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(lbl_conn, LV_ALIGN_RIGHT_MID, 0, 0);

    /* Tabs */
    content = lv_tabview_create(scr);
    lv_tabview_set_tab_bar_position(content, LV_DIR_BOTTOM);
    lv_tabview_set_tab_bar_size(content, 48);
    lv_obj_set_size(content, lv_pct(100), 600 - 72);
    lv_obj_align(content, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(content, COL_BG, 0);
    lv_obj_t *bar = lv_tabview_get_tab_bar(content);
    lv_obj_set_style_text_font(bar, f20, 0);

    build_status_tab(lv_tabview_add_tab(content, "Zustände"));
    build_history_tab(lv_tabview_add_tab(content, "Historie"));
    build_settings_tab(lv_tabview_add_tab(content, "Einstellungen"));

    ui_set_connection(false, false, NULL);
}

static void set_gauge(gauge_t *g, int32_t v, const char *value_txt, const char *sub_txt)
{
    lv_arc_set_value(g->arc, v);
    lv_label_set_text(g->value, value_txt);
    lv_label_set_text(g->sub, sub_txt);
}

/* "2026/11/27 - 07:59: Angehaltenes Geraet" -> "27.11.2026  07:59   Angehaltenes Gerät" */
static void format_hist(const char *in, char *out, size_t len)
{
    int y, mo, d, h, mi, n = 0;
    const char *text = in;
    if (sscanf(in, "%d/%d/%d - %d:%d:%n", &y, &mo, &d, &h, &mi, &n) == 5 && n > 0) {
        text = in + n;
        while (*text == ' ') text++;
    } else {
        n = 0;
    }

    char t[64];
    snprintf(t, sizeof(t), "%s", text);
    /* The device sends ASCII transliterations; restore the umlauts it uses. */
    static const char *const fix[][2] = {
        {"Geraet", "Gerät"}, {"Durchgefuehrte", "Durchgeführte"}, {"Ueber", "Über"},
        {"ueber", "über"}, {"Saettigung", "Sättigung"}, {"Tuer", "Tür"},
    };
    for (size_t i = 0; i < sizeof(fix) / sizeof(fix[0]); i++) {
        char *p = strstr(t, fix[i][0]);
        if (p) {
            char tmp[64];
            snprintf(tmp, sizeof(tmp), "%.*s%s%s", (int)(p - t), t, fix[i][1], p + strlen(fix[i][0]));
            snprintf(t, sizeof(t), "%s", tmp);
        }
    }

    if (n > 0) {
        snprintf(out, len, "%02d.%02d.%04d  %02d:%02d     %s", d, mo, y, h, mi, t);
    } else {
        snprintf(out, len, "%s", t);
    }
}

void ui_update(const captair_status_t *s)
{
    char buf[96], sub[64];
    s_have_data = true;

    lv_label_set_text(lbl_title, s->device_name[0] ? s->device_name : "Captair");
    snprintf(buf, sizeof(buf), "SN %s  ·  Software %s", s->serial, s->firmware);
    lv_label_set_text(lbl_subtitle, buf);

    /* ColorAll is green while the hood runs (VStatSg "ON") and red when it is off.
     * The fan keeps spinning for a while after switching off, so RPM is not used here. */
    bool alarm = false, warning = false;
    for (int i = 0; i < ALARM_COUNT; i++) {
        if (s->alarm[i] == LED_RED) alarm = true;
        if (s->alarm[i] == LED_ORANGE) warning = true;
    }
    bool running = strncmp(s->fan_state, "ON", 2) == 0 || s->overall == LED_GREEN;
    if (alarm) {
        lv_obj_set_style_bg_color(pill, COL_RED, 0);
        lv_label_set_text(pill_lbl, LV_SYMBOL_WARNING "  Alarm");
    } else if (warning) {
        lv_obj_set_style_bg_color(pill, COL_ORANGE, 0);
        lv_label_set_text(pill_lbl, LV_SYMBOL_WARNING "  Warnung");
    } else if (running) {
        lv_obj_set_style_bg_color(pill, COL_GREEN, 0);
        lv_label_set_text(pill_lbl, LV_SYMBOL_OK "  Gerät in Betrieb");
    } else {
        lv_obj_set_style_bg_color(pill, COL_GREY, 0);
        lv_label_set_text(pill_lbl, "Gerät aus");
    }

    snprintf(buf, sizeof(buf), "%d", s->solvent);
    snprintf(sub, sizeof(sub), "Sensor: %s", s->cell);
    set_gauge(&g_filter, s->solvent, buf, sub);

    /* Scale: 1.5 x setpoint, so the setpoint sits at two thirds of the arc. */
    int32_t fan_max = s->fan_setpoint > 0 ? s->fan_setpoint * 3 / 2 : 4000;
    if (s->fan_rpm > fan_max) fan_max = s->fan_rpm;
    lv_arc_set_range(g_fan.arc, 0, fan_max);
    snprintf(buf, sizeof(buf), "%d", s->fan_rpm);
    snprintf(sub, sizeof(sub), "U/min  ·  Sollwert %d", s->fan_setpoint);
    set_gauge(&g_fan, s->fan_rpm, buf, sub);

    snprintf(buf, sizeof(buf), "%d.%02d m/s", s->air_velocity / 100, s->air_velocity % 100);
    set_gauge(&g_air, s->air_velocity, buf, "an der Frontscheibe");

    for (int i = 0; i < ALARM_COUNT; i++) {
        lv_obj_set_style_bg_color(led[i], led_color(s->alarm[i]), 0);
    }

    snprintf(buf, sizeof(buf), "%d Tage %02d:%02d h", s->usage_days, s->usage_hours, s->usage_minutes);
    lv_label_set_text(lbl_usage, buf);
    lv_label_set_text(lbl_filter_date, s->filter_date);
    lv_label_set_text(lbl_sensor_date, s->sensor_date);
    snprintf(buf, sizeof(buf), "%s / %s", s->filter_type, s->cell);
    lv_label_set_text(lbl_filter_type, buf);
    lv_label_set_text(lbl_date, s->date);

    settings_update(s);

    /* History: rebuild the list */
    lv_obj_clean(hist_list);
    label(hist_list, f20, COL_TEXT, LV_SYMBOL_LIST "  Historie der Ereignisse");
    for (int i = 0; i < s->hist_count; i++) {
        format_hist(s->hist[i], buf, sizeof(buf));
        lv_obj_t *row = label(hist_list, f20, COL_TEXT, buf);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_style_pad_ver(row, 8, 0);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(0xE3E7EC), 0);
        if (strstr(s->hist[i], "in Betrieb")) {
            lv_obj_set_style_text_color(row, COL_GREEN, 0);
        } else if (strstr(s->hist[i], "Alarm") || strstr(s->hist[i], "alarm")) {
            lv_obj_set_style_text_color(row, COL_RED, 0);
        }
    }
}

void ui_set_connection(bool link_up, bool reachable, const char *own_ip)
{
    char buf[96];
    if (!link_up) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " Kein LAN-Kabel\nZiel: %s", s_host);
    } else if (!reachable) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " %s nicht erreichbar\nEigene IP: %s", s_host,
                 own_ip ? own_ip : "–");
    } else {
        snprintf(buf, sizeof(buf), "Verbunden mit %s\nEigene IP: %s", s_host, own_ip ? own_ip : "–");
    }
    lv_label_set_text(lbl_conn, buf);
    lv_obj_set_style_text_color(lbl_conn, (link_up && reachable) ? lv_color_hex(0xB8C2CC) : lv_color_hex(0xFFA8A8), 0);

    bool online = link_up && reachable;
    lv_obj_set_style_opa(content, online ? LV_OPA_COVER : LV_OPA_50, 0);
    if (!online && s_have_data) {
        lv_obj_set_style_bg_color(pill, COL_GREY, 0);
        lv_label_set_text(pill_lbl, "Keine aktuellen Daten");
    }
}
