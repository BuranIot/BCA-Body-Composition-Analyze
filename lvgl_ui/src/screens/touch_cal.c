/* Touch calibration: tap 5 crosses, fit raw -> pixel mapping, save it, then test */
#include <stdio.h>

#include "touch.h"
#include "ui.h"

#define MARGIN 30
#define NPOINTS 5
#define MAX_ERROR 20     /* pixels; worse fits are rejected */
#define DEBOUNCE_MS 400  /* ignore a bounce right after a tap */

static ui_show_fn back_fn;
static int pts[NPOINTS][2], raw[NPOINTS][2], nraw;
static uint32_t last_tap;
static char message[128];
static lv_obj_t *cross, *step_label, *msg_label, *dot;

static void start(void);

static void update_step(void)
{
    ui_cross_move(cross, pts[nraw][0], pts[nraw][1]);
    lv_label_set_text_fmt(step_label, "Tap the center of the cross (%d/%d)", nraw + 1, NPOINTS);
    lv_label_set_text(msg_label, message);
}

/* ---- Test screen ---- */
static void on_test_tap(lv_event_t *e)
{
    (void)e;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(dot, p.x - 6, p.y - 6);
}

static void on_redo(lv_event_t *e)
{
    (void)e;
    start();
}

static void on_done(lv_event_t *e)
{
    (void)e;
    back_fn();
}

static void show_test(void *arg)
{
    (void)arg;
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Test touch", NULL, NULL);
    lv_obj_t *msg = ui_label(scr, message, &lv_font_montserrat_14, ui_c->dim);
    lv_obj_set_width(msg, w - 40);
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(msg, LV_ALIGN_TOP_MID, 0, UI_HEAD + 12);
    /* Reference crosses to tap on, clear of the header and buttons */
    int ref[3][2] = {{MARGIN, h / 2}, {w / 2, h / 2}, {w - 1 - MARGIN, h / 2}};
    for (int i = 0; i < 3; i++)
        ui_cross_move(ui_cross(scr, 8, ui_c->dim), ref[i][0], ref[i][1]);

    dot = lv_obj_create(scr);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 12, 12);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(0xffdc00), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);

    int32_t bw = (w - 24) / 2;
    lv_obj_t *redo = ui_button(scr, "Redo", UI_SECONDARY, on_redo, NULL);
    lv_obj_set_size(redo, bw, 44);
    lv_obj_align(redo, LV_ALIGN_BOTTOM_LEFT, 8, -6);
    lv_obj_t *done = ui_button(scr, "Done", UI_PRIMARY, on_done, NULL);
    lv_obj_set_size(done, bw, 44);
    lv_obj_align(done, LV_ALIGN_BOTTOM_RIGHT, -8, -6);

    lv_obj_add_event_cb(scr, on_test_tap, LV_EVENT_PRESSED, NULL);
    ui_load(scr);
}

/* ---- Collecting taps ---- */
static void on_raw(int rx, int ry)
{
    if (lv_tick_elaps(last_tap) < DEBOUNCE_MS)
        return;
    last_tap = lv_tick_get();
    raw[nraw][0] = rx;
    raw[nraw][1] = ry;
    if (++nraw < NPOINTS) {
        message[0] = '\0';
        update_step();
        return;
    }
    double c[6], err = 0;
    bool fitted = touch_fit(raw, pts, NPOINTS, c, &err);
    if (!fitted || err > MAX_ERROR) {
        if (fitted)
            snprintf(message, sizeof message, "Failed: taps off by %.0fpx. Try again.", err);
        else
            snprintf(message, sizeof message, "Failed: taps too close together. Try again.");
        nraw = 0;
        update_step();
        return;
    }
    touch_set_raw_cb(NULL);
    if (touch_set_calibration(c))
        snprintf(message, sizeof message, "Saved (error %.0fpx). Tap anywhere to test.", err);
    else
        snprintf(message, sizeof message, "Could not save calibration.json (run as root). "
                                          "Using it until restart.");
    /* Switch screens outside the input read that called us */
    lv_async_call(show_test, NULL);
}

static void start(void)
{
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    int p[NPOINTS][2] = {{MARGIN, MARGIN}, {w - 1 - MARGIN, MARGIN},
                         {w - 1 - MARGIN, h - 1 - MARGIN}, {MARGIN, h - 1 - MARGIN},
                         {w / 2, h / 2}};
    for (int i = 0; i < NPOINTS; i++) {
        pts[i][0] = p[i][0];
        pts[i][1] = p[i][1];
    }
    nraw = 0;
    message[0] = '\0';
    last_tap = lv_tick_get(); /* also skips the tap that opened this screen */

    lv_obj_t *scr = ui_screen_create();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    cross = ui_cross(scr, 14, lv_color_hex(0xffdc00));
    step_label = ui_label(scr, "", &lv_font_montserrat_16, lv_color_white());
    lv_obj_align(step_label, LV_ALIGN_CENTER, 0, 40);
    msg_label = ui_label(scr, "", &lv_font_montserrat_16, lv_color_hex(0xff7878));
    lv_obj_set_width(msg_label, w - 60);
    lv_obj_set_style_text_align(msg_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(msg_label, LV_ALIGN_CENTER, 0, 80);
    update_step();
    ui_load(scr);
    touch_set_raw_cb(on_raw);
}

void ui_calibrate_show(ui_show_fn back)
{
    back_fn = back;
    start();
}
