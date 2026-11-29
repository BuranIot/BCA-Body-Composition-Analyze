/* Step 4: mfbia-core sweeps the enabled frequencies; a timer polls its
 * progress, then opens Results or the error screen. */
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "ui.h"

static lv_obj_t *chip[DEV_NF], *chart, *wave_title, *acq_label, *bar, *prog_label, *pct_label,
    *cancel_btn;
static lv_chart_series_t *ser;
static lv_timer_t *timer;
static scan_poll_t sp;
static int shown_wave;
static bool done_fi[DEV_NF];

static void set_chip(int i, int cur)
{
    char t[32];
    snprintf(t, sizeof t, "%s %d kHz", !app_settings.freq_on[i] ? "-" : done_fi[i] ? LV_SYMBOL_OK
                                        : i == cur ? LV_SYMBOL_PLAY : "", dev_freq_khz[i]);
    lv_label_set_text(lv_obj_get_child(chip[i], 0), t);
    lv_obj_set_style_bg_color(chip[i], i == cur ? ui_c->primary_soft : ui_c->card, 0);
    lv_obj_set_style_text_color(chip[i], done_fi[i] ? ui_c->ok : i == cur ? ui_c->primary : ui_c->dim, 0);
}

static void finish(void)
{
    lv_timer_delete(timer);
    timer = NULL;
    if (sp.state == SCAN_CANCELLED) {
        ui_home_show();
        return;
    }
    if (sp.state == SCAN_DONE) {
        app_record = sp.rec;
        ui_results_show(false);
        return;
    }
    /* Error: the frequency after the last finished one failed */
    int fi = 0;
    while (fi < DEV_NF && (done_fi[fi] || !app_settings.freq_on[fi]))
        fi++;
    if (fi == DEV_NF)
        fi = 0;
    char title[64], prog[128] = "", *p = prog, detail[200];
    snprintf(title, sizeof title, "Scan failed at %d kHz", dev_freq_khz[fi]);
    for (int i = 0; i < DEV_NF; i++)
        p += snprintf(p, prog + sizeof prog - p, "%s%d kHz %s", i ? " / " : "", dev_freq_khz[i],
                      !app_settings.freq_on[i] ? "off" : done_fi[i] ? "complete"
                      : i == fi ? "failed" : "not started");
    snprintf(detail, sizeof detail, "%s. Acquisition stopped, no result saved.", sp.err);
    ui_status_meas_error(title, detail, prog);
}

static void poll(lv_timer_t *t)
{
    (void)t;
    if (!core_scan_poll(&sp)) {
        finish(); /* backend gone: sp.err says why */
        return;
    }
    /* Frequencies before `cur` are done (ndone counts enabled ones only) */
    int left = sp.ndone;
    for (int i = 0; i < DEV_NF; i++) {
        done_fi[i] = app_settings.freq_on[i] && left > 0;
        left -= app_settings.freq_on[i];
    }
    int cur = sp.state == SCAN_RUNNING ? sp.cur : -1;
    for (int i = 0; i < DEV_NF; i++)
        set_chip(i, cur);
    if (sp.wave_fi >= 0 && sp.wave_fi != shown_wave && sp.nwave > 0) {
        shown_wave = sp.wave_fi;
        lv_chart_set_point_count(chart, sp.nwave);
        for (int i = 0; i < sp.nwave; i++)
            lv_chart_set_value_by_id(chart, ser, i, (int32_t)(sp.wave[i] * 100));
        lv_chart_refresh(chart);
        lv_label_set_text_fmt(wave_title, "LAST SIGNAL • %d kHz • V1", dev_freq_khz[shown_wave]);
    }
    if (sp.state != SCAN_RUNNING) {
        finish();
        return;
    }
    if (cur >= 0 && cur < DEV_NF)
        lv_label_set_text_fmt(acq_label, "%d kHz", dev_freq_khz[cur]);
    int pct = sp.n ? 100 * sp.ndone / sp.n : 0;
    lv_bar_set_value(bar, pct, LV_ANIM_ON);
    lv_label_set_text_fmt(prog_label, "%d of %d frequencies", sp.ndone, sp.n);
    lv_label_set_text_fmt(pct_label, "%d%%", pct);
}

