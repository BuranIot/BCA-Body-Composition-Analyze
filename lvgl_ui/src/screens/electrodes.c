/* Step 2: where the four electrodes go (finger-finger or wrist-ankle), and a short checklist */
#include "app.h"
#include "ui.h"

static lv_obj_t *shape(lv_obj_t *parent, int x, int y, int w, int h, int radius, lv_color_t c)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

/* Electrode dot with its name beside it */
static void electrode(lv_obj_t *parent, int x, int y, const char *name, bool label_left)
{
    shape(parent, x - 5, y - 5, 10, 10, LV_RADIUS_CIRCLE, ui_c->primary);
    lv_obj_t *l = ui_label(parent, name, F14, ui_c->primary);
    lv_obj_set_pos(l, label_left ? x - 30 : x + 10, y - 9);
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_subject_show(true);
}

static void on_next(lv_event_t *e)
{
    (void)e;
    ui_contact_show();
}

void ui_electrodes_show(void)
{
    bool wa = app_subject.placement == PLACE_WRIST_ANKLE;
    lv_obj_t *scr = ui_screen_create();
    ui_header(scr, "Electrode setup", wa ? "Step 2 of 4 • Wrist to ankle" : "Step 2 of 4 • Hand to hand", on_back);
    lv_obj_t *body = ui_body(scr, true);
    lv_obj_t *cols = ui_row(body);
    lv_obj_set_flex_align(cols, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(cols, 8, 0);

    lv_obj_t *fig = ui_card(cols);
    lv_obj_set_size(fig, 196, 196);
    ui_caption(fig, wa ? "LYING • RIGHT SIDE" : "SEATED • FRONT VIEW");
    lv_obj_t *d = lv_obj_create(fig);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, 178, 160);
    lv_color_t body_c = ui_c->dis;
    shape(d, 74, 0, 30, 30, LV_RADIUS_CIRCLE, body_c); /* head */
    if (wa) {
        /* Right side of the body (R side of the picture): hand + wrist, ankle + foot */
        shape(d, 64, 34, 50, 62, 12, body_c);  /* torso */
        shape(d, 44, 38, 16, 62, 8, body_c);   /* arms */
        shape(d, 118, 38, 16, 62, 8, body_c);
        shape(d, 66, 96, 18, 62, 8, body_c);   /* legs */
        shape(d, 94, 96, 18, 62, 8, body_c);
        electrode(d, 126, 88, "V+", false);    /* wrist */
        electrode(d, 126, 100, "I+", false);   /* back of hand */
        electrode(d, 103, 140, "V-", false);   /* ankle */
        electrode(d, 103, 152, "I-", false);   /* top of foot */
    } else {
        /* Seated subject, both hands on the device */
        shape(d, 64, 34, 50, 70, 12, body_c);  /* torso */
        shape(d, 44, 38, 16, 66, 8, body_c);   /* arms */
        shape(d, 118, 38, 16, 66, 8, body_c);
        shape(d, 40, 104, 98, 28, 8, ui_c->border); /* device on the lap */
        electrode(d, 52, 112, "I+", true);
        electrode(d, 52, 126, "V+", true);
        electrode(d, 126, 112, "I-", false);
        electrode(d, 126, 126, "V-", false);
    }
    lv_obj_t *lr = ui_label(d, "L", F12, ui_c->dim);
    lv_obj_set_pos(lr, 2, 40);
    lr = ui_label(d, "R", F12, ui_c->dim);
    lv_obj_set_pos(lr, 166, 40);

    lv_obj_t *list = ui_card(cols);
    lv_obj_set_width(list, 1);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_style_pad_row(list, 8, 0);
    ui_label(list, "Before you begin", F16, ui_c->text);
    static const char *finger[] = {
        "Sit and rest for 5 minutes",
        "Clean and dry fingertips",
        "Remove rings and watches",
        "Fingers on I pads, thumbs on V pads",
        "Keep arms away from the body",
    };
    static const char *wrist[] = {
        "Lie on your back for 5-10 minutes",
        "Clean skin, gel electrodes, right side",
        "I+ back of hand, V+ wrist",
        "V- ankle, I- top of foot (5 cm apart)",
        "Arms and legs apart, off metal",
    };
    static const char *grip[] = {
        "Sit and rest for 5 minutes",
        "Clean and dry both palms",
        "Remove rings and watches",
        "Fingers round I plates, palms on V plates",
        "Keep arms away from the body",
    };
    const char **steps = wa ? wrist : app_subject.placement == PLACE_HAND ? grip : finger;
    for (unsigned i = 0; i < 5; i++) {
        lv_obj_t *r = ui_row(list);
        ui_label(r, LV_SYMBOL_OK, F14, ui_c->primary);
        lv_obj_t *t = ui_label(r, steps[i], F14, ui_c->text);
        lv_obj_set_width(t, 1);
        lv_obj_set_flex_grow(t, 1);
        lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    }
    ui_label(body, "Current: I+ to I-    Voltage: V+ to V-", F12, ui_c->dim);

    lv_obj_t *act = ui_actions(scr);
    lv_obj_set_flex_grow(ui_button(act, "Check contact", UI_PRIMARY, on_next, NULL), 1);
    ui_load(scr);
}
