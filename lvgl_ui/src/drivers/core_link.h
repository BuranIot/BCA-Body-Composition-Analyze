/* Client for mfbia-core (pi_core/), the Python backend that owns the STM32
 * UART, calibration, formulas and the SQLite database. HTTP + JSON on
 * 127.0.0.1:8080. Every call blocks: quick ones (status, settings, records,
 * scan polling) are fine on the LVGL thread, the rest go through ui_task_run. */
#ifndef CORE_LINK_H
#define CORE_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#define DEV_NF 3
#define DEV_WAVE_N 100

extern const int dev_freq_khz[DEV_NF]; /* 5, 50, 100 */

typedef enum { DEV_OK, DEV_HIGH_Z, DEV_CLIP, DEV_NONE } dev_status_t;

typedef struct {
    double r, xc;    /* ohm; xc is negative for tissue */
    double z, phase; /* |Z| ohm, phase magnitude in degrees */
    dev_status_t status;
} dev_point_t;

typedef struct {
    char name[32];
    bool male;
    int age;
    double height_cm, weight_kg;
    int placement; /* PLACE_* electrode placement */
} subject_t;

/* Same order as PLACEMENTS in pi_core/bia.py */
enum { PLACE_FINGER, PLACE_WRIST_ANKLE, PLACE_HAND, PLACE_COUNT };
extern const char *const place_key[PLACE_COUNT];   /* JSON value */
extern const char *const place_label[PLACE_COUNT]; /* shown to the user */

typedef struct {
    double body_fat, ffm, fat_mass, muscle, tbw, phase, bmi; /* %, kg, kg, kg, L, deg, kg/m2 */
} bia_result_t;

typedef struct {
    int id;
    time_t time;
    subject_t s;
    dev_point_t pt[DEV_NF];
    bia_result_t r;
} record_t;

typedef struct {
    char port[64];
    int baud;
    bool freq_on[DEV_NF];
    bool dark;
    double ref_ohm;  /* measured value of the calibration resistor */
    bool cal_ok;     /* last reference check passed */
    time_t cal_time; /* 0 = never */
} settings_t;

typedef enum { SCAN_IDLE, SCAN_RUNNING, SCAN_DONE, SCAN_ERROR, SCAN_CANCELLED } scan_state_t;

typedef struct {
    scan_state_t state;
    int cur, ndone, n;        /* cur: frequency index being measured */
    float wave[DEV_WAVE_N];   /* -1..1 */
    int nwave, wave_fi;       /* wave_fi: its frequency index, -1 = none yet */
    char err[160];
    record_t rec;             /* when SCAN_DONE */
} scan_poll_t;

typedef struct {
    bool passed;
    dev_point_t pt[DEV_NF];
    double err_pct[DEV_NF];
    bool pass[DEV_NF];
} cal_result_t;

/* Returns false with a message in err (also when mfbia-core is not running). */
bool core_connect(const char *port, int baud, char *fw, size_t fwsz, char *err, size_t errsz);
bool core_status(settings_t *s, char *fw, size_t fwsz); /* fills cal_ok, cal_time */
bool core_contact(dev_point_t pt[DEV_NF], char *err, size_t errsz);
bool core_scan_start(const subject_t *s, char *err, size_t errsz);
bool core_scan_poll(scan_poll_t *p);
void core_scan_cancel(void);
bool core_calibrate(cal_result_t *c, char *err, size_t errsz);
bool core_cal_apply(char *err, size_t errsz);
bool core_save_last(int *id, char *err, size_t errsz);
bool core_get_settings(settings_t *s);
bool core_set_settings(const settings_t *s);
/* All records of `name` (NULL = everyone), oldest first, into a malloc'd array. */
int core_records(const char *name, record_t **out);
bool core_export(const char *name, char *path, size_t pathsz);

#endif
