#include "core_link.h"

const char *const place_key[PLACE_COUNT] = {"finger", "wrist_ankle", "hand"};
const char *const place_label[PLACE_COUNT] = {"finger-finger", "wrist-ankle", "hand grip"};

#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define CORE_HOST "127.0.0.1"
#define CORE_PORT 8080
#define CORE_TIMEOUT_S 40 /* calibration sweep of 3 frequencies takes a few seconds */

const int dev_freq_khz[DEV_NF] = {5, 50, 100};

/* ---- Minimal JSON reader: values are pointers into the response text ---- */
static const char *ws(const char *p)
{
    while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t'))
        p++;
    return p;
}

static const char *skip(const char *p)
{
    p = ws(p);
    if (!p || !*p)
        return NULL;
    if (*p == '"') {
        for (p++; *p && *p != '"'; p++)
            if (*p == '\\' && p[1])
                p++;
        return *p ? p + 1 : NULL;
    }
    if (*p == '{' || *p == '[') {
        int depth = 0;
        for (; *p; p++) {
            if (*p == '"') {
                p = skip(p);
                if (!p)
                    return NULL;
                p--;
            } else if (*p == '{' || *p == '[') {
                depth++;
            } else if ((*p == '}' || *p == ']') && --depth == 0) {
                return p + 1;
            }
        }
        return NULL;
    }
    while (*p && !strchr(",}] \n\r\t", *p))
        p++;
    return p;
}

/* Value of `key` in the object at obj, or NULL */
static const char *jget(const char *obj, const char *key)
{
    const char *p = ws(obj);
    if (!p || *p != '{')
        return NULL;
    size_t kl = strlen(key);
    for (p = ws(p + 1); p && *p == '"'; p = ws(p)) {
        bool match = !strncmp(p + 1, key, kl) && p[1 + kl] == '"';
        p = ws(skip(p));
        if (!p || *p != ':')
            return NULL;
        p = ws(p + 1);
        if (match)
            return p;
        p = ws(skip(p));
        if (!p || *p != ',')
            return NULL;
        p = ws(p + 1);
    }
    return NULL;
}

/* Element i of the array at arr, or NULL */
static const char *jat(const char *arr, int i)
{
    const char *p = ws(arr);
    if (!p || *p != '[')
        return NULL;
    p = ws(p + 1);
    if (*p == ']')
        return NULL;
    for (int k = 0; p; k++) {
        if (k == i)
            return p;
        p = ws(skip(p));
        if (!p || *p != ',')
            return NULL;
        p = ws(p + 1);
    }
    return NULL;
}

static double jnum(const char *v, double def)
{
    if (!v)
        return def;
    char *end;
    double d = strtod(v, &end);
    return end == v ? def : d;
}

static bool jbool(const char *v) { return v && !strncmp(v, "true", 4); }

static void jstr(const char *v, char *out, size_t n)
{
    size_t k = 0;
    if (v && *v == '"')
        for (v++; *v && *v != '"' && k + 1 < n; v++) {
            if (*v == '\\' && v[1]) {
                v++;
                out[k++] = *v == 'n' ? '\n' : *v == 't' ? '\t' : *v == 'u' ? '?' : *v;
                if (*v == 'u')
                    v += strnlen(v, 5) >= 5 ? 4 : 0; /* shortcut: \uXXXX shown as '?' */
            } else {
                out[k++] = *v;
            }
        }
    if (n)
        out[k] = '\0';
}

/* ---- HTTP ---- */
static bool send_all(int fd, const char *p, size_t n)
{
    while (n) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w <= 0)
            return false;
        p += w;
        n -= (size_t)w;
    }
    return true;
}

