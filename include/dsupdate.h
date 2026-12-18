/* libdsupdate: check GitHub for a newer release of a Nintendo DS / DSi homebrew app (BlocksDS).
 * The DS counterpart of lib3dsupdate, libwiiupdate and libwiiuupdate.
 *
 * The app brings the Wi-Fi up first (Wifi_InitDefault) and then asks once, for example after the Wi-Fi
 * connects:
 *
 *     char latest[24];
 *     if (DSUPDATE_Check("quatric", "MyApp", "MyApp", APP_VERSION, time(NULL), latest, sizeof latest) == 1)
 *         show_popup("Version %s is available (you have %s).", latest, APP_VERSION);
 *
 * The DS has no threads, so the check blocks for a few seconds (one TLS connection to api.github.com): show a
 * "Checking for updates..." box first. The answer is kept in fat:/<dir>/update.txt so the DS only goes online
 * once a day. Failures are silent: no network or no reply just means no notice.
 *
 * Links against BlocksDS's Mbed TLS (-lmbedtls -lmbedx509 -lmbedcrypto) and DSWiFi. The certificate chain
 * of api.github.com is checked against the bundled USERTrust ECC root; certificate dates are not checked,
 * since many console clocks are wrong.
 */
#ifndef DSUPDATE_H
#define DSUPDATE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DSUPDATE_NEWER 1   /* a newer release exists */
#define DSUPDATE_CURRENT 0 /* this is the newest release (or there is none yet) */
#define DSUPDATE_UNKNOWN -1 /* could not find out */

/* 1 when a and b are version numbers and a is newer than b ("1.10.0" is newer than "1.9.2"; a leading "v" is
 * ignored), else 0. */
int DSUPDATE_Newer(const char *a, const char *b);

/* Asks whether owner/repo has a release newer than `current`. GitHub's "Latest" release counts: the highest
 * numbered one that is not a draft or prerelease, so rolling tags such as "latest" are ignored.
 *
 *  dir      the app's folder on the card ("MyApp" for fat:/MyApp/update.txt); NULL keeps no cache
 *  now      the console clock, seconds since 1970 (time(NULL)); decides if the cached answer is still fresh
 *  latest   receives the newest version, without a leading "v" (may be NULL)
 *
 * Returns DSUPDATE_NEWER, DSUPDATE_CURRENT or DSUPDATE_UNKNOWN. With no network but an older cached answer it
 * goes by that answer. */
int DSUPDATE_Check(const char *owner, const char *repo, const char *dir, const char *current, long now,
                   char *latest, size_t latest_len);

/* Why the last DSUPDATE_Check could not ask, for logs ("TLS handshake (-0x7780)"); NULL when it did. */
const char *DSUPDATE_LastError(void);

/* Crash reports. DSUPDATE_CrashInit installs an exception handler that saves a small record at `path` (for example
 * "fat:/MyApp/crash.bin": registers and call-stack addresses, no files or names) and then shows libnds's normal
 * crash screen. Nothing is sent from the crash. At the next start ask the user; only a yes sends it to the Sentry
 * project of `dsn` (https://KEY@HOST/PROJECT, a send-only key). Call CrashInit once, after the card is mounted
 * (fatInitDefault) and before the app's own exception handler, if it sets one.
 *
 *     DSUPDATE_CrashInit("MyApp", APP_VERSION, CRASH_DSN, "fat:/MyApp/crash.bin");
 *     ... after the Wi-Fi is up (or let CrashConsole join it):
 *     DSUPDATE_CrashConsole();     // asks on the console: A sends, B drops it, no answer keeps it
 *
 * Apps with their own screens use CrashPending / CrashSend / CrashDiscard instead. CrashSend needs the Wi-Fi up
 * and blocks for a few seconds; it returns the HTTP status (2xx: sent), 0 for no record, -1 for no reply. */
int DSUPDATE_CrashInit(const char *app, const char *version, const char *dsn, const char *path);
void DSUPDATE_CrashStop(void);
int DSUPDATE_CrashPending(void);
void DSUPDATE_CrashDiscard(void);
int DSUPDATE_CrashSend(void);
int DSUPDATE_CrashConsole(void);

#ifdef __cplusplus
}
#endif

#endif
