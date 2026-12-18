#include "dsupdate.h"
#include "dsupdate_internal.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) {                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);        \
            failures++;                                                \
        }                                                              \
    } while (0)

int main(void)
{
    /* version compare */
    CHECK(DSUPDATE_Newer("1.10.0", "1.9.2"));
    CHECK(!DSUPDATE_Newer("1.9.2", "1.10.0"));
    CHECK(DSUPDATE_Newer("v1.4.0", "1.3.9"));
    CHECK(DSUPDATE_Newer("2.0", "1.9.9"));
    CHECK(DSUPDATE_Newer("1.0.1", "1.0"));
    CHECK(!DSUPDATE_Newer("1.4.0", "1.4.0"));
    CHECK(!DSUPDATE_Newer("1.4.0", "v1.4.0"));
    CHECK(!DSUPDATE_Newer("latest", "1.0.0"));
    CHECK(!DSUPDATE_Newer("1.0.0", "nightly"));
    CHECK(!DSUPDATE_Newer(NULL, "1.0.0"));
    CHECK(!DSUPDATE_Newer("", ""));

    /* tag scan */
    char tag[24];
    const char *rel = "{\"url\":\"https://x\",\"author\":{\"login\":\"a\"},\"tag_name\":\"v1.5.0\",\"name\":\"PictoChat v1.5.0\","
                      "\"body\":\"mentions \\\"tag_name\\\": \\\"v9.9.9\\\"\"}";
    CHECK(dsupdate_find_tag(rel, strlen(rel), tag, sizeof tag) == 0 && !strcmp(tag, "1.5.0"));
    const char *spaced = "{ \"tag_name\" :  \"2.0.1\" }";
    CHECK(dsupdate_find_tag(spaced, strlen(spaced), tag, sizeof tag) == 0 && !strcmp(tag, "2.0.1"));
    const char *rolling = "{\"tag_name\":\"latest\"}";
    CHECK(dsupdate_find_tag(rolling, strlen(rolling), tag, sizeof tag) == -1);
    const char *nul = "{\"tag_name\":null}";
    CHECK(dsupdate_find_tag(nul, strlen(nul), tag, sizeof tag) == -1);
    const char *none = "{\"message\":\"Not Found\"}";
    CHECK(dsupdate_find_tag(none, strlen(none), tag, sizeof tag) == -1);
    const char *cut = "{\"tag_name\":\"v1.5";
    CHECK(dsupdate_find_tag(cut, strlen(cut), tag, sizeof tag) == -1);
    const char *toolong = "{\"tag_name\":\"v1.2.3.4.5.6.7.8.9.10.11.12.13.14\"}";
    CHECK(dsupdate_find_tag(toolong, strlen(toolong), tag, sizeof tag) == -1);

    /* HTTP head */
    const char *ok = "HTTP/1.1 200 OK\r\nContent-Type: x\r\n\r\n{\"a\":1}";
    CHECK(dsupdate_http_status(ok) == 200);
    CHECK(dsupdate_http_status("HTTP/1.0 404 Not Found\r\n\r\n") == 404);
    CHECK(dsupdate_http_status("garbage") == 0);
    CHECK(dsupdate_http_body(ok) && !strcmp(dsupdate_http_body(ok), "{\"a\":1}"));
    CHECK(dsupdate_http_body("HTTP/1.1 200 OK\r\nPartial: head") == NULL);

    /* cache file */
    char text[64], latest[24];
    long day;
    CHECK(dsupdate_cache_format(text, sizeof text, 20803, "1.4.5") > 0);
    CHECK(!strcmp(text, "checked=20803\nlatest=1.4.5\n"));
    CHECK(dsupdate_cache_parse(text, &day, latest, sizeof latest) && day == 20803 && !strcmp(latest, "1.4.5"));
    CHECK(dsupdate_cache_parse("latest=1.0.0\r\nchecked=5\r\n", &day, latest, sizeof latest) && day == 5 && !strcmp(latest, "1.0.0"));
    CHECK(!dsupdate_cache_parse("", &day, latest, sizeof latest) && day == -1);
    CHECK(!dsupdate_cache_parse("junk\n", &day, latest, sizeof latest));
    CHECK(dsupdate_cache_parse("checked=1\nlatest=1.2.3.4.5.6.7.8.9.10.11.12.13.14.15\n", &day, latest, sizeof latest) && strlen(latest) == 23);
    CHECK(dsupdate_cache_format(text, 8, 1, "1.0.0") == -1);

    /* crash record -> Sentry envelope */
    dsupdate_crash_record r;
    memset(&r, 0, sizeof r);
    r.magic = DSUPDATE_CRASH_MAGIC;
    r.size = sizeof r;
    snprintf(r.app, sizeof r.app, "MyApp");
    snprintf(r.version, sizeof r.version, "1.2.3");
    r.r[15] = 0x02001234;
    r.nframes = 2;
    r.frames[0] = 0x02005001;
    r.frames[1] = 0x02006000;
    r.check = dsupdate_crash_check(&r);
    CHECK(dsupdate_crash_valid(&r));
    char env[4096];
    int n = dsupdate_crash_envelope(&r, env, sizeof env);
    CHECK(n > 0 && strstr(env, "\"release\":\"MyApp@1.2.3\"") && strstr(env, "ARM9 exception at 0x02001234"));
    CHECK(n > 0 && strstr(env, "\"type\":\"event\"") && strstr(env, "\"instruction_addr\":\"0x02006000\""));
    /* the oldest call comes first: frames[1], frames[0], then the faulting pc */
    CHECK(n > 0 && strstr(env, "0x02006000") < strstr(env, "0x02005001"));
    CHECK(dsupdate_crash_envelope(&r, env, 100) == -1);
    r.r[3] ^= 1; /* damaged: the check no longer matches */
    CHECK(!dsupdate_crash_valid(&r) && dsupdate_crash_envelope(&r, env, sizeof env) == -1);
    char host[64], path[200];
    CHECK(dsupdate_crash_endpoint("https://abc123@o1.ingest.us.sentry.io/42", host, sizeof host, path, sizeof path) == 0);
    CHECK(!strcmp(host, "o1.ingest.us.sentry.io") && strstr(path, "/api/42/envelope/") && strstr(path, "sentry_key=abc123"));
    CHECK(dsupdate_crash_endpoint("http://abc@h/1", host, sizeof host, path, sizeof path) == -1);
    CHECK(dsupdate_crash_endpoint("https://@h/1", host, sizeof host, path, sizeof path) == -1);
    CHECK(dsupdate_crash_endpoint("https://k@h", host, sizeof host, path, sizeof path) == -1);

    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all host tests passed\n");
    return 0;
}
