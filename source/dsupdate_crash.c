/* Crash reports for the DS: the exception handler saves a small record on the card (registers and call-stack
 * addresses); at the next start the app asks the user, and only a yes sends it to Sentry. */
#include <dswifi9.h>
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "dsupdate.h"
#include "dsupdate_internal.h"

static dsupdate_crash_record rec;
static char crash_path[96];
static char crash_dsn[160];
static char crash_app[32], crash_version[32];
static VoidFn prev_handler;

/* Main RAM (the DSi has 16 MB) and DTCM, where the stack lives. */
static int readable(uint32_t a, uint32_t n)
{
    if (a & 1) return 0;
    if (a >= 0x02000000u && a + n <= 0x03000000u) return 1;
    if (a >= 0x0B000000u && a + n <= 0x0B004000u) return 1;
    return 0;
}

/* Is v a return address: Thumb or ARM code in RAM, right after a BL/BLX? */
static int return_address(uint32_t v)
{
    uint32_t a = v & ~1u;
    if (v & 1) {
        if (!readable(a - 4, 4)) return 0;
        uint16_t hi = *(volatile uint16_t *)(a - 4), lo = *(volatile uint16_t *)(a - 2);
        return (hi & 0xF800) == 0xF000 && (lo & 0xE800) == 0xE800;
    }
    if (!readable(a - 4, 4)) return 0;
    uint32_t in = *(volatile uint32_t *)(a - 4);
    return (in & 0x0F000000) == 0x0B000000 || (in & 0x0FFFFFF0) == 0x012FFF30;
}

static void crash_handler(void)
{
    memset(&rec, 0, sizeof rec);
    rec.magic = DSUPDATE_CRASH_MAGIC;
    rec.size = sizeof rec;
    snprintf(rec.app, sizeof rec.app, "%s", crash_app);
    snprintf(rec.version, sizeof rec.version, "%s", crash_version);
    for (int i = 0; i < 16; i++)
        rec.r[i] = (uint32_t)exceptionRegisters[i];

    /* No frame pointers: scan the stack for words that look like return addresses. */
    uint32_t sp = rec.r[13] & ~3u;
    for (uint32_t i = 0; i < 512 && rec.nframes < DSUPDATE_CRASH_FRAMES; i++) {
        uint32_t at = sp + 4 * i;
        if (!(readable(at & ~1u, 4) || (at >= 0x0B000000u && at + 4 <= 0x0B004000u))) break;
        uint32_t v = *(volatile uint32_t *)at;
        if (return_address(v)) rec.frames[rec.nframes++] = v;
    }
    rec.check = dsupdate_crash_check(&rec);

    if (crash_path[0]) {
        FILE *f = fopen(crash_path, "wb");
        if (f) {
            fwrite(&rec, 1, sizeof rec, f);
            fclose(f);
        }
    }
    if (prev_handler) prev_handler(); /* the normal crash screen */
    for (;;)
        swiWaitForVBlank();
}

int DSUPDATE_CrashInit(const char *app, const char *version, const char *dsn, const char *path)
{
    if (!app || !version || !dsn || !path) return -1;
    snprintf(crash_app, sizeof crash_app, "%s", app);
    snprintf(crash_version, sizeof crash_version, "%s", version);
    snprintf(crash_dsn, sizeof crash_dsn, "%s", dsn);
    snprintf(crash_path, sizeof crash_path, "%s", path);
    if (!prev_handler) {
        /* the handler libnds has now, or its default one */
        prev_handler = exceptionC;
        if (!prev_handler) {
            defaultExceptionHandler();
            prev_handler = exceptionC;
        }
    }
    setExceptionHandler(crash_handler);
    return 0;
}

void DSUPDATE_CrashStop(void)
{
    if (prev_handler) {
        setExceptionHandler(prev_handler);
        prev_handler = NULL;
    }
}

/* Reads the saved record; 1 when there is a whole one. A damaged file is removed. */
static int load(dsupdate_crash_record *out)
{
    if (!crash_path[0]) return 0;
    FILE *f = fopen(crash_path, "rb");
    if (!f) return 0;
    size_t got = fread(out, 1, sizeof *out, f);
    fclose(f);
    if (got == sizeof *out && dsupdate_crash_valid(out)) return 1;
    unlink(crash_path);
    return 0;
}

int DSUPDATE_CrashPending(void)
{
    static dsupdate_crash_record tmp;
    return load(&tmp);
}

void DSUPDATE_CrashDiscard(void)
{
    if (crash_path[0]) unlink(crash_path);
}

int DSUPDATE_CrashSend(void)
{
    static dsupdate_crash_record saved;
    if (!load(&saved)) return 0;

    char host[96], path[320];
    if (dsupdate_crash_endpoint(crash_dsn, host, sizeof host, path, sizeof path) < 0) return -1;
    char *body = malloc(4096);
    if (!body) return -1;
    int len = dsupdate_crash_envelope(&saved, body, 4096);
    if (len < 0) {
        free(body);
        unlink(crash_path);
        return -1;
    }
    char reply[96];
    int status = dsupdate_https_request(host, path, "libdsupdate", "application/x-sentry-envelope", body, (size_t)len,
                                        reply, sizeof reply);
    free(body);
    /* Sent, or refused for good (a wrong DSN will not get better): drop it. No reply, a busy server (429) or a
     * server error: keep it for the next run. */
    if ((status >= 200 && status < 300) || (status >= 400 && status < 500 && status != 429)) unlink(crash_path);
    return status;
}

int DSUPDATE_CrashConsole(void)
{
    if (!DSUPDATE_CrashPending()) return 0;
    printf("\nThe app crashed the last time it ran.\nSend the crash report to help fix it?\n"
           "It holds the error, registers and call-stack\naddresses, the version, and your Wi-Fi's IP\naddress "
           "as any internet request does.\n\nA: Send   B: Don't send\n");
    for (int frames = 0; frames < 60 * 20; frames++) { /* no answer: keep it for next time */
        swiWaitForVBlank();
        scanKeys();
        u32 down = keysDown();
        if (down & KEY_B) {
            DSUPDATE_CrashDiscard();
            printf("Not sent.\n");
            return 0;
        }
        if (down & KEY_A) {
            if (Wifi_AssocStatus() != ASSOCSTATUS_ASSOCIATED) {
                printf("Joining Wi-Fi...\n");
                if (!Wifi_InitDefault(WFC_CONNECT | WIFI_ATTEMPT_DSI_MODE)) {
                    printf("No Wi-Fi. Try again next time.\n");
                    return -1;
                }
            }
            printf("Sending...\n");
            int st = DSUPDATE_CrashSend();
            if (st >= 200 && st < 300)
                printf("Sent. Thank you.\n");
            else if (st >= 400 && st < 500 && st != 429)
                printf("Refused, so it was dropped.\n");
            else
                printf("Couldn't send it. You'll be asked\nagain next time.\n");
            return st;
        }
    }
    return 0;
}
