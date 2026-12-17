#include "dsupdate.h"
#include "dsupdate_internal.h"
#include <ctype.h>
#include <stdlib.h>

int dsupdate_parse_version(const char *s, long v[3])
{
    if (*s == 'v' || *s == 'V') s++;
    int n = 0;
    v[0] = v[1] = v[2] = 0;
    while (n < 3 && isdigit((unsigned char)*s)) {
        v[n++] = strtol(s, (char **)&s, 10);
        if (*s != '.') break;
        s++;
    }
    return n;
}

int DSUPDATE_Newer(const char *a, const char *b)
{
    long x[3], y[3];
    if (!a || !b || !dsupdate_parse_version(a, x) || !dsupdate_parse_version(b, y)) return 0;
    for (int i = 0; i < 3; i++)
        if (x[i] != y[i]) return x[i] > y[i];
    return 0;
}
