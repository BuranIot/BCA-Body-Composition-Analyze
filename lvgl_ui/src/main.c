/* BIA Scan touch UI with LVGL.
 * Pi:  sudo ./build/mfbia-ui [--fb /dev/fb1] [--touch /dev/input/eventN]
 *                            [--cal calibration.json] [--calibrate]
 * PC:  ./build-sim/mfbia-sim [--size 480x320] [--zoom 2] [--real-wifi] [--calibrate]
 * Needs the backend: python3 pi_core/mfbia_core.py [--fake] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "lcd.h"
#include "lvgl.h"
#include "ui.h"
#include "wifi.h"

static uint32_t tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static void usage(const char *prog)
{
#ifdef MFBIA_SIM
    fprintf(stderr, "Usage: %s [--size WxH] [--zoom N] [--real-wifi] [--calibrate]\n"
                    "  --real-wifi  use this PC's nmcli (connecting changes the PC's WiFi!)\n",
            prog);
#else
    fprintf(stderr, "Usage: %s [--fb /dev/fb1] [--touch /dev/input/eventN] "
                    "[--cal calibration.json] [--calibrate]\n",
            prog);
#endif
    exit(2);
}

int main(int argc, char **argv)
{
    bool calibrate_first = false;
#ifdef MFBIA_SIM
    int w = 480, h = 320, zoom = 2;
    bool real_wifi = false;
#else
    const char *fb = "/dev/fb1", *cal = "calibration.json", *touch = NULL;
#endif

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        bool has_val = i + 1 < argc;
        if (!strcmp(a, "--calibrate")) {
            calibrate_first = true;
#ifdef MFBIA_SIM
        } else if (!strcmp(a, "--size") && has_val) {
            if (sscanf(argv[++i], "%dx%d", &w, &h) != 2)
                usage(argv[0]);
        } else if (!strcmp(a, "--zoom") && has_val) {
            zoom = atoi(argv[++i]);
            if (zoom < 1)
                usage(argv[0]);
        } else if (!strcmp(a, "--real-wifi")) {
            real_wifi = true;
#else
        } else if (!strcmp(a, "--fb") && has_val) {
            fb = argv[++i];
        } else if (!strcmp(a, "--touch") && has_val) {
            touch = argv[++i];
        } else if (!strcmp(a, "--cal") && has_val) {
            cal = argv[++i];
#endif
        } else {
            usage(argv[0]);
        }
    }

    lv_init();
    lv_tick_set_cb(tick_ms);
#ifdef MFBIA_SIM
    if (!lcd_init(w, h, zoom))
        return 1;
    wifi_set_fake(!real_wifi);
#else
    if (!lcd_init(fb, touch, cal))
        return 1;
#endif
    store_load();
    ui_init(app_settings.dark);

    if (calibrate_first)
        ui_calibrate_show(ui_home_show);
    else
        ui_home_show();

    for (;;) {
        uint32_t idle = lv_timer_handler();
        usleep((idle < 5 ? 5 : idle > 30 ? 30 : idle) * 1000);
    }
}
