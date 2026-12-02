/* Step 1: subject name, sex, age, height, weight. Numbers come from the
 * on-screen keypad, the name from a pop-up keyboard. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "ui.h"

enum { F_NAME, F_AGE, F_HEIGHT, F_WEIGHT, NFIELDS };

static lv_obj_t *field[NFIELDS], *sex_dd, *place_dd, *kb, *err_label;
static int active = F_AGE;

static void focus(int f)
{
    for (int i = 0; i < NFIELDS; i++)
        lv_obj_remove_state(field[i], LV_STATE_FOCUSED);
    lv_obj_add_state(field[f], LV_STATE_FOCUSED);
    active = f;
    if (f == F_NAME)
        lv_obj_remove_flag(kb, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
}

static void on_field(lv_event_t *e)
{
    focus((int)(intptr_t)lv_event_get_user_data(e));
}

static void on_kb_close(lv_event_t *e)
{
    (void)e;
    focus(F_AGE);
}

static void on_keypad(lv_event_t *e)
{
    lv_obj_t *m = lv_event_get_target(e);
    const char *t = lv_buttonmatrix_get_button_text(m, lv_buttonmatrix_get_selected_button(m));
    if (!t || active == F_NAME)
        return;
    if (!strcmp(t, LV_SYMBOL_BACKSPACE))
        lv_textarea_delete_char(field[active]);
    else
        lv_textarea_add_text(field[active], t);
}

static bool num_in(int f, double lo, double hi, double *out, const char *what)
{
    const char *s = lv_textarea_get_text(field[f]);
    char *end;
    *out = strtod(s, &end);
    if (!*s || *end || *out < lo || *out > hi) {
        lv_label_set_text_fmt(err_label, "%s must be %g-%g", what, lo, hi);
        focus(f);
        return false;
    }
    return true;
}

static void on_continue(lv_event_t *e)
{
    (void)e;
    subject_t s = {0};
    snprintf(s.name, sizeof s.name, "%s", lv_textarea_get_text(field[F_NAME]));
    for (char *c = s.name; *c; c++)
        if (*c == ',' || *c == '"' || *c == '\\')
            *c = ' '; /* names end up in JSON and CSV */
    if (!s.name[0] || s.name[strspn(s.name, " ")] == '\0') {
        lv_label_set_text(err_label, "Enter a name");
        focus(F_NAME);
        return;
    }
    double age;
    if (!num_in(F_AGE, 10, 100, &age, "Age") ||
        !num_in(F_HEIGHT, 100, 230, &s.height_cm, "Height") ||
        !num_in(F_WEIGHT, 20, 250, &s.weight_kg, "Weight"))
        return;
    s.age = (int)age;
    s.male = lv_dropdown_get_selected(sex_dd) == 0;
    s.placement = (int)lv_dropdown_get_selected(place_dd);
    app_subject = s;
    ui_electrodes_show();
}

static void on_cancel(lv_event_t *e)
{
    (void)e;
    ui_home_show();
}

