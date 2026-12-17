#include "dsupdate_internal.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* The answer of GET /repos/<owner>/<repo>/releases/latest starts with the release's own fields, and
 * "tag_name" is one of them, long before the (nested) assets. A plain scan for the key is enough, and
 * keeps a JSON parser out of the DS's small RAM. */
int dsupdate_find_tag(const char *json, size_t len, char *out, size_t out_len)
{
    static const char key[] = "\"tag_name\"";
    if (!json || !out_len) return -1;
    for (size_t i = 0; i + sizeof key < len; i++) {
        if (memcmp(json + i, key, sizeof key - 1) != 0) continue;
        if (i > 0 && json[i - 1] == '\\') continue; /* inside a string that quotes it */
        size_t p = i + sizeof key - 1;
        while (p < len && isspace((unsigned char)json[p])) p++;
        if (p >= len || json[p] != ':') continue;
        p++;
        while (p < len && isspace((unsigned char)json[p])) p++;
        if (p >= len || json[p] != '"') return -1; /* null or something else */
        p++;
        size_t n = 0;
        while (p < len && json[p] != '"' && json[p] != '\\' && n + 1 < out_len) out[n++] = json[p++];
        if (p >= len || json[p] != '"') return -1; /* too long, escaped or cut off */
        out[n] = 0;
        long v[3];
        const char *t = out;
        if (*t == 'v' || *t == 'V') t++;
        if (!dsupdate_parse_version(t, v)) return -1;
        memmove(out, t, strlen(t) + 1);
        return 0;
    }
    return -1;
}

int dsupdate_http_status(const char *head)
{
    if (strncmp(head, "HTTP/1.", 7) != 0 || head[7] == 0 || head[8] != ' ') return 0;
    return atoi(head + 9);
}

const char *dsupdate_http_body(const char *buf)
{
    const char *sep = strstr(buf, "\r\n\r\n");
    return sep ? sep + 4 : NULL;
}
