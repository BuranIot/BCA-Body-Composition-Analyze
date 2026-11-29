/* Results of app_record: body composition cards, impedance table, Cole plot */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "ui.h"

#define ARC_N 40
#define PLOT_W 300
#define PLOT_H 84

static lv_obj_t *save_btn;
static bool saved, from_history;
static lv_point_precise_t arc[ARC_N];

static bool save(void)
{
    if (saved)
        return true;
    char err[160];
    if (!core_save_last(&app_record.id, err, sizeof err)) {
        ui_toast(err);
        return false;
    }
    saved = true;
    ui_button_set_text(save_btn, LV_SYMBOL_OK " Saved");
    lv_obj_add_state(save_btn, LV_STATE_DISABLED);
    return true;
}

static void on_save(lv_event_t *e)
{
    (void)e;
    if (save())
        ui_toast("Saved to history");
}

static void on_export(lv_event_t *e)
{
    (void)e;
    char path[96], msg[160];
    if (!save())
        return;
    if (store_export(app_record.s.name, path, sizeof path))
        snprintf(msg, sizeof msg, "Saved and exported to %s", path);
    else
        snprintf(msg, sizeof msg, "Could not write %s", path);
    ui_toast(msg);
}

static void on_repeat(lv_event_t *e)
{
    (void)e;
    app_subject = app_record.s;
    ui_contact_show();
}

static void on_back(lv_event_t *e)
{
    (void)e;
    if (from_history)
        ui_history_show(app_record.s.name);
    else
        ui_home_show();
}

static void metric(lv_obj_t *parent, const char *name, double v, const char *fmt, const char *unit)
{
    lv_obj_t *c = ui_card(parent);
    lv_obj_set_width(c, LV_PCT(32));
    lv_obj_set_style_pad_row(c, 0, 0);
    ui_caption(c, name);
    lv_obj_t *r = ui_row(c);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    char t[16];
    snprintf(t, sizeof t, fmt, v);
    ui_label(r, t, F24, ui_c->text);
    ui_label(r, unit, F12, ui_c->dim);
}

static lv_obj_t *dot(lv_obj_t *parent, int x, int y)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, 7, 7);
    lv_obj_set_pos(d, x - 3, y - 3);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, ui_c->primary, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    return d;
}

