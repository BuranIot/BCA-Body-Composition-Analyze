/* Home: new measurement, recent subjects, links to History / Calibration / Settings */
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "app.h"
#include "ui.h"
#include "wifi.h"

#define RECENT 2

static lv_obj_t *wifi_icon;
static int recent_idx[RECENT];

/* ---- WiFi status, checked in its own thread so nmcli never blocks the UI ---- */
static atomic_bool st_ok, st_refresh, st_started;

static void *status_thread(void *p)
{
    (void)p;
    for (;;) {
        char t[160];
        atomic_store(&st_ok, wifi_status(t, sizeof t));
        /* Every 5 s, or sooner when ui_home_refresh_wifi() asks */
        for (int i = 0; i < 50 && !atomic_exchange(&st_refresh, false); i++)
            usleep(100000);
    }
    return NULL;
}

static void status_timer(lv_timer_t *t)
{
    (void)t;
    if (wifi_icon)
        lv_obj_set_style_text_color(wifi_icon, atomic_load(&st_ok) ? ui_c->primary : ui_c->on_dis, 0);
}

static void on_icon_deleted(lv_event_t *e)
{
    (void)e;
    wifi_icon = NULL;
}

void ui_home_refresh_wifi(void)
{
    atomic_store(&st_refresh, true);
}

/* ---- New measurement: connect, check calibration, then the subject form ---- */
static struct {
    bool ok;
    char fw[32], err[160];
} conn;

static void connect_work(void *arg)
{
    (void)arg;
    conn.ok = core_connect(app_settings.port, app_settings.baud, conn.fw, sizeof conn.fw,
                           conn.err, sizeof conn.err);
}

static void connect_done(void *arg)
{
    bool *prefill = arg;
    if (!conn.ok) {
        ui_status_disconnected(conn.err);
        return;
    }
    snprintf(app_firmware, sizeof app_firmware, "%s", conn.fw);
    if (!app_settings.cal_ok)
        ui_status_needs_cal();
    else
        ui_subject_show(*prefill);
}

static bool prefill;

static void start_new(bool with_subject)
{
    prefill = with_subject;
    ui_task_run("Connecting to the analyzer...", connect_work, connect_done, &prefill);
}

void ui_new_measurement(bool with_subject)
{
    start_new(with_subject);
}

/* ---- Buttons ---- */
static void on_new(lv_event_t *e)
{
    (void)e;
    start_new(false);
}

static void on_recent(lv_event_t *e)
{
    app_subject = store_get((int)(intptr_t)lv_event_get_user_data(e))->s;
    start_new(true);
}

static void on_wifi(lv_event_t *e)
{
    (void)e;
    ui_wifi_show(ui_home_show, ui_home_refresh_wifi);
}

static void on_nav(lv_event_t *e)
{
    ((ui_show_fn)lv_event_get_user_data(e))();
}

static void show_history(void) { ui_history_show(NULL); }

/* Clickable card with a title, a subtitle and a chevron */
static lv_obj_t *nav_card(lv_obj_t *parent, const char *title, const char *sub,
                          lv_event_cb_t cb, void *ud)
{
    lv_obj_t *c = ui_card(parent);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(c, ui_c->primary_soft, LV_STATE_PRESSED);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, ud);
    lv_obj_t *col = ui_col(c);
    lv_obj_set_style_pad_row(col, 0, 0);
    lv_obj_set_width(col, 1);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
    ui_one_line(ui_label(col, title, F16, ui_c->text));
    ui_one_line(ui_label(col, sub, F12, ui_c->dim));
    ui_label(c, LV_SYMBOL_RIGHT, F14, ui_c->primary);
    return c;
}

/* Latest record of each of the last RECENT different subjects */
static int find_recent(void)
{
    int n = 0;
    for (int i = store_count() - 1; i >= 0 && n < RECENT; i--) {
        bool seen = false;
        for (int j = 0; j < n; j++)
            seen |= !strcmp(store_get(recent_idx[j])->s.name, store_get(i)->s.name);
        if (!seen)
            recent_idx[n++] = i;
    }
    return n;
}

void ui_home_show(void)
{
    store_refresh(); /* new saves, calibration state */
    lv_obj_t *scr = ui_screen_create();
    lv_obj_t *h = ui_header(scr, "BIA Scan", "Body composition", NULL);
    wifi_icon = ui_label(ui_header_icon(h, on_wifi), LV_SYMBOL_WIFI, F20, ui_c->on_dis);
    lv_obj_add_event_cb(wifi_icon, on_icon_deleted, LV_EVENT_DELETE, NULL);
    status_timer(NULL);

    lv_obj_t *body = ui_body(scr, false);
    lv_obj_t *cols = ui_row(body);
    lv_obj_set_flex_align(cols, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(cols, 8, 0);

    lv_obj_t *left = ui_col(cols);
    lv_obj_set_width(left, LV_PCT(50));
    lv_obj_set_style_pad_row(left, 6, 0);
    lv_obj_t *nb = ui_button(left, LV_SYMBOL_PLUS "  New measurement", UI_PRIMARY, on_new, NULL);
    lv_obj_set_size(nb, LV_PCT(100), 56);
    ui_caption(left, "RECENT SUBJECTS");
    int n = find_recent();
    if (!n)
        ui_label(left, "No saved scans yet", F14, ui_c->dim);
    for (int i = 0; i < n; i++) {
        const record_t *r = store_get(recent_idx[i]);
        char sub[64], d[16];
        strftime(d, sizeof d, "%d %b", localtime(&r->time));
        snprintf(sub, sizeof sub, "%s • %d y • %s", r->s.male ? "Male" : "Female", r->s.age, d);
        nav_card(left, r->s.name, sub, on_recent, (void *)(intptr_t)recent_idx[i]);
    }

    lv_obj_t *right = ui_col(cols);
    lv_obj_set_width(right, 1);
    lv_obj_set_flex_grow(right, 1);
    lv_obj_set_style_pad_row(right, 6, 0);
    nav_card(right, "History", "Review results and trends", on_nav, (void *)show_history);
    nav_card(right, "Calibration", "Verify against a reference", on_nav, (void *)ui_calibration_show);
    nav_card(right, "Settings", "Connection, display, WiFi", on_nav, (void *)ui_settings_show);

    char cal[64] = "Last calibration: never";
    if (app_settings.cal_time) {
        char d[24];
        strftime(d, sizeof d, "%d %b, %H:%M", localtime(&app_settings.cal_time));
        snprintf(cal, sizeof cal, "Last calibration: %s%s", d, app_settings.cal_ok ? "" : " (failed)");
    }
    lv_obj_t *foot = ui_row(body);
    lv_obj_t *cl = ui_label(foot, cal, F12, app_settings.cal_ok ? ui_c->dim : ui_c->warn);
    lv_obj_set_flex_grow(cl, 1);
    char fw[48];
    snprintf(fw, sizeof fw, "Firmware %s", app_firmware);
    ui_label(foot, fw, F12, ui_c->dim);
    ui_label(body, "Research prototype - not a medical device.", F12, ui_c->dim);
    ui_load(scr);

    if (!atomic_exchange(&st_started, true)) {
        pthread_t th;
        pthread_create(&th, NULL, status_thread, NULL);
        pthread_detach(th);
        lv_timer_create(status_timer, 500, NULL);
    }
}
