#include "touch.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Default calibration (no calibration.json yet), same as screentest.py */
#define X_MIN 250
#define X_MAX 3910
#define Y_MIN 265
#define Y_MAX 3875
#define SWAP_XY 1
#define INVERT_X 1
#define INVERT_Y 0

#define MAX_SAMPLES 128
#define MIN_PRESS_SAMPLES 3 /* readings before a press is shown to LVGL */

static touch_poll_fn poll_source;
static const char *cal_file;
static bool identity_default;
static double cal[6];
static bool have_cal;
static void (*raw_cb)(int, int);

static int xs[MAX_SAMPLES], ys[MAX_SAMPLES], nsamples;
static bool down;           /* finger currently on the panel */
static bool press_reported; /* LVGL has been told about this press */
static bool click_pending;  /* short tap ended before LVGL saw it */
static lv_point_t point;

static int cmp_int(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

static int median(const int *v, int n)
{
    int tmp[MAX_SAMPLES];
    memcpy(tmp, v, n * sizeof *v);
    qsort(tmp, n, sizeof *tmp, cmp_int);
    return tmp[n / 2];
}

void touch_apply(const double c[6], double rx, double ry, double *px, double *py)
{
    *px = c[0] * rx + c[1] * ry + c[2];
    *py = c[3] * rx + c[4] * ry + c[5];
}

static lv_point_t map_point(int rx, int ry)
{
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    double px, py;
    if (have_cal) {
        touch_apply(cal, rx, ry, &px, &py);
    } else if (identity_default) {
        px = rx;
        py = ry;
    } else {
        if (SWAP_XY) {
            int t = rx;
            rx = ry;
            ry = t;
        }
        px = (double)(rx - X_MIN) * (w - 1) / (X_MAX - X_MIN);
        py = (double)(ry - Y_MIN) * (h - 1) / (Y_MAX - Y_MIN);
        if (INVERT_X)
            px = w - 1 - px;
        if (INVERT_Y)
            py = h - 1 - py;
    }
    lv_point_t p = {(int32_t)lround(px), (int32_t)lround(py)};
    p.x = p.x < 0 ? 0 : p.x >= w ? w - 1 : p.x;
    p.y = p.y < 0 ? 0 : p.y >= h ? h - 1 : p.y;
    return p;
}

void touch_sample(int rx, int ry)
{
    if (!down) {
        down = true;
        nsamples = 0;
    }
    if (nsamples < MAX_SAMPLES) {
        xs[nsamples] = rx;
        ys[nsamples] = ry;
        nsamples++;
    }
}

void touch_release(void)
{
    if (!down)
        return;
    down = false;
    if (!nsamples)
        return;
    /* The median of the whole press filters out noisy first readings */
    int rx = median(xs, nsamples), ry = median(ys, nsamples);
    if (raw_cb) {
        raw_cb(rx, ry);
        return;
    }
    point = map_point(rx, ry);
    if (!press_reported)
        click_pending = true;
}

void touch_set_raw_cb(void (*cb)(int, int))
{
    raw_cb = cb;
    click_pending = false;
}

static void read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    poll_source();
    if (down && !raw_cb && nsamples >= MIN_PRESS_SAMPLES) {
        point = map_point(median(xs, nsamples), median(ys, nsamples));
        press_reported = true;
        data->state = LV_INDEV_STATE_PRESSED;
    } else if (click_pending) {
        /* Tap too short to be seen while down: report it as press, then release */
        click_pending = false;
        press_reported = true;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        press_reported = false;
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->point = point;
}

/* ---- Calibration ---- */
static bool load_cal(void)
{
    FILE *f = fopen(cal_file, "r");
    if (!f)
        return false;
    char buf[1024];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    /* Same format the Python UI wrote: {"affine": [a, b, c, d, e, f]} */
    double c[6];
    if (sscanf(buf, " { \"affine\" : [ %lf , %lf , %lf , %lf , %lf , %lf ]",
               &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]) != 6)
        return false;
    memcpy(cal, c, sizeof cal);
    return true;
}

bool touch_set_calibration(const double c[6])
{
    memcpy(cal, c, sizeof cal);
    have_cal = true;
    if (!cal_file)
        return true;
    FILE *f = fopen(cal_file, "w");
    if (!f)
        return false;
    fprintf(f, "{\"affine\": [%.17g, %.17g, %.17g, %.17g, %.17g, %.17g]}\n",
            c[0], c[1], c[2], c[3], c[4], c[5]);
    return fclose(f) == 0;
}

static double det3(double m[3][3])
{
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
           m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

/* Solve m * x = v by Cramer's rule */
static bool solve3(double m[3][3], const double v[3], double x[3])
{
    double d = det3(m);
    if (fabs(d) <= 1e-9 * fabs(m[0][0] * m[1][1] * m[2][2]))
        return false;
    for (int i = 0; i < 3; i++) {
        double mi[3][3];
        memcpy(mi, m, sizeof mi);
        for (int r = 0; r < 3; r++)
            mi[r][i] = v[r];
        x[i] = det3(mi) / d;
    }
    return true;
}

bool touch_fit(const int raw[][2], const int pts[][2], int n, double c[6], double *max_err)
{
    /* Normal equations for least squares on rows (rx, ry, 1) */
    double m[3][3] = {{0}}, vx[3] = {0}, vy[3] = {0};
    for (int k = 0; k < n; k++) {
        double row[3] = {raw[k][0], raw[k][1], 1.0};
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++)
                m[i][j] += row[i] * row[j];
            vx[i] += row[i] * pts[k][0];
            vy[i] += row[i] * pts[k][1];
        }
    }
    if (!solve3(m, vx, c) || !solve3(m, vy, c + 3))
        return false;
    *max_err = 0;
    for (int k = 0; k < n; k++) {
        double px, py;
        touch_apply(c, raw[k][0], raw[k][1], &px, &py);
        double e = hypot(px - pts[k][0], py - pts[k][1]);
        if (e > *max_err)
            *max_err = e;
    }
    return true;
}

lv_indev_t *touch_init(touch_poll_fn poll, const char *cal_path, bool identity)
{
    poll_source = poll;
    cal_file = cal_path;
    identity_default = identity;
    have_cal = cal_file && load_cal();

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_cb);
    return indev;
}
