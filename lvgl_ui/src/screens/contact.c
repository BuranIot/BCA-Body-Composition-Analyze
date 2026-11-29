/* Step 3: quick reading at each frequency; scanning is allowed only when all are OK */
#include <stdio.h>

#include "app.h"
#include "ui.h"

static const int COLS[] = {30, 30, 40};

static lv_obj_t *zl[DEV_NF], *pill[DEV_NF], *banner, *start_btn;

static struct {
    dev_point_t pt[DEV_NF];
    bool ok;
    char err[160];
} chk;

static void check_work(void *arg)
{
    (void)arg;
    chk.ok = core_contact(chk.pt, chk.err, sizeof chk.err);
}

static void check_done(void *arg)
{
    (void)arg;
    if (!chk.ok) {
        ui_status_disconnected(chk.err);
        return;
    }
    bool all_ok = true;
    for (int i = 0; i < DEV_NF; i++) {
        const dev_point_t *p = &chk.pt[i];
        if (!app_settings.freq_on[i]) {
            lv_label_set_text(zl[i], "-");
            ui_pill_set(pill[i], "Off in settings", UI_TONE_INFO);
            continue;
        }
        if (p->status == DEV_CLIP)
            lv_label_set_text(zl[i], "-");
        else
            lv_label_set_text_fmt(zl[i], "%.0f ohm", p->z);
        ui_pill_set(pill[i], p->status == DEV_OK ? LV_SYMBOL_OK " OK"
                             : p->status == DEV_HIGH_Z ? "! High impedance" : "! Clipping",
                    p->status == DEV_OK ? UI_TONE_OK : p->status == DEV_HIGH_Z ? UI_TONE_WARN : UI_TONE_ERR);
        all_ok &= p->status == DEV_OK;
    }
    if (all_ok) {
        lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_state(start_btn, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_state(start_btn, LV_STATE_DISABLED);
    }
}

static void run_check(void)
{
    ui_task_run("Checking contact...", check_work, check_done, NULL);
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_electrodes_show();
}

static void on_recheck(lv_event_t *e)
{
    (void)e;
    run_check();
}

static void on_start(lv_event_t *e)
{
    (void)e;
    ui_measuring_show();
}

void ui_contact_show(void)
{
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Contact check", "Step 3 of 4 • All frequencies before scanning", on_back);
    lv_obj_t *body = ui_body(scr, true);

    lv_obj_t *t = ui_card(body);
    lv_obj_set_style_pad_row(t, 0, 0);
    ui_table_row(t, 3, (const char *[]){"FREQUENCY", "CONTACT |Z|", "SIGNAL"}, COLS, F12, ui_c->dim);
    for (int i = 0; i < DEV_NF; i++) {
        char f[16];
        snprintf(f, sizeof f, "%d kHz", dev_freq_khz[i]);
        lv_obj_t *r = ui_table_row(t, 2, (const char *[]){f, "-"}, COLS, F16, ui_c->text);
        lv_obj_set_style_pad_ver(r, 6, 0);
        zl[i] = lv_obj_get_child(r, 1);
        pill[i] = ui_pill(r, "Waiting", UI_TONE_INFO);
    }

    banner = ui_label(body, "Check electrode contact and finger placement, then recheck.", F14, ui_c->warn);
    lv_obj_set_width(banner, LV_PCT(100));
    lv_obj_set_style_bg_color(banner, ui_c->warn_soft, 0);
    lv_obj_set_style_bg_opa(banner, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(banner, 8, 0);
    lv_obj_set_style_pad_all(banner, 8, 0);
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *act = ui_actions(scr);
    lv_obj_set_flex_grow(ui_button(act, "Recheck contact", UI_SECONDARY, on_recheck, NULL), 1);
    start_btn = ui_button(act, "Start scan", UI_PRIMARY, on_start, NULL);
    lv_obj_set_flex_grow(start_btn, 1);
    lv_obj_add_state(start_btn, LV_STATE_DISABLED);
    ui_load(scr);
    run_check();
}
