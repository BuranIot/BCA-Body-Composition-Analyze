/* Reference check: mfbia-core measures the reference resistor (value set here) at each frequency.
 * A failed check can be fixed by storing a correction factor, then checking again. */
#include <stdio.h>
#include <stdlib.h>

#include "app.h"
#include "ui.h"

static const int COLS[] = {20, 22, 18, 20, 20};

static struct {
    bool ran, ok;
    char err[160];
    cal_result_t r;
} cal;

static void build(void);

static void check_work(void *arg)
{
    (void)arg;
    cal.ok = core_calibrate(&cal.r, cal.err, sizeof cal.err);
}

static void check_done(void *arg)
{
    (void)arg;
    cal.ran = true;
    store_refresh(); /* calibration state is kept by the backend */
    build();
}

static void run_check(void)
{
    ui_task_run("Measuring the reference...", check_work, check_done, NULL);
}

static void on_run(lv_event_t *e)
{
    (void)e;
    run_check();
}

static void apply_work(void *arg)
{
    (void)arg;
    cal.ok = core_cal_apply(cal.err, sizeof cal.err) && core_calibrate(&cal.r, cal.err, sizeof cal.err);
}

/* Backend stores k *= Zref / Zmeasured for the failed frequencies; check again */
static void on_correct(lv_event_t *e)
{
    (void)e;
    ui_task_run("Applying correction...", apply_work, check_done, NULL);
}

/* Value typed on the keypad: save it as the reference (backend checks the range too) */
static void on_ref(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);
    double v = atof(lv_textarea_get_text(ta));
    if (v < 10 || v > 100000) {
        ui_toast("Reference must be 10 to 100000 ohm");
        build();
        return;
    }
    double old = app_settings.ref_ohm;
    app_settings.ref_ohm = v;
    if (!store_save_settings()) {
        app_settings.ref_ohm = old;
        ui_toast("Could not save: is mfbia-core running?");
    }
    cal.ran = false; /* old results were against the old value */
    build();
}

static void on_ref_focus(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_user_data(e);
    lv_keyboard_set_textarea(kb, lv_event_get_target(e));
    lv_obj_remove_flag(kb, LV_OBJ_FLAG_HIDDEN);
}

static void on_home(lv_event_t *e)
{
    (void)e;
    ui_home_show();
}

static void step_chip(lv_obj_t *parent, const char *text, bool active)
{
    lv_obj_t *c = ui_card(parent);
    lv_obj_set_size(c, 1, 32);
    lv_obj_set_flex_grow(c, 1);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(c, 0, 0);
    if (active)
        lv_obj_set_style_bg_color(c, ui_c->primary_soft, 0);
    ui_label(c, text, F12, active ? ui_c->primary : ui_c->dim);
}

static void build(void)
{
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Calibration", "Reference resistor check • disconnect the subject first", on_home);
    lv_obj_t *body = ui_body(scr, true);

    lv_obj_t *steps = ui_row(body);
    step_chip(steps, "1 Connect reference", !cal.ran);
    step_chip(steps, "2 Run check", false);
    step_chip(steps, "3 Review", cal.ran);

    char ref[96];
    snprintf(ref, sizeof ref, "Reference %.1f ohm / 0.0°  •  tolerance +/-1%% |Z|, +/-0.5° phase",
             app_settings.ref_ohm);
    ui_label(body, ref, F12, ui_c->dim);

    lv_obj_t *act = ui_actions(scr);
    if (!cal.ran || !cal.ok) {
        lv_obj_t *c = ui_card(body);
        ui_label(c, "Disconnect the subject, then connect the reference resistor: "
                    "one lead to the I+ and V+ pads, the other to I- and V-.",
                 F14, ui_c->text);
        lv_label_set_long_mode(lv_obj_get_child(c, 0), LV_LABEL_LONG_WRAP);
        lv_obj_set_width(lv_obj_get_child(c, 0), LV_PCT(100));

        /* Enter the resistor's measured value (multimeter), not its nominal 1 kohm */
        lv_obj_t *row = ui_row(c);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ui_label(row, "Measured value (ohm):", F14, ui_c->text);
        lv_obj_t *ta = lv_textarea_create(row);
        lv_textarea_set_one_line(ta, true);
        lv_textarea_set_accepted_chars(ta, "0123456789.");
        lv_textarea_set_max_length(ta, 8);
        char v[16];
        snprintf(v, sizeof v, "%.1f", app_settings.ref_ohm);
        lv_textarea_set_text(ta, v);
        lv_obj_set_width(ta, 120);

        lv_obj_t *kb = lv_keyboard_create(scr);
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(ta, on_ref_focus, LV_EVENT_FOCUSED, kb);
        lv_obj_add_event_cb(ta, on_ref, LV_EVENT_READY, NULL);
        if (cal.ran)
            ui_pill(body, cal.err, UI_TONE_ERR);
        lv_obj_set_flex_grow(ui_button(act, "Run check", UI_PRIMARY, on_run, NULL), 1);
        ui_load(scr);
        return;
    }

    lv_obj_t *t = ui_card(body);
    lv_obj_set_style_pad_row(t, 0, 0);
    ui_table_row(t, 5, (const char *[]){"Freq", "Meas |Z|", "Meas °", "Error %", "Status"}, COLS, F12, ui_c->dim);
    int first_fail = -1;
    for (int i = 0; i < DEV_NF; i++) {
        const dev_point_t *p = &cal.r.pt[i];
        char c[4][16];
        snprintf(c[0], 16, "%d kHz", dev_freq_khz[i]);
        if (p->status == DEV_NONE) {
            snprintf(c[1], 16, "-");
            snprintf(c[2], 16, "-");
            snprintf(c[3], 16, "off");
        } else {
            snprintf(c[1], 16, "%.1f", p->z);
            snprintf(c[2], 16, "%.2f", p->phase);
            snprintf(c[3], 16, "%+.2f", cal.r.err_pct[i]);
        }
        lv_obj_t *r = ui_table_row(t, 4, (const char *[]){c[0], c[1], c[2], c[3]}, COLS, F14, ui_c->text);
        lv_obj_t *st = ui_label(r, cal.r.pass[i] ? "Pass" : "Fail", F14, cal.r.pass[i] ? ui_c->ok : ui_c->err);
        lv_obj_set_width(st, LV_PCT(COLS[4]));
        if (!cal.r.pass[i] && first_fail < 0)
            first_fail = i;
    }

    lv_obj_set_flex_grow(ui_button(act, "Run again", UI_SECONDARY, on_run, NULL), 1);
    if (first_fail >= 0) {
        char m[80];
        snprintf(m, sizeof m, "! Failed at %d kHz: check the leads, or apply a correction",
                 dev_freq_khz[first_fail]);
        lv_obj_t *b = ui_pill(body, m, UI_TONE_ERR);
        lv_obj_set_width(b, LV_PCT(100));
        lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
        lv_obj_set_flex_grow(ui_button(act, "Apply correction", UI_PRIMARY, on_correct, NULL), 1);
    } else {
        ui_pill(body, LV_SYMBOL_OK " All frequencies pass. Scanning is enabled.", UI_TONE_OK);
        lv_obj_set_flex_grow(ui_button(act, "Done", UI_PRIMARY, on_home, NULL), 1);
    }
    ui_load(scr);
}

void ui_calibration_show(void)
{
    cal.ran = false;
    build();
}
