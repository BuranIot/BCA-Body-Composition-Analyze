/* App state shared by the screens. Data lives in mfbia-core (see core_link.h);
 * this keeps a local copy of the settings and saved records for drawing. */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stddef.h>

#include "core_link.h"

extern settings_t app_settings;
extern subject_t app_subject;  /* subject of the scan in progress */
extern record_t app_record;    /* last finished scan, or a history entry being viewed */
extern char app_firmware[32];  /* from the last successful connection */

/* ---- store.c ---- */
void store_load(void);           /* settings + records + calibration state from the backend */
void store_refresh(void);        /* records + calibration state again */
bool store_save_settings(void);
int store_count(void);
const record_t *store_get(int i); /* oldest first */
/* CSV of `name` (NULL = all) written by the backend; path gets its path or the error. */
bool store_export(const char *name, char *path, size_t pathsz);

#endif
