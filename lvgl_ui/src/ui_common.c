#include "ui.h"

#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

#define HEX(c) LV_COLOR_MAKE(((c) >> 16) & 0xff, ((c) >> 8) & 0xff, (c) & 0xff)

/* Colors picked from the Figma light/dark frames */
static const ui_palette_t light = {
    .bg = HEX(0xeff3f3), .card = HEX(0xffffff), .border = HEX(0xdbe3e5),
    .text = HEX(0x1b2a33), .dim = HEX(0x5c6b73),
    .primary = HEX(0x007c80), .on_primary = HEX(0xffffff), .primary_soft = HEX(0xdff1f1),
    .ok = HEX(0x217346), .ok_soft = HEX(0xe5f3ea),
    .warn = HEX(0x8a5700), .warn_soft = HEX(0xfdf1d8),
    .err = HEX(0xb3373a), .err_soft = HEX(0xfbe7e7),
    .dis = HEX(0xd5dfe1), .on_dis = HEX(0x7b8a91),
};
static const ui_palette_t dark = {
    .bg = HEX(0x121c21), .card = HEX(0x1b272d), .border = HEX(0x2e3d44),
    .text = HEX(0xe7eff1), .dim = HEX(0x93a4ac),
    .primary = HEX(0x4fd3dc), .on_primary = HEX(0x0e1a1f), .primary_soft = HEX(0x1d3a3f),
    .ok = HEX(0x63cf8c), .ok_soft = HEX(0x1d3328),
    .warn = HEX(0xf0b354), .warn_soft = HEX(0x3a2f1a),
    .err = HEX(0xf07b7b), .err_soft = HEX(0x3d2328),
    .dis = HEX(0x34464e), .on_dis = HEX(0x8b9ea6),
};
const ui_palette_t *ui_c = &light;

/* ---- Theme + clock ---- */
static lv_obj_t *clock_label;

static void clock_tick(lv_timer_t *t)
{
    (void)t;
    if (!clock_label)
        return;
    char buf[8];
    time_t now = time(NULL);
    strftime(buf, sizeof buf, "%H:%M", localtime(&now));
    lv_label_set_text(clock_label, buf);
}

void ui_theme_apply(bool is_dark)
{
    ui_c = is_dark ? &dark : &light;
    lv_display_t *d = lv_display_get_default();
    lv_display_set_theme(d, lv_theme_default_init(d, ui_c->primary, ui_c->primary, is_dark, F14));
}

void ui_init(bool is_dark)
{
    ui_theme_apply(is_dark);
    lv_timer_create(clock_tick, 1000, NULL);
}

lv_obj_t *ui_screen_create(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, ui_c->bg, 0);
    lv_obj_set_style_text_color(scr, ui_c->text, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

void ui_load(lv_obj_t *scr)
{
    lv_obj_t *old = lv_screen_active();
    lv_screen_load(scr);
    /* Async: we are usually inside an event of a button on the old screen */
    if (old && old != scr)
        lv_obj_delete_async(old);
}

/* ---- Small builders ---- */
static lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *ui_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

void ui_one_line(lv_obj_t *label)
{
    /* LONG_DOT only shortens text when the height is fixed */
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_height(label, lv_font_get_line_height(lv_obj_get_style_text_font(label, 0)));
}

lv_obj_t *ui_caption(lv_obj_t *parent, const char *text)
{
    return ui_label(parent, text, F12, ui_c->dim);
}

lv_obj_t *ui_row(lv_obj_t *parent)
{
    lv_obj_t *r = box(parent);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 6, 0);
    return r;
}

lv_obj_t *ui_col(lv_obj_t *parent)
{
    lv_obj_t *c = box(parent);
    lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 4, 0);
    return c;
}

