/* Local copy of what mfbia-core holds, refreshed when screens need it. */
#include <stdio.h>
#include <stdlib.h>

#include "app.h"

settings_t app_settings = {.port = "/dev/serial0", .baud = 115200, .freq_on = {true, true, true}, .ref_ohm = 1000.0};
subject_t app_subject;
record_t app_record;
char app_firmware[32] = "-";

static record_t *records;
static int nrec;

void store_refresh(void)
{
    record_t *r;
    int n = core_records(NULL, &r);
    if (n >= 0) {
        free(records);
        records = r;
        nrec = n;
    }
    core_status(&app_settings, app_firmware, sizeof app_firmware);
}

void store_load(void)
{
    if (!core_get_settings(&app_settings))
        fprintf(stderr, "mfbia-core not reachable on 127.0.0.1:8080; using defaults\n");
    store_refresh();
}

bool store_save_settings(void) { return core_set_settings(&app_settings); }
int store_count(void) { return nrec; }
const record_t *store_get(int i) { return i >= 0 && i < nrec ? &records[i] : NULL; }
bool store_export(const char *name, char *path, size_t pathsz) { return core_export(name, path, pathsz); }
