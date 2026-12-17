#include "dsupdate_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int dsupdate_cache_parse(const char *text, long *day, char *latest, size_t latest_len)
{
    *day = -1;
    if (latest_len) latest[0] = 0;
    for (const char *p = text; *p;) {
        size_t n = strcspn(p, "\r\n");
        if (n > 8 && !strncmp(p, "checked=", 8)) *day = atol(p + 8);
        else if (n > 7 && !strncmp(p, "latest=", 7) && latest_len) {
            size_t m = n - 7 < latest_len - 1 ? n - 7 : latest_len - 1;
            memcpy(latest, p + 7, m);
            latest[m] = 0;
        }
        p += n;
        p += strspn(p, "\r\n");
    }
    return *day >= 0;
}

int dsupdate_cache_format(char *out, size_t out_len, long day, const char *latest)
{
    int n = snprintf(out, out_len, "checked=%ld\nlatest=%s\n", day, latest);
    return n > 0 && (size_t)n < out_len ? n : -1;
}
