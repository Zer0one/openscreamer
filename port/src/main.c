/*
 * main.c - OpenScreamer: the program with a window.  One start, then the host's one loop: a
 * picture's worth of the game in hand, asked through the contract (engine/engine.h), and the
 * picture shown.
 */

#include <SDL_main.h>          /* on Windows the program starts in SDL, which calls main() */
#include <stdio.h>
#include <stdlib.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "host/host.h"
#include "host/port.h"
#include "launcher/launcher_engine.h"
#include "screamer/s1_engine.h"
#include "screamer2/s2_engine.h"
#include "screamerrally/sr_engine.h"

/* The games as the host knows them: by a table of entries each (engine/engine.h), and the
   launcher, whose pages choose among them, by one more. */
static const os_engine *engine_of(int game)
{
    return game == OS_GAME_RALLY ? &sr_engine : game == OS_GAME_SCREAMER2 ? &s2_engine
         : game == OS_GAME_SCREAMER ? &s1_engine : &launcher_engine;
}

/*
 * THE PROGRAM.  One start: the directories, the developer switch.  Then one loop, the only one
 * that shows pictures: the game in hand goes on by a picture (the contract's frame), and the
 * host shows it.  When an engine says another one's turn has come -- the launcher a game, a game
 * the launcher -- it is stopped and the other one started; when it says it is over, it is
 * stopped and the program ends.
 *
 *   openscreamer [-d] [-data DIR] [-home DIR]            the game
 *   openscreamer [...] build/dec/MAPn n [--shot ...]     straight into a track (testing)
 *
 * OS_RESTART=<pictures>,<times> is a check of stop and start: after that many pictures the
 * game is stopped where it stands and started again from the program's arguments, that many
 * times; then it runs on.
 */
int main(int argc, char **argv)
{
    for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) os_content_tell(g, engine_of(g)->content);
    os_init(argc, argv);
    host_begin();
    os_state_save();
    int every = 0, times = 0, shown = 0;
    if (getenv("OS_RESTART")) sscanf(getenv("OS_RESTART"), "%d,%d", &every, &times);

    const os_engine *engine = engine_of(os_flow_due());
    os_start how = { os_argc(), os_argv() };
    os_instance *game = engine->start(&how);
    const os_frame_in in = { 0, 1 };            /* (the time is still asked by the loops themselves: engine.h) */
    os_frame_out out;
    for (;;) {
        if (!game) {
            char text[100];
            snprintf(text, sizeof text, "openscreamer: %s could not be started\n", engine->name);
            host_error(text, NULL);
            return 1;
        }
        engine->frame(game, &in, &out);
        if (out.picture) host_show();
        if (out.next == OS_FRAME_ON) {
            if (times <= 0 || every <= 0 || ++shown < every) continue;
            times--; shown = 0;
            out.next = OS_FRAME_GAME; out.game = engine->game;      /* the same one again */
        }
        engine->stop(game);
        if (out.next == OS_FRAME_END) break;
        engine = engine_of(out.game);
        how = (os_start){ os_argc(), os_argv() };
        game = engine->start(&how);
    }
    return out.code;
}
