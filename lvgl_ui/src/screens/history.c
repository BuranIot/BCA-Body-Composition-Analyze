/* Saved scans of one subject with body fat and weight trends */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "ui.h"

#define MAX_NAMES 50
#define TREND_N 10 /* last scans shown in the trend charts */

static char names[MAX_NAMES][32];
static int nnames;
static char subject[32];

static void on_home(lv_event_t *e)
{
    (void)e;
    ui_home_show();
}

static void on_new(lv_event_t *e)
{
    (void)e;
    ui_new_measurement(false);
}

static void on_pick(lv_event_t *e)
{
    uint32_t i = lv_dropdown_get_selected(lv_event_get_target(e));
    if (i < (uint32_t)nnames)
        ui_history_show(names[i]);
}

static void on_record(lv_event_t *e)
{
    app_record = *store_get((int)(intptr_t)lv_event_get_user_data(e));
    ui_results_show(true);
}

static void on_new_same(lv_event_t *e)
{
    (void)e;
    /* Start from this subject's latest details */
    for (int i = store_count() - 1; i >= 0; i--)
        if (!strcmp(store_get(i)->s.name, subject)) {
            app_subject = store_get(i)->s;
            break;
        }
    ui_new_measurement(true);
}

static void on_export(lv_event_t *e)
{
    (void)e;
    char path[96], msg[160];
    if (store_export(subject, path, sizeof path))
        snprintf(msg, sizeof msg, "Exported to %s", path);
    else
        snprintf(msg, sizeof msg, "Could not write %s", path);
    ui_toast(msg);
}

