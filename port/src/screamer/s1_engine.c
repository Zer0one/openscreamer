/*
 * s1_engine.c - Screamer as a host knows it: the entries of the contract (engine/engine.h),
 * and behind them the game's parts, one after another.
 *
 * THE ENTRIES.  The menu (s1_menu_run) and the race (s1_race) are still loops that show their
 * own pictures, so start, frame and stop are the bridge's (engine/flow.h): the parts run on a
 * coroutine and `frame` goes on to the next picture.  When the menu is left for the launcher
 * (launcher/launcher_engine.c), the flow ends and `frame` tells the host.
 *
 *   start   nothing runs yet; the first frame begins the first part
 *   frame   to the next picture of the menu, the intro or the race in hand
 *   sound   the mixer's frames (common/sound.c): the effects, the voice, the music chip
 *   save    not yet (stage A6)
 *   stop    the bridge's: sound closed, the program's memory and variables put back.  So
 *           nothing here asks to be called at the program's end (atexit)
 *
 * What stays over a stop is what Screamer keeps between its own parts: the options its menu
 * left for the race (OS_CAR, OS_INTRO_DONE ...).
 *
 * A PART.  With no arguments the intro, or the menu; with a track on the command line a race
 * on it.  A part names the next (os_next) and ends; the bridge begins that one from the
 * program's untouched state.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/sound.h"
#include "screamer/s1_engine.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_loading.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_save.h"

/* a part: what every part begins with, then Screamer's own.  A race goes by steps
   (s1_race.c); the menu is still a loop, on a coroutine the flow makes for it (engine/flow.h) */
static int loop(int argc, char **argv)
{
    part_begin(argc, argv);
    return s1_part(argc, argv);
}

static int part(int argc, char **argv)
{
    if (argc >= 2) return loop(argc, argv);      /* (a track on the command line: the race) */
    return os_flow_loop(loop, argc, argv);
}

static os_instance *start(const os_start *how)
{
    return (os_instance *)os_flow_start(part, 1u << OS_GAME_SCREAMER, how);
}

static void frame(os_instance *game, const os_frame_in *in, os_frame_out *out)
{
    (void)in;                               /* (the loops ask the clock themselves and always draw: engine.h) */
    os_flow_frame((os_flow *)game, out);
}

static void sound(os_instance *game, int16_t *frames, int count)
{
    (void)game;
    snd_frames(frames, count);
}

static void stop(os_instance *game)
{
    os_flow_stop((os_flow *)game);
    s1_race_order_end();                    /* an order is for one race: a game started again has none */
}

/* CONTENT.  Sixteen containers of DATA (the six tracks, and the six driven the other way) and
   nine of GFX; the six high-resolution ones are wanted too, but the game runs without them. */
static const char *const content_data[] = { "GEN", "LOCAL", "MUSIC", "SOUND", "MAP1", "MAP2", "MAP3", "MAP4", "MAP5", "MAP6",
                                            "MAP1I", "MAP2I", "MAP3I", "MAP4I", "MAP5I", "MAP6I", NULL };
static const char *const content_gfx[]  = { "GAME", "GRAF", "MENU", "MAP1L", "MAP2L", "MAP3L", "MAP4L", "MAP5L", "MAP6L", NULL };
static const char *const content_high[] = { "MAP1H", "MAP2H", "MAP3H", "MAP4H", "MAP5H", "MAP6H", NULL };
static const os_content content = { content_data, content_gfx, NULL, NULL, content_high, 0 };

const os_engine s1_engine = {
    OS_GAME_SCREAMER, "Screamer",
    &content,
    start, frame, sound,
    NULL, NULL, NULL,
    stop
};

int s1_part(int argc, char **argv)
{
    /*
     * With no arguments: the menu.  It hands over to the race by starting a
     * part with the track on the command line and its order in Screamer's
     * kept record (s1_race_order.h) -- a clean slate for the track's own
     * palette, materials and scene -- and the race comes back here the same
     * way when it is left with ESC.
     */
    if (argc < 2) {
        s1_race_order order;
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
            && !getenv("OS_MENU_KEYS") && !getenv("OS_FROM_RACE")
            && !(os_both_games() && !getenv("OS_GAME_CHOSEN"))) {    /* (no game chosen on the launcher: a test's page of the menu) */
            what = 2;                            /* 0x10092: the intro comes before the menu */
            s1_race_order_from_options(&order);  /* (no menu says anything now: the run's switches, */
            s1_menu_settings(&order);            /* and the options page as it was left, if it was) */
            order.car = 0;
        } else what = s1_menu_run(&order);
        if (!what) return 0;
        order.intro = what == 2;
        if (what == 2) {
            /* 0x277af: the track goes round the six, one on every time */
            s1_save_load();
            g_save.intro = (g_save.intro + 1) % 6;
            s1_save_write();
            order.track = g_save.intro + 1;
        }
        setenv("OS_INTRO_DONE", "1", 1);
        s1_race_order_give(&order);
        const int track = order.track;
        char dir[64], num[16];
        /* 0x2a264: a track over 6 is that track less 6 with the reversed option on */
        snprintf(dir, sizeof dir, "build/dec/MAP%d%s", track > 6 ? track - 6 : track, track > 6 ? "I" : "");
        snprintf(num, sizeof num, "%d", track > 6 ? track - 6 : track);
        if (what != 2 && !s1_loading_show(track > 6 ? track - 6 : track, order.cheat)) return 0;
        res_started();           /* handing over is not dying: the mark must not outlive this part */
        os_next(3, dir, num);
        return 0;
    }
    return s1_race(argc, argv);
}
