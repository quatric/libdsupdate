#ifndef DSUPDATE_INTERNAL_H
#define DSUPDATE_INTERNAL_H

#include <stddef.h>

#define DSUPDATE_VERSION_LEN 24
/* A cached answer counts for a day, once the clock is plausible (after September 2020) */
#define DSUPDATE_MIN_CLOCK 1600000000L

/* Pure helpers, also built for the host tests. */

/* "v1.4.0" -> 3 numbers; returns how many were read (0: not a version). Trailing text is ignored. */
int dsupdate_parse_version(const char *s, long v[3]);

/* The release's "tag_name" from the GitHub API's JSON, without a leading "v", as a version number.
 * Returns 0, or -1 when there is no such key or it is not a version. */
int dsupdate_find_tag(const char *json, size_t len, char *out, size_t out_len);

/* The HTTP status of a response head, or 0. */
int dsupdate_http_status(const char *head);
/* Start of the body (after the blank line), or NULL while the head is incomplete. */
const char *dsupdate_http_body(const char *buf);

/* update.txt: "checked=<days since 1970>\nlatest=<version>\n" */
int dsupdate_cache_parse(const char *text, long *day, char *latest, size_t latest_len);
int dsupdate_cache_format(char *out, size_t out_len, long day, const char *latest);

/* DS only */
/* One HTTPS GET to api.github.com; fills body (NUL-terminated, at most body_len-1 bytes of the start of it).
 * Returns the HTTP status, or 0 when it failed. */
int dsupdate_https_get(const char *host, const char *path, const char *agent, char *body, size_t body_len);

/* The same, or a POST of `post` (post_len bytes, Content-Type ctype) when post is not NULL; the reply's start goes
 * into body. Returns the HTTP status, or 0. */
int dsupdate_https_request(const char *host, const char *path, const char *agent, const char *ctype, const char *post,
                           size_t post_len, char *body, size_t body_len);

/* Crash reports. A record is what the exception handler saves: fixed size, registers and call-stack addresses only. */
#include <stdint.h>
#define DSUPDATE_CRASH_MAGIC 0x52435344u /* "DSCR" */
#define DSUPDATE_CRASH_FRAMES 24
typedef struct {
    uint32_t magic, size;
    char app[32], version[32];
    uint32_t r[16]; /* r0..r15 at the exception */
    uint32_t nframes;
    uint32_t frames[DSUPDATE_CRASH_FRAMES];
    uint32_t check;
} dsupdate_crash_record;

uint32_t dsupdate_crash_check(const dsupdate_crash_record *r);
int dsupdate_crash_valid(const dsupdate_crash_record *r);
/* The Sentry envelope for a record; its length, or -1 when it does not fit. */
int dsupdate_crash_envelope(const dsupdate_crash_record *r, char *out, size_t cap);
/* Host and path of the envelope endpoint for a DSN (https://KEY@HOST/PROJECT); 0 or -1. */
int dsupdate_crash_endpoint(const char *dsn, char *host, size_t host_cap, char *path, size_t path_cap);

#endif
