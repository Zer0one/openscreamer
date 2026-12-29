/*
 * sr_engine.c - Screamer Rally as a host knows it: the entries of the contract
 * (engine/engine.h), and behind them the game's parts, one after another.
 *
 * THE ENTRIES.  Start, frame and stop are the flow's (engine/flow.h): the game's parts one
 * after another, each on by a picture a call.  The menu (sr_menu) and the race (sr_viewer) both
 * go by steps.  A part that asks for another game's part -- the
 * way back to the chooser -- ends the flow, and `frame` tells the host which game.
 *
 *   start   nothing runs yet; the first frame begins the first part
 *   frame   to the next picture of the menu or the race in hand
 *   sound   the mixer's frames (common/sound.c), which is where Rally's voices and CD music are
 *   save    the flow's, with Rally's lists: in the menu, in a race, in a race seen again
 *   stop    the flow's: sound closed, the pictures on the graphics card let go, the program's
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
#include "engine/state.h"
#include "host/clock.h"
#include "host/controls.h"
#include "host/frame.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/between.h"
#include "common/draw.h"
#include "common/glide/logo.h"
#include "common/materials.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/rumble.h"
#include "common/sound.h"
#include "common/track.h"
#include "common/view.h"
#include "screamerrally/sr_draw_effects.h"
#include "screamerrally/sr_engine.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_menu_scene_host.h"
#include "screamerrally/sr_race.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_race_order.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sound.h"

/* a part: the DOS program's two memory switches are taken and dropped, then what every part
   begins with, then Rally's own */
static int part(int argc, char **argv)
{
    while(argc>1 && (!strcasecmp(argv[1],"/NOCHECKMEM") || !strcasecmp(argv[1],"/8MEGS"))){
        argc--;argv++;
    }
    part_begin(argc, argv);
    if (argc < 2 && logo_part()) return 0;       /* (3Dfx: the card's logo is a part of its own, before the first screen) */
    return sr_part(argc, argv);
}

/*
 * THE STATE (engine/state.h, docs/ENGINE_ARCHITECTURE.md 3.9): the flow's own piece, what Rally
 * keeps between its parts, the clock, the host's count, and then every module's list.  A part
 * is begun with its arguments, the marks below and the kept record.
 */
static const os_state_piece state_inputs[] = { { "sr kept", sr_kept_state_list }, { "settings", settings_state_list }, { NULL, NULL } };
static const os_state_piece state_pieces[] = {
    OS_FLOW_PIECE,
    { "sr kept", sr_kept_state_list },
    { "clock", host_clock_state_list },
    { "host", host_state_list },
    { "controls", controls_rules_state_list },
    { "settings", settings_state_list },
    { "sr menu things", sr_menu_things_state_list },
    { "frame", frame_state_list },
    { "logo", logo_state_list },
    { "picture", picture_state_list },
    { "view", view_state_list },
    { "materials", materials_state_list },
    { "track", track_state_list },
    { "rumble", rumble_state_list },
    { "sound", snd_state_list },
    { "cd", snd_cd_state_list },
    { "sr order", sr_race_order_state_list },
    { "objects", draw_state_list },
    { "between", between_state_list },
    { "sr race part", sr_race_state_list },
    { "sr race", sr_race_host_state_list },
    { "sr time attack", sr_attack_state_list },
    { "sr records", sr_save_state_list },
    { "sr sounds", sr_sound_state_list },
    { "sr other cars", sr_effects_state_list },
    { "sr race screen", sr_hud_state_list },
    { "sr menu screen", sr_menu_scene_state_list },
    { "sr menu", sr_menu_state_list },
    { NULL, NULL }
};
/* the options the parts themselves set for each other (the rest of the table is the host's) */
static const char *const state_marks[] = { "OS_COND", "OS_RALLY_LAPS", "OS_CAR", "OS_GAME_CHOSEN", "OS_FPS", "OS_LOGO_DONE", NULL };

/* the picture's size (1: 320 x 200, 2: 640 x 400) and its colours (256, or 65 thousand) */
static uint32_t state_edition(int begun) { return (uint32_t)(begun ? g_s : res_asked()) | (os_highcolor() ? 0x100u : 0u) | (os_renderer() ? 0x200u : 0u); }

static const os_flow_states states = { state_pieces, state_inputs, state_marks, state_edition };

static os_instance *start(const os_start *how)
{
    os_flow *flow = os_flow_start(part, 1u << OS_GAME_RALLY, how);
    if (flow) os_flow_states_set(flow, &states);
    return (os_instance *)flow;
}

static size_t save_size(os_instance *game) { return os_flow_save_size((os_flow *)game); }
static int save(os_instance *game, void *block, size_t size) { return os_flow_save((os_flow *)game, block, size); }
static int load(os_instance *game, const void *block, size_t size) { return os_flow_load((os_flow *)game, block, size); }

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

static void disc(os_instance *game) { (void)game; sr_cd_changed(); }

static void stop(os_instance *game)
{
    os_flow_stop((os_flow *)game);
    sr_race_order_end();                    /* (an order is for one race: none is in force after a stop) */
}


const os_engine sr_engine = {
    OS_GAME_RALLY, "Screamer Rally",
    &sr_content,
    start, frame, sound, disc,
    save_size, save, load,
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
    if(argc<2 && !getenv("OS_NOMENU") && !getenv("OS_RALLY_VIEWER") && !getenv("OS_RALLY_FREE") && !getenv("OS_RALLY_RUN"))return sr_menu();
    return sr_viewer(argc,argv);
}
