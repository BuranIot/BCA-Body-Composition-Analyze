#include "lcd.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "lvgl.h"
#include "touch.h"

#ifdef MFBIA_SIM
#include LV_SDL_INCLUDE_PATH

/* ---- PC: SDL window, mouse = touch ---- */
static int zoom = 2;

static void mouse_poll(void)
{
    int x, y;
    if (SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK)
        touch_sample(x / zoom, y / zoom);
    else
        touch_release();
}

bool lcd_init(int w, int h, int z)
{
    zoom = z;
    lv_display_t *disp = lv_sdl_window_create(w, h);
    lv_sdl_window_set_zoom(disp, zoom);
    lv_sdl_window_set_title(disp, "MFBIA LCD simulator");
    /* Calibration is kept in memory only, never written to calibration.json */
    touch_init(mouse_poll, NULL, true);
    return true;
}

#else
#include <linux/input.h>

/* ---- Pi: framebuffer + XPT2046 (ADS7846 driver) via evdev ---- */
static int touch_fd = -1;

static void evdev_poll(void)
{
    static int x = -1, y = -1;
    static bool btn;
    struct input_event ev;
    while (read(touch_fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
        if (ev.type == EV_ABS && ev.code == ABS_X) {
            x = ev.value;
        } else if (ev.type == EV_ABS && ev.code == ABS_Y) {
            y = ev.value;
        } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
            btn = ev.value;
            if (!btn)
                touch_release();
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT && btn && x >= 0 && y >= 0) {
            touch_sample(x, y);
        }
    }
}

/* Find /dev/input/eventN of the ADS7846 touchscreen */
static bool find_touch(char *path, size_t sz)
{
    FILE *f = fopen("/proc/bus/input/devices", "r");
    if (!f)
        return false;
    char line[512];
    bool in_block = false, found = false;
    while (!found && fgets(line, sizeof line, f)) {
        if (line[0] == '\n')
            in_block = false;
        else if (strstr(line, "ADS7846"))
            in_block = true;
        else if (in_block && strncmp(line, "H: Handlers=", 12) == 0) {
            char *ev = strstr(line, "event");
            if (ev) {
                snprintf(path, sz, "/dev/input/%.*s", (int)strcspn(ev, " \n"), ev);
                found = true;
            }
        }
    }
    fclose(f);
    return found;
}

bool lcd_init(const char *fb, const char *touch, const char *cal)
{
    char touch_path[64];
    if (access(fb, W_OK)) {
        perror(fb);
        fprintf(stderr, "Run with sudo, and check the LCD driver is loaded\n");
        return false;
    }
    if (touch && touch[0]) {
        snprintf(touch_path, sizeof touch_path, "%s", touch);
    } else if (!find_touch(touch_path, sizeof touch_path)) {
        fprintf(stderr, "No ADS7846 touchscreen found (use --touch /dev/input/eventN)\n");
        return false;
    }
    touch_fd = open(touch_path, O_RDONLY | O_NONBLOCK);
    if (touch_fd < 0) {
        perror(touch_path);
        return false;
    }
    lv_display_t *disp = lv_linux_fbdev_create();
    lv_linux_fbdev_set_file(disp, fb);
    touch_init(evdev_poll, cal, false);
    return true;
}
#endif
