/* Crash record -> Sentry envelope. Plain C, so the desktop tests build it. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "dsupdate_internal.h"

uint32_t dsupdate_crash_check(const dsupdate_crash_record *r)
{
    const uint32_t *w = (const uint32_t *)r;
    size_t n = offsetof(dsupdate_crash_record, check) / 4;
    uint32_t sum = 0x9E3779B9u;
    for (size_t i = 0; i < n; i++)
        sum = ((sum << 5) | (sum >> 27)) ^ w[i];
    return sum;
}

int dsupdate_crash_valid(const dsupdate_crash_record *r)
{
    return r->magic == DSUPDATE_CRASH_MAGIC && r->size == sizeof *r && r->nframes <= DSUPDATE_CRASH_FRAMES &&
           r->check == dsupdate_crash_check(r);
}

/* Appends to out[*n], never past cap; sets *n to cap on overflow. */
static void put(char *out, size_t cap, size_t *n, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void put(char *out, size_t cap, size_t *n, const char *fmt, ...)
{
    if (*n >= cap) return;
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(out + *n, cap - *n, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= cap - *n)
        *n = cap;
    else
        *n += (size_t)k;
}

static void put_str(char *out, size_t cap, size_t *n, const char *s, size_t max)
{
    put(out, cap, n, "\"");
    for (size_t i = 0; i < max && s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\')
            put(out, cap, n, "\\%c", c);
        else if (c < 0x20 || c > 0x7e)
            put(out, cap, n, "?");
        else
            put(out, cap, n, "%c", c);
    }
    put(out, cap, n, "\"");
}

int dsupdate_crash_envelope(const dsupdate_crash_record *r, char *out, size_t cap)
{
    if (!dsupdate_crash_valid(r)) return -1;
    size_t n = 0;

    /* The same record always gets the same id, so a resend is not counted twice. */
    uint64_t a = 1469598103934665603ull, b = 0x9E3779B97F4A7C15ull;
    const unsigned char *p = (const unsigned char *)r;
    for (size_t i = 0; i < sizeof *r; i++) {
        a = (a ^ p[i]) * 1099511628211ull;
        b = (b ^ p[i]) * 0x100000001B3ull + i;
    }
    char id[33];
    snprintf(id, sizeof id, "%016llx%016llx", (unsigned long long)a, (unsigned long long)b);

    put(out, cap, &n, "{\"event_id\":\"%s\",\"sdk\":{\"name\":\"libdsupdate\",\"version\":\"1\"}}\n{\"type\":\"event\"}\n", id);
    put(out, cap, &n, "{\"event_id\":\"%s\",\"platform\":\"native\",\"level\":\"fatal\",\"release\":", id);
    char rel[80];
    snprintf(rel, sizeof rel, "%.31s@%.31s", r->app, r->version);
    put_str(out, cap, &n, rel, sizeof rel);
    put(out, cap, &n,
        ",\"exception\":{\"values\":[{\"type\":\"ARM9 exception\",\"value\":\"ARM9 exception at 0x%08x\","
        "\"mechanism\":{\"type\":\"nds_exception\",\"handled\":false},\"stacktrace\":{\"frames\":[",
        (unsigned)r->r[15]);
    for (uint32_t i = r->nframes; i-- > 0;) /* Sentry wants the oldest call first */
        put(out, cap, &n, "{\"instruction_addr\":\"0x%08x\"},", (unsigned)r->frames[i]);
    put(out, cap, &n, "{\"instruction_addr\":\"0x%08x\"}],\"registers\":{", (unsigned)r->r[15]);
    for (int i = 0; i < 16; i++)
        put(out, cap, &n, "%s\"r%d\":\"0x%08x\"", i ? "," : "", i, (unsigned)r->r[i]);
    put(out, cap, &n, "}}}]},\"contexts\":{\"device\":{\"model\":\"Nintendo DS\",\"arch\":\"arm\"}}}\n");
    return n >= cap ? -1 : (int)n;
}

/* https://KEY@HOST/PROJECT -> host, and "/api/PROJECT/envelope/?sentry_version=7&sentry_client=libdsupdate/1&sentry_key=KEY" */
int dsupdate_crash_endpoint(const char *dsn, char *host, size_t host_cap, char *path, size_t path_cap)
{
    static const char https[] = "https://";
    if (!dsn || strncmp(dsn, https, sizeof https - 1)) return -1;
    const char *key = dsn + sizeof https - 1;
    const char *at = strchr(key, '@');
    if (!at || at == key) return -1;
    const char *h = at + 1, *slash = strchr(h, '/');
    if (!slash || slash == h || !slash[1]) return -1;
    const char *proj = slash + 1;
    size_t pl = strcspn(proj, "/?#");
    if (!pl) return -1;
    int k = snprintf(host, host_cap, "%.*s", (int)(slash - h), h);
    if (k < 0 || (size_t)k >= host_cap) return -1;
    k = snprintf(path, path_cap, "/api/%.*s/envelope/?sentry_version=7&sentry_client=libdsupdate/1&sentry_key=%.*s",
                 (int)pl, proj, (int)(at - key), key);
    return k < 0 || (size_t)k >= path_cap ? -1 : 0;
}
