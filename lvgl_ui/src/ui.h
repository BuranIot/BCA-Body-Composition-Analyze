/* Shared look (light/dark palette from the BIA Scan Figma), building blocks,
 * screen switching, background tasks, and the entry point of every screen. */
#ifndef UI_H
#define UI_H

#include <stdbool.h>

#include "lvgl.h"

#define UI_HEAD 44  /* header bar */
#define UI_ACT 52   /* bottom action bar */
#define UI_BTN_H 40 /* touch target */

#define F12 (&lv_font_montserrat_12)
#define F14 (&lv_font_montserrat_14)
#define F16 (&lv_font_montserrat_16)
#define F20 (&lv_font_montserrat_20)
#define F24 (&lv_font_montserrat_24)
#define F28 (&lv_font_montserrat_28)

typedef struct {
    lv_color_t bg, card, border, text, dim;
    lv_color_t primary, on_primary, primary_soft;       /* teal = action / data */
    lv_color_t ok, ok_soft, warn, warn_soft, err, err_soft; /* status only */
    lv_color_t dis, on_dis;                             /* disabled control */
} ui_palette_t;

extern const ui_palette_t *ui_c; /* current palette */

typedef enum { UI_PRIMARY, UI_SECONDARY, UI_DANGER } ui_btn_kind_t;
typedef enum { UI_TONE_OK, UI_TONE_WARN, UI_TONE_ERR, UI_TONE_INFO } ui_tone_t;

typedef void (*ui_show_fn)(void);

/* ---- ui_common.c ---- */
void ui_init(bool dark);         /* palette + clock; call once after the display exists */
void ui_theme_apply(bool dark);  /* takes effect on screens built afterwards */

lv_obj_t *ui_screen_create(void);
/* Show scr and delete the previous screen. */
void ui_load(lv_obj_t *scr);

/* Header: optional back button, title + subtitle, icons, clock. */
lv_obj_t *ui_header(lv_obj_t *scr, const char *title, const char *sub, lv_event_cb_t back_cb);
/* Empty clickable icon slot left of the clock; put a label or ui_cross() inside. */
lv_obj_t *ui_header_icon(lv_obj_t *header, lv_event_cb_t cb);

/* Scrolling column between the header and the action bar (if has_actions). */
lv_obj_t *ui_body(lv_obj_t *scr, bool has_actions);
/* Bottom row of buttons; give each button flex_grow 1. */
lv_obj_t *ui_actions(lv_obj_t *scr);
/* White rounded box, column layout, content height. */
lv_obj_t *ui_card(lv_obj_t *parent);
/* Invisible full-width box with row (or column) layout, content height. */
lv_obj_t *ui_row(lv_obj_t *parent);
lv_obj_t *ui_col(lv_obj_t *parent);

lv_obj_t *ui_button(lv_obj_t *parent, const char *text, ui_btn_kind_t kind,
                    lv_event_cb_t cb, void *user_data);
void ui_button_set_text(lv_obj_t *btn, const char *text);
lv_obj_t *ui_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color);
/* Keep a label on one line, ending in "..." when too long */
void ui_one_line(lv_obj_t *label);
/* Small all-caps style section title */
lv_obj_t *ui_caption(lv_obj_t *parent, const char *text);
/* Rounded status tag */
lv_obj_t *ui_pill(lv_obj_t *parent, const char *text, ui_tone_t tone);
void ui_pill_set(lv_obj_t *pill, const char *text, ui_tone_t tone);
lv_color_t ui_tone_color(ui_tone_t tone);
/* Table row: n labels with widths in percent; returns the row (labels are its children). */
lv_obj_t *ui_table_row(lv_obj_t *parent, int n, const char *const cells[], const int pct[],
                       const lv_font_t *font, lv_color_t color);
/* Message that disappears after 2.5 s */
void ui_toast(const char *text);

/* Crosshair of half-size `size`; ui_cross_move() puts its center at (x, y). */
lv_obj_t *ui_cross(lv_obj_t *parent, int size, lv_color_t color);
void ui_cross_move(lv_obj_t *cross, int x, int y);

/* Run work(arg) in a thread while showing `text` and blocking taps, then call
 * done(arg) on the LVGL thread. Returns false if a task is already running. */
bool ui_task_run(const char *text, void (*work)(void *), void (*done)(void *), void *arg);

/* ---- Screens (screens/) ---- */
void ui_home_show(void);
void ui_home_refresh_wifi(void);
void ui_new_measurement(bool prefill); /* checks device + calibration, then the subject form */
void ui_subject_show(bool prefill);    /* prefill from app_subject */
void ui_electrodes_show(void);
void ui_contact_show(void);
void ui_measuring_show(void);
void ui_results_show(bool saved);      /* shows app_record */
void ui_history_show(const char *name); /* NULL = latest subject */
void ui_calibration_show(void);
void ui_settings_show(void);
void ui_status_disconnected(const char *why);
void ui_status_needs_cal(void);
void ui_status_meas_error(const char *title, const char *detail, const char *progress);
void ui_wifi_show(ui_show_fn back, void (*on_connected)(void));
void ui_calibrate_show(ui_show_fn back); /* touch calibration */

#endif
