#include "dsupdate.h"
#include "dsupdate_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define HOST "api.github.com"
#define BODY_LEN (12 * 1024)

static void cache_path(char *out, size_t len, const char *dir) { snprintf(out, len, "fat:/%s/update.txt", dir); }

static int cache_read(const char *dir, long *day, char *latest, size_t latest_len)
{
    char path[96], text[96];
    cache_path(path, sizeof path, dir);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    return dsupdate_cache_parse(text, day, latest, latest_len);
}

static void cache_write(const char *dir, long day, const char *latest)
{
    char path[96], text[64];
    if (dsupdate_cache_format(text, sizeof text, day, latest) < 0) return;
    snprintf(path, sizeof path, "fat:/%s", dir);
    mkdir(path, 0777);
    cache_path(path, sizeof path, dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

/* 0 and latest filled ("" when there is no release yet), or -1 */
static int ask_github(const char *owner, const char *repo, char *latest, size_t latest_len)
{
    char path[160], agent[96];
    snprintf(path, sizeof path, "/repos/%s/%s/releases/latest", owner, repo);
    snprintf(agent, sizeof agent, "libdsupdate (%s/%s)", owner, repo);
    char *body = malloc(BODY_LEN);
    if (!body) return -1;
    int status = dsupdate_https_get(HOST, path, agent, body, BODY_LEN);
    int ret = -1;
    if (status == 404) {
        latest[0] = 0;
        ret = 0;
    } else if (status == 200 && dsupdate_find_tag(body, strlen(body), latest, latest_len) == 0) {
        ret = 0;
    }
    free(body);
    return ret;
}

int DSUPDATE_Check(const char *owner, const char *repo, const char *dir, const char *current, long now,
                   char *latest, size_t latest_len)
{
    char cached[DSUPDATE_VERSION_LEN] = "", found[DSUPDATE_VERSION_LEN];
    long day = now / 86400, checked = -1;
    int have = dir && cache_read(dir, &checked, cached, sizeof cached);
    if (latest && latest_len) latest[0] = 0;
#define ANSWER(v, r)                                                           \
    do {                                                                       \
        if (latest && latest_len) snprintf(latest, latest_len, "%s", (v));     \
        return (r);                                                            \
    } while (0)
    /* asked today already: the answer is on the card */
    if (have && checked == day && now > DSUPDATE_MIN_CLOCK)
        ANSWER(cached, DSUPDATE_Newer(cached, current) ? DSUPDATE_NEWER : DSUPDATE_CURRENT);
    if (ask_github(owner, repo, found, sizeof found) < 0) {
        /* offline: go by what was heard last time */
        if (have && DSUPDATE_Newer(cached, current)) ANSWER(cached, DSUPDATE_NEWER);
        return DSUPDATE_UNKNOWN;
    }
    if (dir) cache_write(dir, now > DSUPDATE_MIN_CLOCK ? day : 0, found);
    ANSWER(found, DSUPDATE_Newer(found, current) ? DSUPDATE_NEWER : DSUPDATE_CURRENT);
}