/* -Xc against R, with the circle through the three points */
static void cole_plot(lv_obj_t *card, const dev_point_t pt[DEV_NF])
{
    double x[DEV_NF], y[DEV_NF], xmin = 1e9, xmax = 0, ymax = 1;
    int n = 0;
    for (int i = 0; i < DEV_NF; i++) {
        if (pt[i].status == DEV_NONE)
            continue;
        x[n] = pt[i].r;
        y[n] = -pt[i].xc;
        xmin = fmin(xmin, x[n]);
        xmax = fmax(xmax, x[n]);
        ymax = fmax(ymax, y[n]);
        n++;
    }
    if (n < 2) {
        ui_label(card, "Needs at least two frequencies", F12, ui_c->dim);
        return;
    }
    double pad = (xmax - xmin) * 0.25 + 1;
    xmin -= pad;
    xmax += pad;
    ymax *= 1.4;

    lv_obj_t *area = lv_obj_create(card);
    lv_obj_remove_style_all(area);
    lv_obj_set_size(area, PLOT_W, PLOT_H);
    lv_obj_set_style_border_side(area, LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(area, ui_c->border, 0);
    lv_obj_set_style_border_width(area, 1, 0);
#define PX(v) ((int)(((v) - xmin) / (xmax - xmin) * PLOT_W))
#define PY(v) ((int)(PLOT_H - (v) / ymax * PLOT_H))

    if (n == 3) {
        double s1 = x[0] * x[0] + y[0] * y[0], s2 = x[1] * x[1] + y[1] * y[1],
               s3 = x[2] * x[2] + y[2] * y[2];
        double d = 2 * (x[0] * (y[1] - y[2]) + x[1] * (y[2] - y[0]) + x[2] * (y[0] - y[1]));
        if (fabs(d) > 1e-9) {
            double cx = (s1 * (y[1] - y[2]) + s2 * (y[2] - y[0]) + s3 * (y[0] - y[1])) / d;
            double cy = (s1 * (x[2] - x[1]) + s2 * (x[0] - x[2]) + s3 * (x[1] - x[0])) / d;
            double r2 = (x[0] - cx) * (x[0] - cx) + (y[0] - cy) * (y[0] - cy);
            int m = 0;
            for (int i = 0; i < ARC_N; i++) {
                double ax = xmin + (xmax - xmin) * i / (ARC_N - 1);
                double h = r2 - (ax - cx) * (ax - cx);
                double ay = h >= 0 ? cy + sqrt(h) : -1;
                if (ay >= 0 && ay <= ymax)
                    arc[m++] = (lv_point_precise_t){PX(ax), PY(ay)};
            }
            lv_obj_t *line = lv_line_create(area);
            lv_line_set_points(line, arc, m);
            lv_obj_set_style_line_color(line, ui_c->primary, 0);
            lv_obj_set_style_line_width(line, 2, 0);
        }
    }
    for (int i = 0; i < n; i++)
        dot(area, PX(x[i]), PY(y[i]));

    char t[48];
    snprintf(t, sizeof t, "R / ohm: %.0f - %.0f      -Xc up", xmin, xmax);
    ui_label(card, t, F12, ui_c->dim);
#undef PX
#undef PY
}

void ui_results_show(bool already_saved)
{
    const record_t *r = &app_record;
    saved = from_history = already_saved;

    char sub[256], when[32];
    strftime(when, sizeof when, "%d %b %Y %H:%M", localtime(&r->time));
    snprintf(sub, sizeof sub, "%s • %s, %d y • %.0f cm • %.1f kg • %s • %s", r->s.name,
             r->s.male ? "Male" : "Female", r->s.age, r->s.height_cm, r->s.weight_kg,
             r->s.wrist_ankle ? "wrist-ankle" : "finger-finger", when);
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Measurement results", sub, on_back);
    lv_obj_t *body = ui_body(scr, true);

    lv_obj_t *grid = ui_row(body);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(grid, 6, 0);
    lv_obj_set_style_pad_column(grid, 6, 0);
    metric(grid, "Body fat", r->r.body_fat, "%.1f", "%");
    metric(grid, "Fat-free mass", r->r.ffm, "%.1f", "kg");
    metric(grid, "Fat mass", r->r.fat_mass, "%.1f", "kg");
    metric(grid, "Skeletal muscle", r->r.muscle, "%.1f", "kg");
    metric(grid, "Total body water", r->r.tbw, "%.1f", "L");
    metric(grid, "Phase angle", r->r.phase, "%.1f", "°");
    metric(grid, "BMI", r->r.bmi, "%.1f", "kg/m2");

    lv_obj_t *bc = ui_card(body);
    lv_obj_set_flex_flow(bc, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bc, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bc, 8, 0);
    ui_label(bc, "Body fat  0", F12, ui_c->dim);
    lv_obj_t *bar = lv_bar_create(bc);
    lv_obj_set_height(bar, 8);
    lv_obj_set_flex_grow(bar, 1);
    lv_bar_set_range(bar, 0, 400);
    lv_bar_set_value(bar, (int32_t)(fmin(r->r.body_fat, 40) * 10), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, ui_c->dis, 0);
    lv_obj_set_style_bg_color(bar, ui_c->primary, LV_PART_INDICATOR);
    ui_label(bc, "40%", F12, ui_c->dim);
    lv_obj_t *il = ui_label(bc, "", F12, ui_c->primary);
    lv_label_set_text_fmt(il, "%.1f%% • illustrative", r->r.body_fat);

    static const int cols[] = {20, 20, 20, 20, 20};
    lv_obj_t *tc = ui_card(body);
    lv_obj_set_style_pad_row(tc, 0, 0);
    ui_table_row(tc, 5, (const char *[]){"Freq", "|Z| ohm", "Phase °", "R ohm", "Xc ohm"}, cols, F12, ui_c->dim);
    for (int i = 0; i < DEV_NF; i++) {
        const dev_point_t *p = &r->pt[i];
        char c[5][16];
        snprintf(c[0], 16, "%d kHz", dev_freq_khz[i]);
        if (p->status == DEV_NONE) {
            for (int j = 1; j < 5; j++)
                snprintf(c[j], 16, "-");
        } else {
            snprintf(c[1], 16, "%.1f", p->z);
            snprintf(c[2], 16, "%.1f", p->phase);
            snprintf(c[3], 16, "%.1f", p->r);
            snprintf(c[4], 16, "%.1f", p->xc);
        }
        ui_table_row(tc, 5, (const char *[]){c[0], c[1], c[2], c[3], c[4]}, cols, F14, ui_c->text);
    }

    lv_obj_t *cc = ui_card(body);
    ui_caption(cc, "COLE PLOT");
    cole_plot(cc, r->pt);
    ui_label(body, "Research prototype - illustrative readings, not a diagnosis.", F12, ui_c->dim);

    lv_obj_t *act = ui_actions(scr);
    save_btn = ui_button(act, saved ? LV_SYMBOL_OK " Saved" : "Save result", UI_PRIMARY, on_save, NULL);
    if (saved)
        lv_obj_add_state(save_btn, LV_STATE_DISABLED);
    lv_obj_set_flex_grow(save_btn, 1);
    lv_obj_set_flex_grow(ui_button(act, "Export CSV", UI_SECONDARY, on_export, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Repeat", UI_SECONDARY, on_repeat, NULL), 1);
    ui_load(scr);
}
