/*
 * sr_engine.c - Screamer Rally as a host knows it: the entries of the contract
 * (engine/engine.h), and behind them the game's parts, one after another.
 *
 * THE ENTRIES.  Start, frame and stop are the flow's (engine/flow.h): the game's parts one
 * after another, each on by a picture a call.  The race (sr_viewer) goes by steps; the menu
 * (sr_menu) is still a loop that shows its own pictures, on the flow's coroutine.  A part that
 * asks for another game's part -- the way back to the chooser -- ends the flow, and `frame`
 * tells the host which game.
 *
 *   start   nothing runs yet; the first frame begins the first part
 *   frame   to the next picture of the menu or the race in hand
 *   sound   the mixer's frames (common/sound.c), which is where Rally's voices and CD music are
 *   save    not yet (stage A6)
 *   stop    the bridge's: sound closed, the pictures on the graphics card let go, the program's
 *           memory and variables put back.  So nothing here asks to be called at the program's
 *           end (atexit), and nothing here ends the program.
 *
 * What stays over a stop is what Rally keeps between its own parts: the choices of its menu
 * (sr_ui, sr_save_host.c) and the options.  A start after a stop finds them, as the menu after
 * a race does.
 *
 * A PART.  The memory the game asks for and its race tables first; then with no arguments the
 * menu, with a track on the command line or a test switch the race.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "engine/render_format.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/sound.h"
#include "screamerrally/sr_engine.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_race.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_race_order.h"

/* a part: the DOS program's two memory switches are taken and dropped, then what every part
   begins with, then Rally's own */
static int part(int argc, char **argv)
{
    while(argc>1 && (!strcasecmp(argv[1],"/NOCHECKMEM") || !strcasecmp(argv[1],"/8MEGS"))){
        argc--;argv++;
    }
    part_begin(argc, argv);
    return sr_part(argc, argv);
}

/* the menu is still a loop of its own: on the flow's coroutine (engine/flow.h) */
static int menu_loop(int argc, char **argv)
{
    (void)argc; (void)argv;
    return sr_menu();
}

static os_instance *start(const os_start *how)
{
    return (os_instance *)os_flow_start(part, 1u << OS_GAME_RALLY, how);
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
    sr_race_order_end();                    /* (an order is for one race: none is in force after a stop) */
}

/* CONTENT.  DATA's containers have Screamer 2's names; GFX's are listed in both colour sets,
   since a race in either can be chosen from the menu. */
static const char *const content_data[] = { "GEN", "GAME", "LOCAL", "SOUND", "MAP1", "MAP2", "MAP3", "MAP4", "MAP5", "MAP6", "MAP7", NULL };
static const char *const content_gfx[] = {
    "CARS101", "CARS102", "CARS111", "CARS112", "ENVM11", "ENVM12",
    "ENVP101", "ENVP102", "ENVP111", "ENVP112", "ENVP201", "ENVP202",
    "ENVP211", "ENVP212", "ENVP301", "ENVP302", "ENVP311", "ENVP312",
    "ENVP401", "ENVP402", "ENVP411", "ENVP412", "ENVP501", "ENVP502",
    "ENVP511", "ENVP512", "ENVP601", "ENVP602", "ENVP611", "ENVP612",
    "ENVP701", "ENVP702", "ENVP711", "ENVP712", "GAME1", "GAME2",
    "GRAF2", "LOGO1", "LOGO2", "MAP11", "MAP12", "MAP21",
    "MAP22", "MAP31", "MAP32", "MAP41", "MAP42", "MAP51",
    "MAP52", "MAP61", "MAP62", "MAP71", "MAP72", "MAPS1",
    "MAPS2", "MENU11", "MENU12",
    NULL };
static const os_content content = { content_data, content_gfx, NULL, NULL, NULL, 0 };

const os_engine sr_engine = {
    OS_GAME_RALLY, "Screamer Rally",
    &content,
    start, frame, sound,
    NULL, NULL, NULL,
    stop
};

int sr_part(int argc, char **argv)
{
    int megabytes=host_memory_mb();
    uint64_t memory_bytes=megabytes>0 ? (uint64_t)megabytes*1048576 : UINT64_MAX;
    g_rally_memory_profile=os_rally_memory_profile(memory_bytes,g_s==1 && !os_highcolor() && !os_renderer(),os_startup_argument());
    if(g_rally_memory_profile==RALLY_MEMORY_INSUFFICIENT){
        host_error("Screamer Rally requires 10000000 bytes of game memory.\n",NULL);
        return 1;
    }
    if(!sr_load_race_tables()){
        host_error("Rally: unable to load GAME race tables\n",NULL);
        return 1;
    }
    if(argc<2 && !getenv("OS_NOMENU") && !getenv("OS_RALLY_VIEWER") && !getenv("OS_RALLY_FREE") && !getenv("OS_RALLY_RUN"))return os_flow_loop(menu_loop,argc,argv);
    return sr_viewer(argc,argv);                /* (by steps: sr_race.c) */
}
