/*
 * main.c - OpenScreamer: the program.  One start, then the parts one after another, each
 * the part of the game in hand -- a menu, a race -- begun from the program's untouched
 * state: Screamer's in screamer/s1_engine.c, Screamer 2's in screamer2/s2_engine.c, Screamer
 * Rally's in screamerrally/sr_engine.c.
 */

#include <SDL_main.h>          /* on Windows the program starts in SDL, which calls main() */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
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
 * THE PROGRAM.  One start: the directories, the developer switch, then the
 * parts one after another -- intro, menu, race, menu ... -- each begun from
 * the program's own untouched state (port.h), in the one window.
 *
 *   openscreamer [-d] [-data DIR] [-home DIR]            the game
 *   openscreamer [...] build/dec/MAPn n [--shot ...]     straight into a track (testing)
 */
int main(int argc, char **argv)
{
    os_init(argc, argv);
    host_begin();
    os_state_save();
    static jmp_buf back;                     /* (static: it is put back with everything else, and set again below) */
    for (;;) {
        g_next_part = &back;
        if (setjmp(back) == 0) {
            int ac = os_argc();
            char **av = os_argv();
            os_next_done();
            int r = session(ac, av);
            glide_close();
            if (!os_has_next()) return r;
        }
        snd_close();
        os_state_restore();
    }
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
