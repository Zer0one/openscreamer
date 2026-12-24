/*
 * s1_engine.c - Screamer's parts, one after another.  With no arguments the intro, or the
 * menu; with a track on the command line a race on it.  A part names the next (os_next) and
 * ends; main() begins that one from the program's untouched state.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "host/settings.h"
#include "screamer/s1_engine.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_loading.h"
#include "screamer/s1_save.h"

int s1_part(int argc, char **argv)
{
    /*
     * With no arguments: the menu.  It hands over to the race by starting the
     * program again with the track on the command line and the car in OS_CAR
     * -- a clean slate for the track's own palette, materials and scene --
     * and the race comes back here the same way when it is left with ESC.
     */
    if (argc < 2) {
        int track = 1, car = 0;
        int what = 0;
        if (getenv("OS_CYCLETEST")) {            /* a test: menu -> race -> menu ... n times, then how much memory is held */
            int n = getenv("OS_CYCLE_AT") ? atoi(getenv("OS_CYCLE_AT")) : 0;
            char v[16];
            FILE *f = fopen("/proc/self/statm", "r");
            long pages = 0, res = 0;
            if (f) { if (fscanf(f, "%ld %ld", &pages, &res) != 2) res = 0; fclose(f); }
            printf("cycle %d: %ld MB held\n", n, res * 4096 / 1048576);
            fflush(stdout);
            if (n >= atoi(getenv("OS_CYCLETEST"))) return 0;
            snprintf(v, sizeof v, "%d", n + 1);
            setenv("OS_CYCLE_AT", v, 1);
        }
        if (!getenv("OS_INTRO_DONE") && !getenv("OS_NOINTRO") && !getenv("OS_MENU_SHOT")
            && !getenv("OS_MENU_KEYS") && !getenv("OS_CHAMP") && !getenv("OS_FROM_RACE")
            && !(os_both_games() && !getenv("OS_GAME_CHOSEN")))      /* (both games: the page that chooses comes first) */
            what = 2;                            /* 0x10092: the intro comes before the menu */
        else what = s1_menu_run(&track, &car);
        if (!what) return 0;
        if (what == 2) {
            /* 0x277af: the track goes round the six, one on every time */
            s1_save_load();
            g_save.intro = (g_save.intro + 1) % 6;
            s1_save_write();
            track = g_save.intro + 1;
            setenv("OS_INTRO", "1", 1);
        } else unsetenv("OS_INTRO");
        setenv("OS_INTRO_DONE", "1", 1);
        char dir[64], num[16], carnum[16];
        /* 0x2a264: a track over 6 is that track less 6 with the reversed option on */
        snprintf(dir, sizeof dir, "build/dec/MAP%d%s", track > 6 ? track - 6 : track, track > 6 ? "I" : "");
        snprintf(num, sizeof num, "%d", track > 6 ? track - 6 : track);
        snprintf(carnum, sizeof carnum, "%d", car);
        setenv("OS_CAR", carnum, 1);
        setenv("OS_FROM_MENU", "1", 1);
        if (what != 2 && !s1_loading_show(track > 6 ? track - 6 : track)) return 0;
        res_started();           /* handing over is not dying: the mark must not outlive this part */
        os_next(3, dir, num);
        return 0;
    }
    return s1_race(argc, argv);
}
