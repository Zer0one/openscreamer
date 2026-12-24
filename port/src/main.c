/*
 * main.c - OpenScreamer: the program with a window.  One start, then the host's one loop: a
 * picture's worth of the game, and the picture shown.  Behind it the parts follow one another,
 * each the part of the game in hand -- a menu, a race -- begun from the program's untouched
 * state: Screamer's in screamer/s1_engine.c, Screamer 2's in screamer2/s2_engine.c, Screamer
 * Rally's in screamerrally/sr_engine.c.
 */

#include <SDL_main.h>          /* on Windows the program starts in SDL, which calls main() */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/raster.h"
#include "common/sound.h"
#include "screamer/s1_engine.h"
#include "screamer2/s2_engine.h"
#include "screamerrally/sr_engine.h"

static int session(int argc, char **argv);

/*
 * THE PROGRAM.  One start: the directories, the developer switch.  Then one loop, the only one
 * that shows pictures: the games go on by a picture at a time, and the host shows it.  The
 * parts of the games -- intro, menu, race, menu ... -- follow each other behind that
 * (engine/flow.c), each begun from the program's own untouched state (port.h), in the one window.
 *
 *   openscreamer [-d] [-data DIR] [-home DIR]            the game
 *   openscreamer [...] build/dec/MAPn n [--shot ...]     straight into a track (testing)
 */
int main(int argc, char **argv)
{
    os_init(argc, argv);
    host_begin();
    os_state_save();
    const os_start how = { os_argc(), os_argv() };
    os_flow *games = os_flow_start(session, ~0u, &how);
    if (!games) { fprintf(stderr, "openscreamer: no memory to start\n"); return 1; }
    os_frame_out out;
    for (;;) {
        os_flow_frame(games, &out);
        if (out.picture) host_show();
        if (out.next != OS_FRAME_ON) break;
    }
    os_flow_stop(games);
    return out.code;
}

/* a part: what the three games' parts begin with, then the game's own */
static int session(int argc, char **argv)
{
    if(os_game()==OS_GAME_RALLY){
        while(argc>1 && (!strcasecmp(argv[1],"/NOCHECKMEM") || !strcasecmp(argv[1],"/8MEGS"))){
            argc--;argv++;
        }
    }
    g_argv = argv; g_argc = argc;
    g_dev = os_dev();
    res_init();
    switch (os_game()) {
    case OS_GAME_RALLY:     return sr_part(argc, argv);
    case OS_GAME_SCREAMER2: return s2_part(argc, argv);
    default:                return s1_part(argc, argv);
    }
}