static void on_cancel(lv_event_t *e)
{
    (void)e;
    core_scan_cancel();
    lv_obj_add_state(cancel_btn, LV_STATE_DISABLED);
    ui_button_set_text(cancel_btn, "Stopping...");
}

void ui_measuring_show(void)
{
    if (timer)
        return; /* a scan is already running */
    char err[160];
    if (!core_scan_start(&app_subject, err, sizeof err)) {
        ui_status_disconnected(err);
        return;
    }

    char sub[80];
    snprintf(sub, sizeof sub, "Step 4 of 4 • %s • %s, %d y", app_subject.name,
             app_subject.male ? "Male" : "Female", app_subject.age);
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Measuring", sub, NULL);
    lv_obj_t *body = ui_body(scr, true);

    lv_obj_t *chips = ui_row(body);
    for (int i = 0; i < DEV_NF; i++) {
        chip[i] = ui_card(chips);
        lv_obj_set_size(chip[i], 1, 34);
        lv_obj_set_flex_grow(chip[i], 1);
        lv_obj_set_flex_align(chip[i], LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_ver(chip[i], 0, 0);
        ui_label(chip[i], "", F16, ui_c->dim);
    }

    lv_obj_t *mid = ui_row(body);
    lv_obj_set_style_pad_column(mid, 6, 0);
    lv_obj_t *wc = ui_card(mid);
    lv_obj_set_size(wc, LV_PCT(60), 128);
    wave_title = ui_caption(wc, "LIVE SIGNAL");
    chart = lv_chart_create(wc);
    lv_obj_set_size(chart, LV_PCT(100), 1);
    lv_obj_set_flex_grow(chart, 1);
    lv_chart_set_point_count(chart, DEV_WAVE_N);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, -110, 110);
    lv_chart_set_div_line_count(chart, 3, 6);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chart, 0, 0);
    lv_obj_set_style_pad_all(chart, 0, 0);
    lv_obj_set_style_line_color(chart, ui_c->border, LV_PART_MAIN);
    lv_obj_set_style_width(chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(chart, 0, LV_PART_INDICATOR);
    ser = lv_chart_add_series(chart, ui_c->primary, LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_value(chart, ser, LV_CHART_POINT_NONE);

    lv_obj_t *ic = ui_card(mid);
    lv_obj_set_size(ic, 1, 128);
    lv_obj_set_flex_grow(ic, 1);
    ui_label(ic, "Keep still", F20, ui_c->text);
    ui_label(ic, "Relax hands and arms.", F12, ui_c->dim);
    ui_caption(ic, "ACQUIRING");
    acq_label = ui_label(ic, "", F28, ui_c->text);

    lv_obj_t *pr = ui_col(body);
    bar = lv_bar_create(pr);
    lv_obj_set_size(bar, LV_PCT(100), 8);
    lv_obj_set_style_bg_color(bar, ui_c->dis, 0);
    lv_obj_set_style_bg_color(bar, ui_c->primary, LV_PART_INDICATOR);
    lv_obj_t *pl = ui_row(pr);
    prog_label = ui_label(pl, "", F12, ui_c->dim);
    lv_obj_set_flex_grow(prog_label, 1);
    pct_label = ui_label(pl, "", F12, ui_c->primary);

    lv_obj_t *act = ui_actions(scr);
    cancel_btn = ui_button(act, "Cancel measurement", UI_DANGER, on_cancel, NULL);
    lv_obj_set_flex_grow(cancel_btn, 1);
    ui_load(scr);

    shown_wave = -1;
    memset(done_fi, 0, sizeof done_fi);
    timer = lv_timer_create(poll, 150, NULL);
    poll(NULL);
}
