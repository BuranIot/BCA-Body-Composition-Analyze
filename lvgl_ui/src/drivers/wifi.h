/* WiFi control via NetworkManager (nmcli), or a fake backend for the PC simulator.
 * All functions block (scan ~1-5 s, connect up to 60 s): call them from a
 * worker thread, never from the LVGL thread. */
#ifndef WIFI_H
#define WIFI_H

#include <stdbool.h>
#include <stddef.h>

#define WIFI_MAX_NETS 32

typedef struct {
    char ssid[64];
    int signal; /* 0-100 */
    bool secure;
    bool in_use;
} wifi_net_t;

/* Use made-up networks instead of nmcli (default in the simulator). */
void wifi_set_fake(bool fake);

/* Fill nets (connected first, then by signal). Returns the count, or -1 with
 * a message in err. */
int wifi_scan(wifi_net_t *nets, int max, char *err, size_t errsz);

/* Returns true on success; on failure err holds nmcli's message. */
bool wifi_connect(const char *ssid, const char *password, char *err, size_t errsz);

/* One-line status such as "WiFi: HomeNet (192.168.1.42)"; returns connected. */
bool wifi_status(char *text, size_t textsz);

#endif