lv_obj_t *ui_card(lv_obj_t *parent)
{
    lv_obj_t *c = ui_col(parent);
    lv_obj_set_style_bg_color(c, ui_c->card, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(c, ui_c->border, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_radius(c, 8, 0);
    lv_obj_set_style_pad_all(c, 8, 0);
    return c;
}

lv_obj_t *ui_body(lv_obj_t *scr, bool has_actions)
{
    lv_obj_t *b = ui_col(scr);
    lv_obj_add_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(b, LV_DIR_VER);
    lv_obj_set_y(b, UI_HEAD);
    lv_obj_set_height(b, lv_display_get_vertical_resolution(NULL) - UI_HEAD -
                             (has_actions ? UI_ACT : 0));
    lv_obj_set_style_pad_all(b, 8, 0);
    lv_obj_set_style_pad_row(b, 6, 0);
    return b;
}

lv_obj_t *ui_actions(lv_obj_t *scr)
{
    lv_obj_t *a = ui_row(scr);
    lv_obj_set_height(a, UI_ACT);
    lv_obj_align(a, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_pad_hor(a, 8, 0);
    lv_obj_set_style_pad_bottom(a, 6, 0);
    lv_obj_set_style_pad_column(a, 8, 0);
    return a;
}

lv_obj_t *ui_button(lv_obj_t *parent, const char *text, ui_btn_kind_t kind,
                    lv_event_cb_t cb, void *user_data)
{
    const ui_palette_t *c = ui_c;
    lv_color_t bg = kind == UI_PRIMARY ? c->primary : kind == UI_DANGER ? c->err_soft : c->card;
    lv_color_t fg = kind == UI_PRIMARY ? c->on_primary : kind == UI_DANGER ? c->err : c->text;
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_height(b, UI_BTN_H);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, bg, 0);
    lv_obj_set_style_text_color(b, fg, 0);
    lv_obj_set_style_border_width(b, kind == UI_SECONDARY ? 1 : 0, 0);
    lv_obj_set_style_border_color(b, c->border, 0);
    lv_obj_set_style_bg_color(b, c->dis, LV_STATE_DISABLED);
    lv_obj_set_style_text_color(b, c->on_dis, LV_STATE_DISABLED);
    lv_obj_set_style_border_width(b, 0, LV_STATE_DISABLED);
    lv_obj_set_style_pad_hor(b, 8, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, F16, 0);
    lv_obj_center(l);
    if (cb)
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user_data);
    return b;
}

void ui_button_set_text(lv_obj_t *btn, const char *text)
{
    lv_label_set_text(lv_obj_get_child(btn, 0), text);
}

lv_color_t ui_tone_color(ui_tone_t t)
{
    return t == UI_TONE_OK ? ui_c->ok : t == UI_TONE_WARN ? ui_c->warn
                         : t == UI_TONE_ERR  ? ui_c->err : ui_c->primary;
}

void ui_pill_set(lv_obj_t *p, const char *text, ui_tone_t t)
{
    lv_color_t soft = t == UI_TONE_OK ? ui_c->ok_soft : t == UI_TONE_WARN ? ui_c->warn_soft
                    : t == UI_TONE_ERR ? ui_c->err_soft : ui_c->primary_soft;
    lv_label_set_text(p, text);
    lv_obj_set_style_bg_color(p, soft, 0);
    lv_obj_set_style_text_color(p, ui_tone_color(t), 0);
}

lv_obj_t *ui_pill(lv_obj_t *parent, const char *text, ui_tone_t t)
{
    lv_obj_t *p = ui_label(parent, "", F14, ui_c->text);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(p, 6, 0);
    lv_obj_set_style_pad_hor(p, 8, 0);
    lv_obj_set_style_pad_ver(p, 3, 0);
    ui_pill_set(p, text, t);
    return p;
}

lv_obj_t *ui_table_row(lv_obj_t *parent, int n, const char *const cells[], const int pct[],
                       const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *r = ui_row(parent);
    lv_obj_set_style_pad_column(r, 0, 0);
    lv_obj_set_style_pad_ver(r, 4, 0);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(r, ui_c->border, 0);
    lv_obj_set_style_border_width(r, 1, 0);
    for (int i = 0; i < n; i++) {
        lv_obj_t *l = ui_label(r, cells[i], font, color);
        lv_obj_set_width(l, LV_PCT(pct[i]));
        ui_one_line(l);
    }
    return r;
}

void ui_toast(const char *text)
{
    lv_obj_t *t = ui_label(lv_layer_top(), text, F14, ui_c->on_primary);
    lv_obj_set_style_bg_color(t, ui_c->text, 0);
    lv_obj_set_style_text_color(t, ui_c->bg, 0);
    lv_obj_set_style_bg_opa(t, LV_OPA_90, 0);
    lv_obj_set_style_radius(t, 8, 0);
    lv_obj_set_style_pad_all(t, 10, 0);
    lv_obj_set_width(t, LV_PCT(90));
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    lv_obj_align(t, LV_ALIGN_BOTTOM_MID, 0, -UI_ACT - 4);
    lv_obj_delete_delayed(t, 2500);
}

/* ---- Header ---- */
static void on_clock_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == clock_label)
        clock_label = NULL;
}