/* Returns the malloc'd JSON body, or NULL with err set */
static char *call(const char *method, const char *path, const char *body, char *err, size_t errsz)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        snprintf(err, errsz, "socket failed");
        return NULL;
    }
    struct timeval tv = {CORE_TIMEOUT_S, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(CORE_PORT)};
    inet_pton(AF_INET, CORE_HOST, &a.sin_addr);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) {
        close(fd);
        snprintf(err, errsz, "Backend mfbia-core is not running");
        return NULL;
    }
    char head[256];
    size_t blen = body ? strlen(body) : 0;
    int hl = snprintf(head, sizeof head,
                      "%s %s HTTP/1.0\r\nHost: localhost\r\nContent-Type: application/json\r\n"
                      "Content-Length: %zu\r\n\r\n", method, path, blen);
    if (!send_all(fd, head, (size_t)hl) || (blen && !send_all(fd, body, blen))) {
        close(fd);
        snprintf(err, errsz, "Backend connection failed");
        return NULL;
    }
    size_t cap = 8192, n = 0;
    char *buf = malloc(cap);
    for (;;) {
        if (n + 4096 + 1 > cap) {
            char *nb = realloc(buf, cap *= 2);
            if (!nb) {
                free(buf);
                close(fd);
                snprintf(err, errsz, "Out of memory");
                return NULL;
            }
            buf = nb;
        }
        ssize_t r = recv(fd, buf + n, cap - n - 1, 0);
        if (r < 0) {
            free(buf);
            close(fd);
            snprintf(err, errsz, "Backend timed out");
            return NULL;
        }
        if (r == 0)
            break;
        n += (size_t)r;
    }
    close(fd);
    buf[n] = '\0';
    char *b = strstr(buf, "\r\n\r\n");
    if (!b) {
        free(buf);
        snprintf(err, errsz, "Bad reply from backend");
        return NULL;
    }
    memmove(buf, b + 4, strlen(b + 4) + 1);
    return buf;
}

/* JSON reply with "ok": true? Otherwise copies "error" to err. */
static bool ok(const char *j, char *err, size_t errsz)
{
    if (!j)
        return false;
    if (jbool(jget(j, "ok")))
        return true;
    if (err) {
        jstr(jget(j, "error"), err, errsz);
        if (!err[0])
            snprintf(err, errsz, "Backend error");
    }
    return false;
}

static char *post(const char *path, const char *body, char *err, size_t errsz)
{
    return call("POST", path, body ? body : "{}", err, errsz);
}

/* ---- Decoding ---- */
static void point(const char *v, dev_point_t *p)
{
    char st[16] = "";
    jstr(jget(v, "status"), st, sizeof st);
    p->r = jnum(jget(v, "r"), 0);
    p->xc = jnum(jget(v, "xc"), 0);
    p->z = jnum(jget(v, "z"), 0);
    p->phase = jnum(jget(v, "phase"), 0);
    p->status = !strcmp(st, "ok") ? DEV_OK : !strcmp(st, "high_z") ? DEV_HIGH_Z
              : !strcmp(st, "clip") ? DEV_CLIP : DEV_NONE;
}

static void points(const char *arr, dev_point_t pt[DEV_NF])
{
    for (int i = 0; i < DEV_NF; i++) {
        const char *v = jat(arr, i);
        if (v)
            point(v, &pt[i]);
        else
            pt[i] = (dev_point_t){.status = DEV_NONE};
    }
}

static void record(const char *v, record_t *r)
{
    memset(r, 0, sizeof *r);
    r->id = (int)jnum(jget(v, "id"), 0);
    r->time = (time_t)jnum(jget(v, "time"), 0);
    jstr(jget(v, "name"), r->s.name, sizeof r->s.name);
    r->s.male = jbool(jget(v, "male"));
    r->s.age = (int)jnum(jget(v, "age"), 0);
    r->s.height_cm = jnum(jget(v, "height_cm"), 0);
    r->s.weight_kg = jnum(jget(v, "weight_kg"), 0);
    r->r.body_fat = jnum(jget(v, "body_fat"), 0);
    r->r.ffm = jnum(jget(v, "ffm"), 0);
    r->r.fat_mass = jnum(jget(v, "fat_mass"), 0);
    r->r.muscle = jnum(jget(v, "muscle"), 0);
    r->r.tbw = jnum(jget(v, "tbw"), 0);
    char pl[16] = "";
    jstr(jget(v, "placement"), pl, sizeof pl);
    r->s.placement = PLACE_FINGER; /* old records have no placement */
    for (int i = 0; i < PLACE_COUNT; i++)
        if (!strcmp(pl, place_key[i]))
            r->s.placement = i;
    r->r.phase = jnum(jget(v, "phase"), 0);
    r->r.bmi = jnum(jget(v, "bmi"), 0);
    points(jget(v, "points"), r->pt);
}

