/*
 * s2_engine.c - Screamer 2's parts, one after another.  With no arguments the menu, the game's
 * own or the port's plain one; with a track on the command line a race on it.  A part names
 * the next (os_next) and ends; main() begins that one from the program's untouched state.
 */

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "screamer2/s2_engine.h"
#include "screamer2/s2_menu_host.h"
#include "screamer2/s2_menu_plain.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_sim.h"

int s2_part(int argc, char **argv)
{
    if (argc < 2) {
        /* SCREAMER 2: the game's own menu (s2_menu3d, S2-5zq), which starts its races and has
           them come back to it.  A test switch that picks the race (OS_S2PHYS, OS_S2ROBOT,
           OS_NOMENU ...) goes straight to the track of OS_TRACK and leaves the program after it
           -- unless OS_S2MENU3D=1 asks for the game's menu all the same (the menu's tests);
           OS_S2PLAINMENU=1: the port's own plain menu (s2_menu), as before the game's was in */
        if (!s2_available()) {
            fprintf(stderr, "Screamer 2 is not in this build\n");
            return 0;
        }
        char dir[64], num[16];
        int track = getenv("OS_TRACK") ? atoi(getenv("OS_TRACK")) : 1;
        const int straight = getenv("OS_NOMENU") || getenv("OS_S2PHYS") || getenv("OS_S2ROBOT") || getenv("OS_S2SCRIPT") || getenv("OS_SNDWAV")
                          || getenv("OS_FRAMELOG") || getenv("OS_SNDLOG") || !strcmp(SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "", "dummy")
                          || (getenv("SDL_VIDEODRIVER") && !strcmp(getenv("SDL_VIDEODRIVER"), "dummy") && !getenv("OS_S2MENU_SHOT"));
        const char *m3 = getenv("OS_S2MENU3D");
        if ((m3 && atoi(m3) != 0) || (!straight && !getenv("OS_S2PLAINMENU") && !(m3 && atoi(m3) == 0))) { s2_menu3d(); return 0; }
        if (straight) { if (getenv("OS_FROM_RACE")) return 0; }
        else { track = s2_menu(); if (!track) return 0; setenv("OS_FROM_MENU", "1", 1); }
        if (track < 1 || track > 7) track = 1;
        snprintf(dir, sizeof dir, "build/dec/MAP%d", track);
        snprintf(num, sizeof num, "%d", track);
        os_next(3, dir, num);
        return 0;
    }
    return s2_race(argc, argv);
}
