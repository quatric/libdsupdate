/* Checks GitHub for a newer release and prints the answer on the top screen. */
#include <stdio.h>
#include <time.h>
#include <dswifi9.h>
#include <nds.h>
#include <dsupdate.h>

#define APP_VERSION "1.0.0"

int main(void)
{
    consoleDemoInit();
    printf("Joining Wi-Fi...\n");
    if (!Wifi_InitDefault(WFC_CONNECT | WIFI_ATTEMPT_DSI_MODE)) {
        printf("No Wi-Fi connection.\n");
    } else {
        printf("Checking for updates...\n");
        char latest[24];
        int r = DSUPDATE_Check("quatric", "libdsupdate", "DSUpdateExample", APP_VERSION, time(NULL), latest, sizeof latest);
        if (r == DSUPDATE_NEWER) printf("Version %s is available (you have %s).\n", latest, APP_VERSION);
        else if (r == DSUPDATE_CURRENT) printf("You have the newest version.\n");
        else printf("Could not find out.\n");
    }
    printf("\nPress START to exit.\n");
    for (;;) {
        swiWaitForVBlank();
        scanKeys();
        if (keysDown() & KEY_START) break;
    }
    return 0;
}
