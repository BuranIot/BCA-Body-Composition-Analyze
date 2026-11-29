/* Touch input for LVGL: median-filtered presses, affine calibration loaded from
 * calibration.json, and a raw mode used by the calibration screen. */
#ifndef TOUCH_H
#define TOUCH_H

#include <stdbool.h>

#include "lvgl.h"

/* Called on every LVGL input read; the platform reads its device and reports
 * through touch_sample() / touch_release(). */
typedef void (*touch_poll_fn)(void);

/* cal_path: calibration file to load and save, or NULL to keep it in memory.
 * identity: with no calibration, raw values are already pixels (simulator);
 * otherwise the built-in XPT2046 defaults are used. */
lv_indev_t *touch_init(touch_poll_fn poll, const char *cal_path, bool identity);

/* Platform side: one reading while the finger is down / the finger lifted. */
void touch_sample(int rx, int ry);
void touch_release(void);

/* While set, each finished press goes to cb as raw values and LVGL sees no
 * touches. Pass NULL to return to normal input. */
void touch_set_raw_cb(void (*cb)(int rx, int ry));

/* px = c0*rx + c1*ry + c2, py = c3*rx + c4*ry + c5 */
void touch_apply(const double c[6], double rx, double ry, double *px, double *py);

/* Least squares fit of n raw readings to n target pixels. Returns false if
 * the points are degenerate. max_err gets the worst residual in pixels. */
bool touch_fit(const int raw[][2], const int pts[][2], int n, double c[6], double *max_err);

/* Use c from now on and save it to cal_path (if any). Returns false if saving failed. */
bool touch_set_calibration(const double c[6]);

#endif
