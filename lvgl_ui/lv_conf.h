/* LVGL settings for the MFBIA UI. Only overrides are listed here; LVGL fills in
 * defaults for everything else (see lv_conf_template.h in the LVGL source). */
#ifndef LV_CONF_H
#define LV_CONF_H

/* The ILI9486 framebuffer is RGB565 */
#define LV_COLOR_DEPTH 16

/* Linux has malloc, so use it instead of LVGL's fixed-size pool */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 0 /* ui_theme_apply() picks light/dark at runtime */

/* MFBIA_SIM is set by CMake for the PC simulator build */
#ifdef MFBIA_SIM
#define LV_USE_SDL 1
#define LV_SDL_INCLUDE_PATH <SDL.h> /* pkg-config adds .../include/SDL2 */
#define LV_SDL_RENDER_MODE LV_DISPLAY_RENDER_MODE_DIRECT
#define LV_SDL_DIRECT_EXIT 1
#else
#define LV_USE_LINUX_FBDEV 1
#define LV_LINUX_FBDEV_RENDER_MODE LV_DISPLAY_RENDER_MODE_PARTIAL
#endif

#endif /* LV_CONF_H */