/* URL-encode a query value */
static void urlenc(const char *s, char *out, size_t n)
{
    size_t k = 0;
    for (; *s && k + 4 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.~", c))
            out[k++] = (char)c;
        else
            k += (size_t)snprintf(out + k, n - k, "%%%02X", c);
    }
    out[k] = '\0';
}

/* JSON string literal: subject names are filtered on entry, but be safe */
static void jesc(const char *s, char *out, size_t n)
{
    size_t k = 0;
    for (; *s && k + 3 < n; s++) {
        if (*s == '"' || *s == '\\')
            out[k++] = '\\';
        if ((unsigned char)*s >= 0x20)
            out[k++] = *s;
    }
    out[k] = '\0';
}

/* ---- API ---- */
bool core_connect(const char *port, int baud, char *fw, size_t fwsz, char *err, size_t errsz)
{
    char body[160], p[96];
    jesc(port, p, sizeof p);
    snprintf(body, sizeof body, "{\"port\":\"%s\",\"baud\":%d}", p, baud);
    char *j = post("/connect", body, err, errsz);
    bool r = ok(j, err, errsz);
    if (r)
        jstr(jget(j, "fw"), fw, fwsz);
    free(j);
    return r;
}

bool core_status(settings_t *s, char *fw, size_t fwsz)
{
    char err[64];
    char *j = call("GET", "/status", NULL, err, sizeof err);
    bool r = ok(j, NULL, 0);
    if (r) {
        s->cal_ok = jbool(jget(j, "cal_ok"));
        s->cal_time = (time_t)jnum(jget(j, "cal_time"), 0);
        if (jbool(jget(j, "connected")))
            jstr(jget(j, "fw"), fw, fwsz);
    }
    free(j);
    return r;
}

bool core_contact(dev_point_t pt[DEV_NF], char *err, size_t errsz)
{
    char *j = post("/contact", NULL, err, errsz);
    bool r = ok(j, err, errsz);
    if (r)
        points(jget(j, "points"), pt);
    free(j);
    return r;
}

bool core_scan_start(const subject_t *s, char *err, size_t errsz)
{
    char body[256], name[64];
    jesc(s->name, name, sizeof name);
    snprintf(body, sizeof body,
             "{\"name\":\"%s\",\"male\":%s,\"age\":%d,\"height_cm\":%.1f,\"weight_kg\":%.1f,"
             "\"placement\":\"%s\"}",
             name, s->male ? "true" : "false", s->age, s->height_cm, s->weight_kg,
             place_key[s->placement]);
    char *j = post("/scan", body, err, errsz);
    bool r = ok(j, err, errsz);
    free(j);
    return r;
}

bool core_scan_poll(scan_poll_t *p)
{
    char *j = call("GET", "/scan", NULL, p->err, sizeof p->err);
    if (!ok(j, p->err, sizeof p->err)) {
        free(j);
        p->state = SCAN_ERROR;
        return false;
    }
    char st[16] = "";
    jstr(jget(j, "state"), st, sizeof st);
    p->state = !strcmp(st, "running") ? SCAN_RUNNING : !strcmp(st, "done") ? SCAN_DONE
             : !strcmp(st, "error") ? SCAN_ERROR : !strcmp(st, "cancelled") ? SCAN_CANCELLED : SCAN_IDLE;
    p->cur = (int)jnum(jget(j, "cur"), -1);
    p->ndone = (int)jnum(jget(j, "ndone"), 0);
    p->n = (int)jnum(jget(j, "n"), 0);
    p->wave_fi = (int)jnum(jget(j, "wave_freq"), -1);
    const char *w = jget(j, "wave");
    p->nwave = 0;
    for (const char *v; p->nwave < DEV_WAVE_N && (v = jat(w, p->nwave)); p->nwave++)
        p->wave[p->nwave] = (float)jnum(v, 0);
    jstr(jget(j, "error"), p->err, sizeof p->err);
    if (p->state == SCAN_DONE)
        record(jget(j, "record"), &p->rec);
    free(j);
    return true;
}

