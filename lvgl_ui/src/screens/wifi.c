/* WiFi network list and password keyboard screens; backend is wifi.c */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "wifi.h"

static ui_show_fn back_fn;
static void (*connected_fn)(void);
static wifi_net_t nets[WIFI_MAX_NETS];
static int nnets;
static char message[300];
static wifi_net_t target;    /* network chosen on the list */
static lv_obj_t *pw_area;    /* password text area on the keyboard screen */

static void show_list(void);
static void show_keyboard(void);

/* ---- Scanning ---- */
static struct {
    wifi_net_t nets[WIFI_MAX_NETS];
    int n;
    char err[256];
} scan;

static void scan_work(void *arg)
{
    (void)arg;
    scan.n = wifi_scan(scan.nets, WIFI_MAX_NETS, scan.err, sizeof scan.err);
}

static void scan_done(void *arg)
{
    (void)arg;
    if (scan.n < 0) {
        snprintf(message, sizeof message, "%s", scan.err);
    } else {
        nnets = scan.n;
        memcpy(nets, scan.nets, sizeof nets);
        if (nnets)
            snprintf(message, sizeof message, "%d networks found", nnets);
        else
            snprintf(message, sizeof message, "No networks found");
    }
    show_list();
}

static void start_scan(void)
{
    ui_task_run("Scanning...", scan_work, scan_done, NULL);
}

void ui_wifi_show(ui_show_fn back, void (*on_connected)(void))
{
    back_fn = back;
    connected_fn = on_connected;
    nnets = 0;
    message[0] = '\0';
    show_list();
    start_scan();
}

/* ---- Connecting ---- */
static struct {
    char ssid[64];
    char password[128];
    char err[256];
    bool ok;
} conn;

static void connect_work(void *arg)
{
    (void)arg;
    conn.ok = wifi_connect(conn.ssid, conn.password, conn.err, sizeof conn.err);
    memset(conn.password, 0, sizeof conn.password);
}

static void connect_done(void *arg)
{
    (void)arg;
    if (conn.ok) {
        snprintf(message, sizeof message, "Connected to %s", conn.ssid);
        if (connected_fn)
            connected_fn();
        back_fn();
    } else {
        snprintf(message, sizeof message, "Failed: %s", conn.err);
        show_list();
    }
}

static void start_connect(const char *password)
{
    if (target.secure && strlen(password) > 0 && strlen(password) < 8) {
        snprintf(message, sizeof message, "Password must be at least 8 characters");
        show_list();
        return;
    }
    snprintf(conn.ssid, sizeof conn.ssid, "%s", target.ssid);
    snprintf(conn.password, sizeof conn.password, "%s", password);
    char text[100];
    snprintf(text, sizeof text, "Connecting to %s...", target.ssid);
    ui_task_run(text, connect_work, connect_done, NULL);
}

/* ---- Network list screen ---- */
static void on_back(lv_event_t *e)
{
    (void)e;
    back_fn();
}

static void on_rescan(lv_event_t *e)
{
    (void)e;
    start_scan();
}

static void on_pick(lv_event_t *e)
{
    target = nets[(intptr_t)lv_event_get_user_data(e)];
    if (target.secure)
        show_keyboard();
    else
        start_connect("");
}

static void show_list(void)
{
    int32_t h = lv_display_get_vertical_resolution(NULL);
    lv_obj_t *scr = ui_screen_create();
    lv_obj_t *head = ui_header(scr, "WiFi networks", NULL, on_back);
    ui_label(ui_header_icon(head, on_rescan), LV_SYMBOL_REFRESH, &lv_font_montserrat_20, ui_c->text);

    lv_obj_t *msg = ui_label(scr, message, &lv_font_montserrat_14, ui_c->dim);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_DOT);
    lv_obj_set_size(msg, LV_PCT(95), 36); /* up to two lines */
    lv_obj_set_pos(msg, 12, UI_HEAD + 6);

    /* Drag the list to scroll */
    lv_obj_t *list = lv_list_create(scr);
    lv_obj_set_size(list, LV_PCT(100), h - UI_HEAD - 46);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_set_style_pad_hor(list, 8, 0);
    for (int i = 0; i < nnets; i++) {
        lv_obj_t *b = lv_list_add_button(list, NULL, nets[i].ssid);
        lv_obj_set_style_bg_color(b, nets[i].in_use ? ui_c->primary_soft : ui_c->card, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_set_style_text_font(b, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(b, ui_c->text, 0);
        lv_obj_set_height(b, 40);
        ui_one_line(lv_obj_get_child(b, 0));
        char right[24];
        snprintf(right, sizeof right, "%d%%%s", nets[i].signal, nets[i].secure ? "  lock" : "");
        ui_label(b, right, &lv_font_montserrat_14, ui_c->dim);
        lv_obj_add_event_cb(b, on_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    ui_load(scr);
}

/* ---- Password keyboard screen ---- */
static void on_list(lv_event_t *e)
{
    (void)e;
    show_list();
}

static void on_connect(lv_event_t *e)
{
    (void)e;
    start_connect(lv_textarea_get_text(pw_area));
}

static void on_toggle_show(lv_event_t *e)
{
    lv_obj_t *label = lv_obj_get_child(lv_event_get_target(e), 0);
    bool hidden = lv_textarea_get_password_mode(pw_area);
    lv_textarea_set_password_mode(pw_area, !hidden);
    lv_label_set_text(label, hidden ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
}

static void show_keyboard(void)
{
    int32_t h = lv_display_get_vertical_resolution(NULL);
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, target.ssid, NULL, on_list);

    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), 48);
    lv_obj_set_pos(row, 0, UI_HEAD);
    lv_obj_set_style_pad_all(row, 4, 0);
    lv_obj_set_style_pad_column(row, 4, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    pw_area = lv_textarea_create(row);
    lv_textarea_set_one_line(pw_area, true);
    lv_textarea_set_password_mode(pw_area, true);
    lv_textarea_set_placeholder_text(pw_area, "Password");
    lv_obj_set_flex_grow(pw_area, 1);
    lv_obj_add_state(pw_area, LV_STATE_FOCUSED); /* show the cursor */

    lv_obj_t *eye = ui_button(row, LV_SYMBOL_EYE_OPEN, UI_SECONDARY, on_toggle_show, NULL);
    lv_obj_set_size(eye, 48, 40);
    lv_obj_t *go = ui_button(row, "Connect", UI_PRIMARY, on_connect, NULL);
    lv_obj_set_size(go, LV_SIZE_CONTENT, 40);

    lv_obj_t *kb = lv_keyboard_create(scr);
    lv_obj_set_size(kb, LV_PCT(100), h - UI_HEAD - 48);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(kb, pw_area);
    /* The keyboard's own OK key connects, its close key goes back */
    lv_obj_add_event_cb(kb, on_connect, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, on_list, LV_EVENT_CANCEL, NULL);
    ui_load(scr);
}