lv_obj_t *ui_header(lv_obj_t *scr, const char *title, const char *sub, lv_event_cb_t back_cb)
{
    lv_obj_t *h = ui_row(scr);
    lv_obj_set_height(h, UI_HEAD);
    lv_obj_set_style_bg_color(h, ui_c->card, 0);
    lv_obj_set_style_bg_opa(h, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(h, 6, 0);
    lv_obj_set_style_pad_column(h, 8, 0);
    if (back_cb) {
        lv_obj_t *back = ui_button(h, LV_SYMBOL_LEFT, UI_SECONDARY, back_cb, NULL);
        lv_obj_set_size(back, 40, 36);
    } else {
        lv_obj_set_style_pad_left(h, 10, 0);
    }
    lv_obj_t *col = ui_col(h);
    lv_obj_set_style_pad_row(col, 0, 0);
    lv_obj_set_width(col, 1);
    lv_obj_set_flex_grow(col, 1);
    ui_one_line(ui_label(col, title, F20, ui_c->text));
    if (sub)
        ui_one_line(ui_label(col, sub, F12, ui_c->dim));

    clock_label = ui_label(h, "", F16, ui_c->text);
    lv_obj_set_style_pad_right(clock_label, 6, 0);
    lv_obj_add_event_cb(clock_label, on_clock_deleted, LV_EVENT_DELETE, NULL);
    clock_tick(NULL);
    return h;
}

lv_obj_t *ui_header_icon(lv_obj_t *header, lv_event_cb_t cb)
{
    lv_obj_t *icon = box(header);
    lv_obj_set_size(icon, 40, UI_HEAD);
    lv_obj_add_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(icon, ui_c->text, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(icon, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_layout(icon, LV_LAYOUT_FLEX);
    lv_obj_set_flex_align(icon, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(icon, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_move_to_index(icon, -2); /* keep the clock last */
    return icon;
}

/* ---- Crosshair ---- */
static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = box(parent);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

lv_obj_t *ui_cross(lv_obj_t *parent, int size, lv_color_t color)
{
    lv_obj_t *c = plain(parent);
    lv_obj_set_size(c, 2 * size + 1, 2 * size + 1);
    lv_obj_t *h = plain(c), *v = plain(c), *ring = plain(c);
    lv_obj_set_size(h, 2 * size + 1, 2);
    lv_obj_set_size(v, 2, 2 * size + 1);
    lv_obj_set_size(ring, size + 1, size + 1);
    for (lv_obj_t **p = (lv_obj_t *[]){h, v, NULL}; *p; p++) {
        lv_obj_set_style_bg_color(*p, color, 0);
        lv_obj_set_style_bg_opa(*p, LV_OPA_COVER, 0);
        lv_obj_center(*p);
    }
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(ring, color, 0);
    lv_obj_set_style_border_width(ring, 1, 0);
    lv_obj_center(ring);
    return c;
}

void ui_cross_move(lv_obj_t *cross, int x, int y)
{
    lv_obj_set_pos(cross, x - lv_obj_get_width(cross) / 2, y - lv_obj_get_height(cross) / 2);
}

/* ---- Background tasks ---- */
static struct {
    void (*work)(void *);
    void (*done)(void *);
    void *arg;
    atomic_bool finished;
} task;
static lv_obj_t *overlay;

static void *task_thread(void *p)
{
    (void)p;
    task.work(task.arg);
    atomic_store(&task.finished, true);
    return NULL;
}

static void task_check(lv_timer_t *t)
{
    if (!atomic_load(&task.finished))
        return;
    lv_timer_delete(t);
    lv_obj_delete(overlay);
    overlay = NULL;
    if (task.done)
        task.done(task.arg);
}

bool ui_task_run(const char *text, void (*work)(void *), void (*done)(void *), void *arg)
{
    if (overlay)
        return false;
    /* Dim, tap-blocking layer above every screen */
    overlay = box(lv_layer_top());
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *card = ui_card(overlay);
    lv_obj_set_size(card, LV_PCT(90), 80);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(card);
    lv_obj_t *l = ui_label(card, text, F16, ui_c->text);
    ui_one_line(l);
    lv_obj_set_width(l, LV_PCT(100));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);

    task.work = work;
    task.done = done;
    task.arg = arg;
    atomic_store(&task.finished, false);
    pthread_t th;
    pthread_create(&th, NULL, task_thread, NULL);
    pthread_detach(th);
    lv_timer_create(task_check, 50, NULL);
    return true;
}
