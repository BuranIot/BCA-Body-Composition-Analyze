/* Serial port, frequencies, theme, firmware, plus WiFi and touch calibration */
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "ui.h"

static const char *BAUDS = "9600\n19200\n38400\n57600\n115200\n230400\n460800\n921600";

static lv_obj_t *port_dd, *baud_dd, *freq_btn[DEV_NF], *light_btn, *dark_btn, *fw_label;
static struct {
    char port[64], fw[32], err[160];
    int baud;
    bool ok;
} test;

static void read_port(char *port, size_t sz, int *baud)
{
    char b[16];
    lv_dropdown_get_selected_str(port_dd, port, sz);
    lv_dropdown_get_selected_str(baud_dd, b, sizeof b);
    *baud = atoi(b);
}

static void test_work(void *arg)
{
    (void)arg;
    test.ok = core_connect(test.port, test.baud, test.fw, sizeof test.fw, test.err, sizeof test.err);
}

static void test_done(void *arg)
{
    (void)arg;
    char m[200];
    if (test.ok) {
        snprintf(app_firmware, sizeof app_firmware, "%s", test.fw);
        lv_label_set_text(fw_label, app_firmware);
        snprintf(m, sizeof m, LV_SYMBOL_OK " Analyzer answered on %s", test.port);
    } else {
        snprintf(m, sizeof m, "Failed: %s", test.err);
    }
    ui_toast(m);
}

static void on_test(lv_event_t *e)
{
    (void)e;
    read_port(test.port, sizeof test.port, &test.baud);
    ui_task_run("Testing connection...", test_work, test_done, NULL);
}

static void on_theme(lv_event_t *e)
{
    bool d = lv_event_get_target(e) == dark_btn;
    lv_obj_set_state(dark_btn, LV_STATE_CHECKED, d);
    lv_obj_set_state(light_btn, LV_STATE_CHECKED, !d);
}

static void on_save(lv_event_t *e)
{
    (void)e;
    settings_t *s = &app_settings;
    read_port(s->port, sizeof s->port, &s->baud);
    for (int i = 0; i < DEV_NF; i++)
        s->freq_on[i] = lv_obj_has_state(freq_btn[i], LV_STATE_CHECKED);
    bool dark = lv_obj_has_state(dark_btn, LV_STATE_CHECKED);
    bool changed = dark != s->dark;
    s->dark = dark;
    bool ok = store_save_settings();
    if (changed) {
        ui_theme_apply(dark);
        ui_settings_show(); /* rebuild in the new colors */
    }
    ui_toast(ok ? LV_SYMBOL_OK " Settings saved" : "Could not save: is mfbia-core running?");
}

static void on_home(lv_event_t *e)
{
    (void)e;
    ui_home_show();
}

static void on_wifi(lv_event_t *e)
{
    (void)e;
    ui_wifi_show(ui_settings_show, ui_home_refresh_wifi);
}

static void on_touch(lv_event_t *e)
{
    (void)e;
    ui_calibrate_show(ui_settings_show);
}

static lv_obj_t *toggle(lv_obj_t *parent, const char *text, bool on)
{
    lv_obj_t *b = ui_button(parent, text, UI_SECONDARY, NULL, NULL);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_style_bg_color(b, ui_c->primary, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(b, ui_c->on_primary, LV_STATE_CHECKED);
    lv_obj_set_style_border_width(b, 0, LV_STATE_CHECKED);
    lv_obj_set_state(b, LV_STATE_CHECKED, on);
    return b;
}

static lv_obj_t *dropdown(lv_obj_t *parent, const char *opts, const char *current)
{
    lv_obj_t *dd = lv_dropdown_create(parent);
    lv_dropdown_set_options(dd, opts);
    int32_t i = lv_dropdown_get_option_index(dd, current);
    lv_dropdown_set_selected(dd, i < 0 ? 0 : i);
    lv_obj_set_width(dd, LV_PCT(100));
    lv_obj_set_style_text_font(dd, F16, 0);
    return dd;
}

static lv_obj_t *section(lv_obj_t *parent, const char *caption)
{
    lv_obj_t *c = ui_col(parent);
    lv_obj_set_width(c, 1);
    lv_obj_set_flex_grow(c, 1);
    ui_caption(c, caption);
    return c;
}

void ui_settings_show(void)
{
    const settings_t *s = &app_settings;
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Settings", "Device connection and preferences", on_home);
    lv_obj_t *body = ui_body(scr, true);

    /* Serial ports present now, plus the saved one */
    char ports[512];
    snprintf(ports, sizeof ports, "%s", s->port);
    static const char *pats[] = {"/dev/serial[0-9]", "/dev/ttyUSB*", "/dev/ttyACM*", "/dev/ttyAMA[0-9]"};
    glob_t g = {0};
    for (int i = 0; i < 4; i++)
        glob(pats[i], i ? GLOB_APPEND : 0, NULL, &g);
    for (size_t i = 0; i < g.gl_pathc; i++)
        if (strcmp(g.gl_pathv[i], s->port) && strlen(ports) + strlen(g.gl_pathv[i]) + 2 < sizeof ports)
            strcat(strcat(ports, "\n"), g.gl_pathv[i]);
    globfree(&g);
    char baud[16];
    snprintf(baud, sizeof baud, "%d", s->baud);

    lv_obj_t *r1 = ui_row(body);
    port_dd = dropdown(section(r1, "Serial port"), ports, s->port);
    baud_dd = dropdown(section(r1, "Baud rate"), BAUDS, baud);

    lv_obj_t *r2 = ui_row(body);
    lv_obj_t *fr = ui_row(section(r2, "Frequencies / kHz"));
    for (int i = 0; i < DEV_NF; i++) {
        char t[8];
        snprintf(t, sizeof t, "%d", dev_freq_khz[i]);
        freq_btn[i] = toggle(fr, t, s->freq_on[i]);
    }
    lv_obj_add_state(freq_btn[1], LV_STATE_DISABLED); /* formulas need 50 kHz */
    lv_obj_t *th = ui_row(section(r2, "Theme"));
    light_btn = toggle(th, "Light", !s->dark);
    dark_btn = toggle(th, "Dark", s->dark);
    lv_obj_remove_flag(light_btn, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_remove_flag(dark_btn, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_add_event_cb(light_btn, on_theme, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(dark_btn, on_theme, LV_EVENT_CLICKED, NULL);

    lv_obj_t *r3 = ui_row(body);
    lv_obj_t *fw = ui_card(r3);
    lv_obj_set_width(fw, 1);
    lv_obj_set_flex_grow(fw, 1);
    ui_caption(fw, "ANALYZER FIRMWARE");
    fw_label = ui_label(fw, app_firmware, F20, ui_c->text);
    lv_obj_t *more = ui_col(r3);
    lv_obj_set_width(more, 1);
    lv_obj_set_flex_grow(more, 1);
    lv_obj_set_style_pad_row(more, 6, 0);
    lv_obj_set_width(ui_button(more, LV_SYMBOL_WIFI "  WiFi", UI_SECONDARY, on_wifi, NULL), LV_PCT(100));
    lv_obj_set_width(ui_button(more, "Touch calibration", UI_SECONDARY, on_touch, NULL), LV_PCT(100));
    ui_label(body, "Changes apply to the next scan. Metric units only.", F12, ui_c->dim);

    lv_obj_t *act = ui_actions(scr);
    lv_obj_set_flex_grow(ui_button(act, "Test connection", UI_SECONDARY, on_test, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Save settings", UI_PRIMARY, on_save, NULL), 1);
    ui_load(scr);
}