static lv_obj_t *make_field(lv_obj_t *parent, int f, const char *caption, const char *text)
{
    lv_obj_t *col = ui_col(parent);
    lv_obj_set_width(col, 1);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_style_pad_row(col, 2, 0);
    ui_caption(col, caption);
    lv_obj_t *ta = lv_textarea_create(col);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_text(ta, text);
    lv_obj_set_width(ta, LV_PCT(100));
    lv_obj_set_style_text_font(ta, F16, 0);
    lv_obj_set_style_pad_ver(ta, 7, 0);
    lv_obj_set_style_radius(ta, 8, 0);
    lv_obj_set_style_bg_color(ta, ui_c->card, 0);
    lv_obj_set_style_text_color(ta, ui_c->text, 0);
    lv_obj_set_style_border_color(ta, ui_c->border, 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_bg_color(ta, ui_c->primary_soft, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(ta, ui_c->primary, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ta, 2, LV_STATE_FOCUSED);
    if (f != F_NAME) {
        lv_textarea_set_accepted_chars(ta, "0123456789.");
        lv_textarea_set_max_length(ta, 5);
    } else {
        lv_textarea_set_max_length(ta, sizeof app_subject.name - 1);
    }
    lv_obj_remove_flag(ta, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_add_event_cb(ta, on_field, LV_EVENT_CLICKED, (void *)(intptr_t)f);
    field[f] = ta;
    return col;
}

void ui_subject_show(bool prefill)
{
    const subject_t *s = &app_subject;
    char age[8] = "", height[8] = "", weight[8] = "";
    if (prefill) {
        snprintf(age, sizeof age, "%d", s->age);
        snprintf(height, sizeof height, "%.0f", s->height_cm);
        snprintf(weight, sizeof weight, "%.1f", s->weight_kg);
    }

    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Subject details", "Step 1 of 4 • New measurement", on_cancel);
    lv_obj_t *body = ui_body(scr, true);
    lv_obj_t *cols = ui_row(body);
    lv_obj_set_flex_align(cols, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(cols, 10, 0);

    lv_obj_t *left = ui_col(cols);
    lv_obj_set_width(left, LV_PCT(57));
    lv_obj_set_style_pad_row(left, 8, 0);
    lv_obj_t *r1 = ui_row(left);
    make_field(r1, F_NAME, "Name", prefill ? s->name : "");
    lv_obj_t *sex = ui_col(r1);
    lv_obj_set_width(sex, 96);
    lv_obj_set_style_pad_row(sex, 2, 0);
    ui_caption(sex, "Sex");
    sex_dd = lv_dropdown_create(sex);
    lv_dropdown_set_options(sex_dd, "Male\nFemale");
    lv_dropdown_set_selected(sex_dd, prefill && !s->male);
    lv_obj_set_width(sex_dd, LV_PCT(100));
    lv_obj_set_style_text_font(sex_dd, F16, 0);
    lv_obj_t *r2 = ui_row(left);
    make_field(r2, F_AGE, "Age / y", age);
    make_field(r2, F_HEIGHT, "Height / cm", height);
    make_field(r2, F_WEIGHT, "Weight / kg", weight);
    lv_obj_t *r3 = ui_row(left);
    lv_obj_set_flex_align(r3, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_caption(r3, "Electrodes");
    place_dd = lv_dropdown_create(r3);
    lv_dropdown_set_options(place_dd, "Finger - finger\nWrist - ankle\nHand grip");
    lv_dropdown_set_selected(place_dd, prefill ? s->placement : PLACE_FINGER);
    lv_obj_set_flex_grow(place_dd, 1);
    lv_obj_set_style_text_font(place_dd, F14, 0);
    ui_label(left, "Used for research estimates only.\nCheck details before continuing.", F12, ui_c->dim);
    err_label = ui_label(left, "", F14, ui_c->err);

    static const char *map[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n",
                                ".", "0", LV_SYMBOL_BACKSPACE, ""};
    lv_obj_t *pad = lv_buttonmatrix_create(cols);
    lv_buttonmatrix_set_map(pad, map);
    lv_obj_set_height(pad, 4 * 42);
    lv_obj_set_flex_grow(pad, 1);
    lv_obj_set_style_bg_opa(pad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pad, 0, 0);
    lv_obj_set_style_pad_all(pad, 0, 0);
    lv_obj_set_style_pad_gap(pad, 6, 0);
    lv_obj_set_style_bg_color(pad, ui_c->card, LV_PART_ITEMS);
    lv_obj_set_style_text_color(pad, ui_c->text, LV_PART_ITEMS);
    lv_obj_set_style_text_font(pad, F20, LV_PART_ITEMS);
    lv_obj_set_style_border_color(pad, ui_c->border, LV_PART_ITEMS);
    lv_obj_set_style_border_width(pad, 1, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(pad, 0, LV_PART_ITEMS);
    lv_obj_set_style_radius(pad, 8, LV_PART_ITEMS);
    lv_obj_add_event_cb(pad, on_keypad, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *act = ui_actions(scr);
    lv_obj_set_flex_grow(ui_button(act, "Cancel", UI_SECONDARY, on_cancel, NULL), 1);
    lv_obj_set_flex_grow(ui_button(act, "Continue", UI_PRIMARY, on_continue, NULL), 2);

    /* Name keyboard, shown only while the name field is active */
    kb = lv_keyboard_create(scr);
    lv_obj_set_height(kb, lv_display_get_vertical_resolution(NULL) - UI_HEAD - 70);
    lv_keyboard_set_textarea(kb, field[F_NAME]);
    lv_obj_add_event_cb(kb, on_kb_close, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, on_kb_close, LV_EVENT_CANCEL, NULL);

    focus(prefill ? F_WEIGHT : F_NAME);
    ui_load(scr);
}
