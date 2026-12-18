# libdsupdate
Checks GitHub for a newer release of a Nintendo DS / DSi homebrew app, built on
[BlocksDS](https://blocksds.skylyrac.net). The DS counterpart of
[lib3dsupdate](https://github.com/quatric/lib3dsupdate),
[libwiiupdate](https://github.com/quatric/libwiiupdate) and
[libwiiuupdate](https://github.com/quatric/libwiiuupdate).

- Asks the GitHub releases API over HTTPS (TLS from BlocksDS's Mbed TLS) and compares the
  newest release tag with the running version. The certificate chain and host name are
  verified against the bundled USERTrust ECC root; dates are not checked, since many
  console clocks are wrong
- Uses GitHub's "Latest" release: the highest numbered, non-prerelease tag, so rolling tags
  such as `latest` are ignored
- The DS has no threads, so the check blocks for a few seconds (one TLS handshake). Draw
  "Checking for updates..." first. The answer is kept in `fat:/<dir>/update.txt` so the DS only
  goes online once a day
- Failures are quiet: no network or no reply just means no notice
- It only tells you about the update; installing it over the running ROM is not done

## Build
Needs BlocksDS with Mbed TLS (`wf-pacman -Sy blocksds-mbedtls`).
```sh
export WONDERFUL_TOOLCHAIN=/opt/wonderful
export BLOCKSDS=$WONDERFUL_TOOLCHAIN/thirdparty/blocksds/core
export BLOCKSDSEXT=$WONDERFUL_TOOLCHAIN/thirdparty/blocksds/external
make            # produces lib/libdsupdate.a
make test       # host tests of the version compare, tag scan and cache file (plain gcc)
make -C example # a small app that checks and prints the answer
```

## Usage
Add the library to your ROM's makefile (BlocksDS's `LIBDIRS` entries hold an `include/` and a
`lib/` folder, so the library's own folder works as it is):
```make
LIBS    := -ldsupdate -ldswifi9 -lnds9 -lmbedtls -lmbedx509 -lmbedcrypto
LIBDIRS := path/to/libdsupdate $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds $(BLOCKSDSEXT)/mbedtls
```
Bring the Wi-Fi up, then ask once, for example before joining a server:
```c
#include <dsupdate.h>

char latest[24];
if (DSUPDATE_Check("quatric", "MyApp", "MyApp", APP_VERSION, time(NULL), latest, sizeof latest) == DSUPDATE_NEWER)
    show_popup("Version %s is available (you have %s).", latest, APP_VERSION);
```
`DSUPDATE_Check` returns `DSUPDATE_NEWER`, `DSUPDATE_CURRENT` or `DSUPDATE_UNKNOWN`. The folder
name (`"MyApp"`) is where `update.txt` goes on the card; pass `NULL` for no cache.
`DSUPDATE_LastError()` says in words why the last check could not ask (for logs).
`DSUPDATE_Newer(a, b)` compares two version numbers (`1.10.0` is newer than `1.9.2`).

## License
AGPL-3.0, like the other update libraries.

## Crash reports

`DSUPDATE_CrashInit(app, version, dsn, path)` installs an exception handler that saves a small record at `path`
(for example `fat:/MyApp/crash.bin`) and then shows libnds's normal crash screen. The record holds the registers, the
version and call-stack addresses; no files or names. Nothing is sent from the crash. At the next start the app asks
the user (`DSUPDATE_CrashConsole()` does it on the text console: A sends, B drops the record, no answer keeps it for
next time; apps with their own screens use `DSUPDATE_CrashPending` / `CrashSend` / `CrashDiscard`) and only a yes
sends it to the Sentry project of `dsn`. The sender's IP address reaches Sentry as with any internet request, so
turn on "Prevent Storing of IP Addresses" in the project's settings.

```c
fatInitDefault();
DSUPDATE_CrashInit("MyApp", APP_VERSION, CRASH_DSN, "fat:/MyApp/crash.bin");
/* ... after the Wi-Fi is up, or let CrashConsole join it */
DSUPDATE_CrashConsole();
```

Reports carry addresses only; upload the ELF with `sentry-cli` to symbolicate. The handler writes to the card from the
exception, so a crash in the middle of a card write may leave no record. Tested in melonDS (Wi-Fi through its
built-in AP): the record is written, read back and posted. melonDS without a BIOS dump does not deliver the CPU
exception vector, so the test enters the installed handler directly.