void core_scan_cancel(void)
{
    char err[64];
    free(post("/scan/cancel", NULL, err, sizeof err));
}

bool core_calibrate(cal_result_t *c, char *err, size_t errsz)
{
    char *j = post("/calibrate", NULL, err, errsz);
    bool r = ok(j, err, errsz);
    if (r) {
        const char *arr = jget(j, "points");
        c->passed = jbool(jget(j, "passed"));
        points(arr, c->pt);
        for (int i = 0; i < DEV_NF; i++) {
            const char *v = jat(arr, i);
            c->err_pct[i] = jnum(jget(v, "err_pct"), 0);
            c->pass[i] = v ? jbool(jget(v, "pass")) : true;
        }
    }
    free(j);
    return r;
}

bool core_cal_apply(char *err, size_t errsz)
{
    char *j = post("/calibrate/apply", NULL, err, errsz);
    bool r = ok(j, err, errsz);
    free(j);
    return r;
}

bool core_save_last(int *id, char *err, size_t errsz)
{
    char *j = post("/records", NULL, err, errsz);
    bool r = ok(j, err, errsz);
    if (r && id)
        *id = (int)jnum(jget(j, "id"), 0);
    free(j);
    return r;
}

bool core_get_settings(settings_t *s)
{
    char err[64];
    char *j = call("GET", "/settings", NULL, err, sizeof err);
    bool r = ok(j, NULL, 0);
    if (r) {
        jstr(jget(j, "port"), s->port, sizeof s->port);
        s->baud = (int)jnum(jget(j, "baud"), 115200);
        s->dark = jbool(jget(j, "dark"));
        s->ref_ohm = jnum(jget(j, "ref_ohm"), 1000.0);
        s->cal_ok = jbool(jget(j, "cal_ok"));
        s->cal_time = (time_t)jnum(jget(j, "cal_time"), 0);
        const char *f = jget(j, "freq_on");
        for (int i = 0; i < DEV_NF; i++)
            s->freq_on[i] = jat(f, i) ? jbool(jat(f, i)) : true;
    }
    free(j);
    return r;
}

bool core_set_settings(const settings_t *s)
{
    char body[256], p[96], err[64];
    jesc(s->port, p, sizeof p);
    snprintf(body, sizeof body, "{\"port\":\"%s\",\"baud\":%d,\"dark\":%s,\"ref_ohm\":%.2f,\"freq_on\":[%s,%s,%s]}", p,
             s->baud, s->dark ? "true" : "false", s->ref_ohm, s->freq_on[0] ? "true" : "false",
             s->freq_on[1] ? "true" : "false", s->freq_on[2] ? "true" : "false");
    char *j = post("/settings", body, err, sizeof err);
    bool r = ok(j, NULL, 0);
    free(j);
    return r;
}

int core_records(const char *name, record_t **out)
{
    char path[128] = "/records", enc[96], err[64];
    if (name) {
        urlenc(name, enc, sizeof enc);
        snprintf(path, sizeof path, "/records?name=%s", enc);
    }
    *out = NULL;
    char *j = call("GET", path, NULL, err, sizeof err);
    if (!ok(j, NULL, 0)) {
        free(j);
        return -1;
    }
    const char *arr = jget(j, "records");
    int n = 0;
    while (jat(arr, n))
        n++;
    *out = calloc(n ? (size_t)n : 1, sizeof **out);
    /* Walk the array once instead of jat(i) for each i, which is quadratic */
    const char *v = n ? jat(arr, 0) : NULL;
    for (int i = 0; i < n && v && *out; i++) {
        record(v, &(*out)[i]);
        v = ws(skip(v));
        v = v && *v == ',' ? ws(v + 1) : NULL;
    }
    free(j);
    return *out ? n : -1;
}

bool core_export(const char *name, char *path, size_t pathsz)
{
    char q[128] = "/export", enc[96];
    if (name) {
        urlenc(name, enc, sizeof enc);
        snprintf(q, sizeof q, "/export?name=%s", enc);
    }
    char *j = call("GET", q, NULL, path, pathsz);
    bool r = ok(j, path, pathsz);
    if (r)
        jstr(jget(j, "path"), path, pathsz);
    free(j);
    return r;
}
