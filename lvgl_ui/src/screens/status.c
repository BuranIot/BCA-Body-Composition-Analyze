/* Blocking states with a recovery action: disconnected, needs calibration,
 * measurement interrupted */
#include <stdio.h>

#include "app.h"
#include "ui.h"

static void on_home(lv_event_t *e)
{
    (void)e;
    ui_home_show();
}

static void on_reconnect(lv_event_t *e)
{
    (void)e;
    ui_new_measurement(false);
}

static void on_settings(lv_event_t *e)
{
    (void)e;
    ui_settings_show();
}

static void on_calibration(lv_event_t *e)
{
    (void)e;
    ui_calibration_show();
}

static void on_recheck(lv_event_t *e)
{
    (void)e;
    ui_contact_show();
}

/* Card with a colored stripe on the left; returns the action bar */
static lv_obj_t *status_screen(const char *head, const char *sub, lv_color_t stripe,
                               const char *title, const char *const lines[], int n,
                               const char *note, lv_color_t note_color)
{
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, head, sub, on_home);
    lv_obj_t *body = ui_body(scr, true);
    lv_obj_t *c = ui_card(body);
    lv_obj_set_style_border_side(c, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(c, 5, 0);
    lv_obj_set_style_border_color(c, stripe, 0);
    lv_obj_set_style_pad_all(c, 12, 0);
    lv_obj_set_style_pad_row(c, 8, 0);
    ui_label(c, title, F24, ui_c->text);
    for (int i = 0; i < n; i++) {
        lv_obj_t *l = ui_label(c, lines[i], F14, ui_c->dim);
        lv_obj_set_width(l, LV_PCT(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    }
    if (note) {
        lv_obj_t *l = ui_label(c, note, F14, note_color);
        lv_obj_set_width(l, LV_PCT(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    }
    ui_load(scr);
    return ui_actions(scr);
}

void ui_status_disconnected(const char *why)
{
    char line[200];
    snprintf(line, sizeof line, "No response from the analyzer on %s.", app_settings.port);
    lv_obj_t *act = status_screen(
        "BIA Scan", "Device status", ui_c->err, "Device disconnected",
        (const char *[]){line, why, "Check power and the serial cable, then reconnect."}, 3,
        "No measurement can start until the device is connected.", ui_c->err);
    lv_obj_set_flex_grow(ui_button(act, "Reconnect device", UI_PRIMARY, on_reconnect, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Connection settings", UI_SECONDARY, on_settings, NULL), 1);
}

void ui_status_needs_cal(void)
{
    const char *why = app_settings.cal_time ? "The last reference check failed."
                                            : "No reference check has been run on this device.";
    lv_obj_t *act = status_screen(
        "BIA Scan", "Device status", ui_c->warn, "Calibration required",
        (const char *[]){why, "Disconnect the subject and connect the 1000 ohm reference."}, 2,
        "Scanning is unavailable until all frequency checks pass.", ui_c->warn);
    lv_obj_set_flex_grow(ui_button(act, "Open calibration", UI_PRIMARY, on_calibration, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Home", UI_SECONDARY, on_home, NULL), 1);
}

void ui_status_meas_error(const char *title, const char *detail, const char *progress)
{
    char who[160];
    snprintf(who, sizeof who, "%s • %s", app_subject.name, progress);
    lv_obj_t *act = status_screen(
        "Measurement interrupted", "Device status", ui_c->err, title,
        (const char *[]){"Keep the subject still and check electrode contact.",
                         "Return to contact check before repeating the scan.", who},
        3, detail, ui_c->err);
    lv_obj_set_flex_grow(ui_button(act, "Recheck contact", UI_PRIMARY, on_recheck, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Discard measurement", UI_SECONDARY, on_home, NULL), 1);
}
