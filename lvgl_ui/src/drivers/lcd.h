/* Display + touch input: SDL window on the PC, framebuffer + XPT2046 (ADS7846
 * evdev) on the Pi. Prints the reason and returns false on failure. */
#ifndef LCD_H
#define LCD_H

#include <stdbool.h>

#ifdef MFBIA_SIM
bool lcd_init(int w, int h, int zoom);
#else
/* touch: /dev/input/eventN, or NULL/"" to find the ADS7846 automatically */
bool lcd_init(const char *fb, const char *touch, const char *cal);
#endif

#endif
