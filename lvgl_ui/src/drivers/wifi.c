/* WiFi control via NetworkManager (nmcli), the default on Raspberry Pi OS Bookworm */
#include "wifi.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static bool fake;

void wifi_set_fake(bool f)
{
    fake = f;
}

/* Run argv (no shell, so SSIDs/passwords can't inject commands), capturing
 * stdout and stderr. Returns the exit code, 127 if not found, 124 on timeout. */
static int run(char *const argv[], char *out, size_t outsz, char *err, size_t errsz, int timeout_s)
{
    int po[2], pe[2];
    out[0] = err[0] = '\0';
    if (pipe(po) || pipe(pe)) {
        snprintf(err, errsz, "pipe failed");
        return -1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        snprintf(err, errsz, "fork failed");
        return -1;
    }
    if (pid == 0) {
        dup2(po[1], 1);
        dup2(pe[1], 2);
        close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(po[1]);
    close(pe[1]);

    size_t no = 0, ne = 0;
    struct pollfd fds[2] = {{po[0], POLLIN, 0}, {pe[0], POLLIN, 0}};
    time_t deadline = time(NULL) + timeout_s;
    bool timed_out = false;
    while (fds[0].fd >= 0 || fds[1].fd >= 0) {
        int left = (int)(deadline - time(NULL));
        if (left <= 0) {
            timed_out = true;
            kill(pid, SIGKILL);
            break;
        }
        if (poll(fds, 2, left * 1000) < 0 && errno != EINTR)
            break;
        for (int i = 0; i < 2; i++) {
            if (fds[i].fd < 0 || !fds[i].revents)
                continue;
            char *buf = i ? err : out;
            size_t sz = i ? errsz : outsz, *n = i ? &ne : &no;
            char tmp[512];
            ssize_t r = read(fds[i].fd, tmp, sizeof tmp);
            if (r <= 0) {
                close(fds[i].fd);
                fds[i].fd = -1;
                continue;
            }
            size_t take = (size_t)r < sz - 1 - *n ? (size_t)r : sz - 1 - *n;
            memcpy(buf + *n, tmp, take);
            *n += take;
            buf[*n] = '\0';
        }
    }
    if (fds[0].fd >= 0) close(fds[0].fd);
    if (fds[1].fd >= 0) close(fds[1].fd);

    int st = 0;
    waitpid(pid, &st, 0);
    if (timed_out) {
        snprintf(err, errsz, "nmcli timed out");
        return 124;
    }
    int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (code == 127)
        snprintf(err, errsz, "nmcli not found (NetworkManager needed)");
    else if (strstr(err, "NMClient"))
        /* nmcli can't reach the NetworkManager daemon over D-Bus */
        snprintf(err, errsz, "NetworkManager is not running");
    return code;
}

/* Split one line of `nmcli -t` output; ':' and '\' inside fields are escaped
 * with a backslash. Fields point into line, which is modified. */
static int split_terse(char *line, char **fields, int max)
{
    int n = 0;
    char *w = line;
    fields[n++] = w;
    for (char *r = line; *r; r++) {
        if (*r == '\\' && r[1]) {
            *w++ = *++r;
        } else if (*r == ':' && n < max) {
            *w++ = '\0';
            fields[n++] = w;
        } else {
            *w++ = *r;
        }
    }
    *w = '\0';
    return n;
}

/* Copy the last non-empty line of msg into err (nmcli puts the reason last). */
static void last_line(const char *msg, char *err, size_t errsz, const char *fallback)
{
    const char *end = msg + strlen(msg);
    while (end > msg && (end[-1] == '\n' || end[-1] == ' '))
        end--;
    const char *start = end;
    while (start > msg && start[-1] != '\n')
        start--;
    if (end == start)
        snprintf(err, errsz, "%s", fallback);
    else
        snprintf(err, errsz, "%.*s", (int)(end - start), start);
}

static int cmp_nets(const void *a, const void *b)
{
    const wifi_net_t *x = a, *y = b;
    if (x->in_use != y->in_use)
        return y->in_use - x->in_use;
    return y->signal - x->signal;
}

/* ---- Fake backend for the simulator ---- */
static const wifi_net_t FAKE_NETS[] = {
    {"HomeNet", 82, true, false},
    {"Cafe_Free_WiFi", 64, false, false},
    {"Lab-5G", 47, true, false},
    {"Fail_Test (always fails)", 30, true, false},
    {"Neighbor", 12, true, false},
};
static char fake_connected[64];

static int fake_scan(wifi_net_t *nets, int max)
{
    sleep(1);
    int n = 0;
    for (size_t i = 0; i < sizeof FAKE_NETS / sizeof *FAKE_NETS && n < max; i++) {
        nets[n] = FAKE_NETS[i];
        nets[n].in_use = strcmp(nets[n].ssid, fake_connected) == 0;
        n++;
    }
    qsort(nets, n, sizeof *nets, cmp_nets);
    return n;
}

static bool fake_connect(const char *ssid, char *err, size_t errsz)
{
    sleep(2);
    if (strncmp(ssid, "Fail_Test", 9) == 0) {
        snprintf(err, errsz, "Error: Connection activation failed: "
                             "Secrets were required, but not provided.");
        return false;
    }
    snprintf(fake_connected, sizeof fake_connected, "%s", ssid);
    return true;
}

/* ---- nmcli backend ---- */
int wifi_scan(wifi_net_t *nets, int max, char *err, size_t errsz)
{
    if (fake)
        return fake_scan(nets, max);

    static char out[16384];
    char e[512];
    run((char *[]){"nmcli", "radio", "wifi", "on", NULL}, out, sizeof out, e, sizeof e, 10);
    int code = run((char *[]){"nmcli", "-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device",
                              "wifi", "list", "--rescan", "yes", NULL},
                   out, sizeof out, e, sizeof e, 40);
    if (code) {
        last_line(e, err, errsz, "scan failed");
        return -1;
    }
    int n = 0;
    for (char *sp, *line = strtok_r(out, "\n", &sp); line; line = strtok_r(NULL, "\n", &sp)) {
        char *f[4];
        if (split_terse(line, f, 4) < 4 || !f[1][0])
            continue; /* hidden networks have no SSID */
        int i;
        for (i = 0; i < n && strcmp(nets[i].ssid, f[1]); i++)
            ;
        if (i == n) {
            if (n == max)
                continue;
            memset(&nets[n], 0, sizeof *nets);
            snprintf(nets[n].ssid, sizeof nets[n].ssid, "%s", f[1]);
            n++;
        }
        int sig = atoi(f[2]);
        if (sig > nets[i].signal)
            nets[i].signal = sig;
        nets[i].secure |= f[3][0] && strcmp(f[3], "--");
        nets[i].in_use |= f[0][0] == '*';
    }
    qsort(nets, n, sizeof *nets, cmp_nets);
    return n;
}

bool wifi_connect(const char *ssid, const char *password, char *err, size_t errsz)
{
    if (fake)
        return fake_connect(ssid, err, errsz);

    char out[1024], e[1024];
    char *argv[] = {"nmcli", "device", "wifi", "connect", (char *)ssid,
                    "password", (char *)password, NULL};
    if (!password || !password[0])
        argv[5] = NULL;
    if (run(argv, out, sizeof out, e, sizeof e, 60) == 0)
        return true;
    last_line(e, err, errsz, "connect failed");
    if (password && password[0]) {
        /* Don't keep a saved profile with a wrong password */
        run((char *[]){"nmcli", "connection", "delete", "id", (char *)ssid, NULL},
            out, sizeof out, e, sizeof e, 10);
    }
    return false;
}

bool wifi_status(char *text, size_t textsz)
{
    if (fake) {
        if (fake_connected[0]) {
            snprintf(text, textsz, "WiFi: %s (192.168.1.50)", fake_connected);
            return true;
        }
        snprintf(text, textsz, "WiFi: not connected");
        return false;
    }

    char out[4096], e[512];
    if (run((char *[]){"nmcli", "-t", "-f", "TYPE,STATE,CONNECTION", "device", NULL},
            out, sizeof out, e, sizeof e, 5)) {
        char msg[256];
        last_line(e, msg, sizeof msg, "unavailable");
        snprintf(text, textsz, "WiFi: %s", msg);
        return false;
    }
    for (char *sp, *line = strtok_r(out, "\n", &sp); line; line = strtok_r(NULL, "\n", &sp)) {
        char *f[3];
        if (split_terse(line, f, 3) < 3 || strcmp(f[0], "wifi") || strcmp(f[1], "connected"))
            continue;
        char ip[1024], e2[256];
        run((char *[]){"hostname", "-I", NULL}, ip, sizeof ip, e2, sizeof e2, 5);
        ip[strcspn(ip, " \n")] = '\0';
        if (ip[0])
            snprintf(text, textsz, "WiFi: %s (%s)", f[2], ip);
        else
            snprintf(text, textsz, "WiFi: %s", f[2]);
        return true;
    }
    snprintf(text, textsz, "WiFi: not connected");
    return false;
}
