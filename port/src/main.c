/*
 * main.c - OpenScreamer: the program with a window.  One start, then the host's one loop: a
 * picture's worth of the game in hand, asked through the contract (engine/engine.h), and the
 * picture shown.  Screamer Rally answers by its own table (screamerrally/sr_engine.c);
 * Screamer and Screamer 2 by one for both, below, until each has its own.
 */

#include <SDL_main.h>          /* on Windows the program starts in SDL, which calls main() */
#include <stdio.h>
#include <stdlib.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/sound.h"
#include "screamer/s1_engine.h"
#include "screamer2/s2_engine.h"
#include "screamerrally/sr_engine.h"

/*
 * THE GAMES AS THE HOST KNOWS THEM: by a table of entries each (engine/engine.h).
 *
 * Screamer Rally has its own (screamerrally/sr_engine.c).  Screamer, Screamer 2 and the
 * chooser, whose pages are still Screamer's menu, share the one below until each has one: it
 * is the bridge again (engine/flow.h), over the parts of both, so that going from one of the
 * two to the other stays inside it as it was.
 */
static int rest_part(int argc, char **argv)
{
    part_begin(argc, argv);
    return os_game() == OS_GAME_SCREAMER2 ? s2_part(argc, argv) : s1_part(argc, argv);
}
static os_instance *rest_start(const os_start *how)
{
    return (os_instance *)os_flow_start(rest_part, 1u << OS_GAME_SCREAMER | 1u << OS_GAME_SCREAMER2, how);
}
static void rest_frame(os_instance *game, const os_frame_in *in, os_frame_out *out) { (void)in; os_flow_frame((os_flow *)game, out); }
static void rest_sound(os_instance *game, int16_t *frames, int count) { (void)game; snd_frames(frames, count); }
static void rest_stop(os_instance *game) { os_flow_stop((os_flow *)game); }

static const os_engine rest_engine = {
    0, "Screamer and Screamer 2",
    rest_start, rest_frame, rest_sound,
    NULL, NULL, NULL,
    rest_stop
};

static const os_engine *engine_of(int game)
{
    return game == OS_GAME_RALLY ? &sr_engine : &rest_engine;
}

/*
 * THE PROGRAM.  One start: the directories, the developer switch.  Then one loop, the only one
 * that shows pictures: the game in hand goes on by a picture (the contract's frame), and the
 * host shows it.  When a game says another one is to be played -- the chooser a game, a game
 * the chooser -- it is stopped and the other one started; when it says it is over, it is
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
    os_init(argc, argv);
    host_begin();
    os_state_save();
    atexit(snd_close);          /* (a game that ends the program from inside -- exit(1) where something cannot be
                                   loaded -- is not stopped: the sound device is closed all the same) */
    int every = 0, times = 0, shown = 0;
    if (getenv("OS_RESTART")) sscanf(getenv("OS_RESTART"), "%d,%d", &every, &times);

    const os_engine *engine = engine_of(os_game());
    os_start how = { os_argc(), os_argv() };
    os_instance *game = engine->start(&how);
    const os_frame_in in = { 0, 1 };            /* (the time is still asked by the loops themselves: engine.h) */
    os_frame_out out;
    for (;;) {
        if (!game) { fprintf(stderr, "openscreamer: %s could not be started\n", engine->name); return 1; }
        engine->frame(game, &in, &out);
        if (out.picture) host_show();
        if (out.next == OS_FRAME_ON) {
            if (times <= 0 || every <= 0 || ++shown < every) continue;
            times--; shown = 0;
            out.next = OS_FRAME_GAME; out.game = os_game();         /* the same game again */
        }
        engine->stop(game);
        if (out.next == OS_FRAME_END) break;
        engine = engine_of(out.game);
        how = (os_start){ os_argc(), os_argv() };
        game = engine->start(&how);
    }
    return out.code;
}