static void empty_state(void)
{
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Subject history", "No saved scans", on_home);
    lv_obj_t *body = ui_body(scr, true);
    lv_obj_t *c = ui_card(body);
    lv_obj_set_style_pad_all(c, 14, 0);
    lv_obj_set_style_pad_row(c, 8, 0);
    ui_label(c, "No measurements yet", F24, ui_c->text);
    ui_label(c, "Saved scans will appear here.\nStart the first measurement to build a trend.", F14, ui_c->dim);
    lv_obj_t *n = ui_label(c, "Body fat and weight trends appear after two saved scans.", F12, ui_c->dim);
    lv_obj_set_width(n, LV_PCT(100));
    lv_obj_set_style_bg_color(n, ui_c->bg, 0);
    lv_obj_set_style_bg_opa(n, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(n, 8, 0);
    lv_obj_set_style_radius(n, 6, 0);
    lv_obj_t *act = ui_actions(scr);
    lv_obj_set_flex_grow(ui_button(act, "New measurement", UI_PRIMARY, on_new, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Home", UI_SECONDARY, on_home, NULL), 1);
    ui_load(scr);
}

static void trend(lv_obj_t *parent, const char *title, const char *fmt, const int *idx, int n,
                  bool fat)
{
    lv_obj_t *c = ui_card(parent);
    lv_obj_t *head = ui_row(c);
    lv_obj_t *t = ui_label(head, title, F14, ui_c->dim);
    lv_obj_set_flex_grow(t, 1);
    double v[TREND_N], lo = 1e9, hi = -1e9;
    for (int i = 0; i < n; i++) {
        const record_t *r = store_get(idx[i]);
        v[i] = fat ? r->r.body_fat : r->s.weight_kg;
        lo = fmin(lo, v[i]);
        hi = fmax(hi, v[i]);
    }
    char last[24];
    snprintf(last, sizeof last, fmt, v[n - 1]);
    ui_label(head, last, F20, ui_c->text);
    if (n < 2) {
        ui_label(c, "Trend appears after two saved scans.", F12, ui_c->dim);
        return;
    }
    double margin = fmax((hi - lo) * 0.2, 0.5);
    lv_obj_t *ch = lv_chart_create(c);
    lv_obj_set_size(ch, LV_PCT(100), 58);
    lv_chart_set_point_count(ch, n);
    lv_chart_set_range(ch, LV_CHART_AXIS_PRIMARY_Y, (int32_t)((lo - margin) * 10),
                       (int32_t)((hi + margin) * 10));
    lv_chart_set_div_line_count(ch, 3, 0);
    lv_obj_set_style_bg_opa(ch, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ch, 0, 0);
    lv_obj_set_style_pad_all(ch, 4, 0);
    lv_obj_set_style_line_color(ch, ui_c->border, LV_PART_MAIN);
    lv_obj_set_style_width(ch, 6, LV_PART_INDICATOR);
    lv_obj_set_style_height(ch, 6, LV_PART_INDICATOR);
    lv_chart_series_t *s = lv_chart_add_series(ch, ui_c->primary, LV_CHART_AXIS_PRIMARY_Y);
    for (int i = 0; i < n; i++)
        lv_chart_set_next_value(ch, s, (int32_t)(v[i] * 10));
    char range[48], d0[16], d1[16];
    strftime(d0, sizeof d0, "%d %b", localtime(&store_get(idx[0])->time));
    strftime(d1, sizeof d1, "%d %b", localtime(&store_get(idx[n - 1])->time));
    snprintf(range, sizeof range, "%s  to  %s", d0, d1);
    ui_label(c, range, F12, ui_c->dim);
}

void ui_history_show(const char *name)
{
    store_refresh(); /* pick up scans saved since the last visit */
    int total = store_count();
    if (!total) {
        empty_state();
        return;
    }
    /* Subjects, most recent first */
    nnames = 0;
    for (int i = total - 1; i >= 0 && nnames < MAX_NAMES; i--) {
        const char *n = store_get(i)->s.name;
        int j = 0;
        while (j < nnames && strcmp(names[j], n))
            j++;
        if (j == nnames)
            snprintf(names[nnames++], sizeof names[0], "%s", n);
    }
    snprintf(subject, sizeof subject, "%s", name ? name : names[0]);

    int idx[TREND_N], ntrend = 0, count = 0;
    for (int i = 0; i < total; i++)
        if (!strcmp(store_get(i)->s.name, subject))
            count++;
    for (int i = 0, k = 0; i < total; i++)
        if (!strcmp(store_get(i)->s.name, subject) && k++ >= count - TREND_N)
            idx[ntrend++] = i;

    char sub[64];
    snprintf(sub, sizeof sub, "%d measurement%s • readings are illustrative", count, count == 1 ? "" : "s");
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Subject history", sub, on_home);
    lv_obj_t *body = ui_body(scr, true);
    lv_obj_t *cols = ui_row(body);
    lv_obj_set_flex_align(cols, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(cols, 8, 0);

    lv_obj_t *left = ui_col(cols);
    lv_obj_set_width(left, LV_PCT(45));
    lv_obj_set_style_pad_row(left, 6, 0);
    char opts[MAX_NAMES * 33] = "";
    int sel = 0;
    for (int i = 0; i < nnames; i++) {
        if (!strcmp(names[i], subject))
            sel = i;
        strcat(opts, names[i]);
        if (i + 1 < nnames)
            strcat(opts, "\n");
    }
    lv_obj_t *dd = lv_dropdown_create(left);
    lv_dropdown_set_options(dd, opts);
    lv_dropdown_set_selected(dd, sel);
    lv_obj_set_width(dd, LV_PCT(100));
    lv_obj_set_style_text_font(dd, F16, 0);
    lv_obj_add_event_cb(dd, on_pick, LV_EVENT_VALUE_CHANGED, NULL);
    ui_caption(left, "MEASUREMENTS");
    for (int i = total - 1; i >= 0; i--) {
        const record_t *r = store_get(i);
        if (strcmp(r->s.name, subject))
            continue;
        lv_obj_t *c = ui_card(left);
        lv_obj_set_style_pad_row(c, 0, 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(c, ui_c->primary_soft, LV_STATE_PRESSED);
        lv_obj_add_event_cb(c, on_record, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        char t[32], s[48];
        strftime(t, sizeof t, "%d %b • %H:%M", localtime(&r->time));
        snprintf(s, sizeof s, "%.1f%% body fat • %.1f kg", r->r.body_fat, r->s.weight_kg);
        ui_label(c, t, F14, ui_c->text);
        ui_label(c, s, F12, ui_c->dim);
    }

    lv_obj_t *right = ui_col(cols);
    lv_obj_set_width(right, 1);
    lv_obj_set_flex_grow(right, 1);
    lv_obj_set_style_pad_row(right, 6, 0);
    trend(right, "Body fat", "%.1f%%", idx, ntrend, true);
    trend(right, "Weight", "%.1f kg", idx, ntrend, false);

    lv_obj_t *act = ui_actions(scr);
    lv_obj_set_flex_grow(ui_button(act, "New measurement", UI_PRIMARY, on_new_same, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Export subject CSV", UI_SECONDARY, on_export, NULL), 1);
    ui_load(scr);
}
