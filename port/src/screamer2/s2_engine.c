/*
 * s2_engine.c - Screamer 2 as a host knows it: the entries of the contract (engine/engine.h),
 * and behind them the game's parts, one after another.
 *
 * THE ENTRIES.  The race and the port's plain menu go by steps, a picture each, so start,
 * frame and stop are the flow's (engine/flow.h): `frame` goes on to the next picture.  The
 * game's own menu (s2_menu3d) shows its pictures from inside the game's routines, at 26
 * places: it is the one part that keeps a loop on a coroutine.
 *
 *   start   nothing runs yet; the first frame begins the first part
 *   frame   to the next picture of the menu, the race or the replay in hand
 *   sound   the mixer's frames (common/sound.c): the game's voices and its CD's music
 *   save    not yet (stage A6)
 *   stop    the flow's: sound closed, the pictures on the graphics card let go, the program's
 *           memory and variables put back.  So nothing here asks to be called at the program's
 *           end (atexit)
 *
 * What stays over a stop is what Screamer 2 keeps between its own parts, in the program's kept
 * memory (os_slot: the menu and its choices, the race's result, the recorded race, the
 * championship) and in the options.
 *
 * A PART.  With no arguments the menu, the game's own or the port's plain one; with a track on
 * the command line a race on it.  A part names the next (os_next) and ends; the flow begins
 * that one from the program's untouched state.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/sound.h"
#include "screamer2/s2_engine.h"
#include "screamer2/s2_menu_host.h"
#include "screamer2/s2_menu_plain.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_race_order.h"
#include "screamer2/s2_sim.h"

/* a part: what every part begins with, then Screamer 2's own.  The race and the port's plain
   menu go by steps; the game's own menu, converted from the program, is a loop on a coroutine
   the flow makes for it (engine/flow.h) */
static int part(int argc, char **argv)
{
    part_begin(argc, argv);
    return s2_part(argc, argv);
}

static os_instance *start(const os_start *how)
{
    return (os_instance *)os_flow_start(part, 1u << OS_GAME_SCREAMER2, how);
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
    s2_race_order_end();                    /* an order is for one race: a game started again has none */
}

/* CONTENT.  Every container the port opens -- the 256-colour sets, the names ending in 1
   (s2_routines.h passes '1' wherever the game's names take the set); the 65K-colour ones end in
   2 and are asked for with that form alone.  A missing menu room or menu car was a black
   picture and no message.  Those of the menus and the second look are only looked for, not
   read: reading them all through too took another 2.6 s from an SD card (36 MB, 2026-10-18) */
static const char *const content_data[] = { "GEN", "GAME", "LOCAL", "SOUND", "MAP1", "MAP2", "MAP3", "MAP4", "MAP5", "MAP6", "MAP7", NULL };
static const char *const content_gfx[]  = { "GAME1", "GRAF1", "MAP1L01", "MAP2L01", "MAP3L01", "MAP4L01", "MAP5L01", "MAP6L01", "MAP7L01",
                                            "MAP1L11", "MAP2L11", "MAP3L11", "MAP4L11", "MAP6L11",
                                            "CARS101", "CARS201", "CARS301", "CARS401", NULL };
static const char *const content_there[] = { "CARS111", "CARS211", "CARS311", "CARS411",
                                             "MENU11", "MENU21", "MENU31", "MENU41", "ENVM11", "ENVM21", "ENVM31", "ENVM41",
                                             "ENVP101", "ENVP111", "ENVP201", "ENVP211", "ENVP301", "ENVP311", "ENVP401", "ENVP411",
                                             "ENVP501", "ENVP601", "ENVP611", "ENVP701", "LOGO1", "MAPS1", "PLATES1", NULL };
static const char *const content_anims[] = { "SCENE011", "SCENE021", "SCENE031", "SCENE041", "SCCAR11", "SCCAR21", "SCCAR31", "SCCAR41", NULL };
static const char *const content_high[] = { "MAP1H01", "MAP2H01", "MAP3H01", "MAP4H01", "MAP5H01", "MAP6H01", "MAP7H01", NULL };
static const os_content content = { content_data, content_gfx, content_there, content_anims, content_high, 1 };

const os_engine s2_engine = {
    OS_GAME_SCREAMER2, "Screamer 2",
    &content,
    start, frame, sound,
    NULL, NULL, NULL,
    stop
};

/* the game's own menu, on its coroutine */
static int own_menu(int argc, char **argv)
{
    (void)argc; (void)argv;
    s2_menu3d();
    return 0;
}

/* the race on a track is the next part */
static void race_next(int track)
{
    char dir[64], num[16];
    if (track < 1 || track > 7) track = 1;
    snprintf(dir, sizeof dir, "build/dec/MAP%d", track);
    snprintf(num, sizeof num, "%d", track);
    os_next(3, dir, num);
}

/* the step of the plain menu's part (engine/flow.h) */
static os_step_next menu_step(void *state, int *code)
{
    (void)state;
    *code = 0;
    int track = 0;
    const os_step_next next = s2_menu_step(&track);
    if (next == OS_STEP_OVER && track) race_next(track);
    return next;
}

int s2_part(int argc, char **argv)
{
    if (argc < 2) {
        /* SCREAMER 2: the game's own menu (s2_menu3d, S2-5zq), which starts its races and has
           them come back to it.  A test switch that picks the race (OS_S2PHYS, OS_S2ROBOT,
           OS_NOMENU ...) goes straight to the track of OS_TRACK and leaves the program after it
           -- unless OS_S2MENU3D=1 asks for the game's menu all the same (the menu's tests);
           OS_S2PLAINMENU=1: the port's own plain menu (s2_menu), as before the game's was in */
        if (!s2_available()) {
            host_error("Screamer 2 is not in this build\n", NULL);
            return 0;
        }
        int track;
        const int straight = getenv("OS_NOMENU") || getenv("OS_S2PHYS") || getenv("OS_S2ROBOT") || getenv("OS_S2SCRIPT") || getenv("OS_SNDWAV")
                          || getenv("OS_FRAMELOG") || getenv("OS_SNDLOG") || host_no_screen()
                          || (host_no_screen_asked() && !getenv("OS_S2MENU_SHOT"));
        const char *m3 = getenv("OS_S2MENU3D");
        if ((m3 && atoi(m3) != 0) || (!straight && !getenv("OS_S2PLAINMENU") && !(m3 && atoi(m3) == 0)))
            return os_flow_loop(own_menu, argc, argv);
        if (straight) {                     /* no menu: the race makes its order from the options, and so is its track */
            s2_race_order order;
            if (getenv("OS_FROM_RACE")) return 0;
            s2_race_order_from_options(&order);
            track = order.track;
        } else {                            /* the plain menu: it gives its order */
            if (s2_menu_begin()) os_flow_steps(menu_step, NULL);
            return 0;
        }
        race_next(track);
        return 0;
    }
    return s2_race(argc, argv);
}
