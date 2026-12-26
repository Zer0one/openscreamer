/*
 * s2_engine.c - Screamer 2 as a host knows it: the entries of the contract (engine/engine.h),
 * and behind them the game's parts, one after another.
 *
 * THE ENTRIES.  Every part goes by steps, a picture each, so start, frame and stop are the
 * flow's (engine/flow.h): `frame` goes on to the next picture.  The game's own menu
 * (s2_menu3d) shows its pictures from inside the game's routines: each of those returns at a
 * picture and is gone on with from there (s2_menu.h, "the menu by steps").
 *
 *   start   nothing runs yet; the first frame begins the first part
 *   frame   to the next picture of the menu, the race or the replay in hand
 *   sound   the mixer's frames (common/sound.c): the game's voices and its CD's music
 *   save    the flow's, with Screamer 2's lists (engine/state.h): in the game's menu, in a
 *           race, in a replay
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
#include "host/clock.h"
#include "host/controls.h"
#include "host/frame.h"
#include "host/settings.h"
#include "common/draw.h"
#include "common/materials.h"
#include "common/picture.h"
#include "common/rumble.h"
#include "common/sound.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_engine.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_attract.h"
#include "screamer2/s2_menu_host.h"
#include "screamer2/s2_menu_plain.h"
#include "screamer2/s2_pause.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_race_order.h"
#include "screamer2/s2_save.h"
#include "screamer2/s2_sim.h"

/* a part: what every part begins with, then Screamer 2's own.  All go by steps from here
   (engine/flow.h) */
static int part(int argc, char **argv)
{
    part_begin(argc, argv);
    return s2_part(argc, argv);
}

/*
 * THE STATE (engine/state.h, docs/ENGINE_ARCHITECTURE.md 3.9): the flow's own piece, what
 * Screamer 2 keeps between its parts, the clock, the host's count, and then every module's list.
 * A part is begun with its arguments, the marks below and of the kept records what its
 * beginning reads (of the menu kept over a race: its race record and best times).
 */
static void kept_state(os_state *io)
{
    s2_race_order_kept_state_list(io);
    s2_champ_state_list(io);
    s2_kept_state_list(io);
}
static void kept_begin_state(os_state *io)
{
    s2_race_order_kept_state_list(io);
    s2_champ_state_list(io);
    s2_kept_begin_state_list(io);
}

static const os_state_piece state_inputs[] = { { "s2 kept", kept_begin_state }, { "settings", settings_state_list }, { NULL, NULL } };
static const os_state_piece state_pieces[] = {
    OS_FLOW_PIECE,
    { "s2 kept", kept_state },
    { "clock", host_clock_state_list },
    { "host", host_state_list },
    { "controls", controls_rules_state_list },
    { "settings", settings_state_list },
    { "frame", frame_state_list },
    { "picture", picture_state_list },
    { "view", view_state_list },
    { "s2 menu things", s2_menu_things_state_list },
    { "materials", materials_state_list },
    { "track", track_state_list },
    { "rumble", rumble_state_list },
    { "s2 menu sounds", s2_menu_sounds_state_list },
    { "sound", snd_state_list },
    { "cd", snd_cd_state_list },
    { "s2 order", s2_race_order_state_list },
    { "objects", draw_state_list },
    { "s2 block", s2_block_state_list },
    { "s2 routines", s2_sim_state_list },
    { "s2 menu", s2_menu_state_list },
    { "s2 menu screen", s2_menu_host_state_list },
    { "s2 plain menu", s2_menu_plain_state_list },
    { "s2 race", s2_race_state_list },
    { "s2 race picture", s2_draw_state_list },
    { "s2 race screen", s2_hud_state_list },
    { "s2 pause", s2_pause_state_list },
    { "s2 attract", s2_attract_state_list },
    { NULL, NULL }
};
/* the options the parts themselves set for each other (the rest of the table is the host's) */
static const char *const state_marks[] = { "OS_FROM_RACE", "OS_GAME_CHOSEN", "OS_FPS", NULL };

/* the picture's size (1: 320 x 200, 2: 640 x 400) and its colours (256, or 65 thousand) */
static uint32_t state_edition(void) { return (uint32_t)g_s | (os_highcolor() ? 0x100u : 0u); }

static const os_flow_states states = { state_pieces, state_inputs, state_marks, state_edition };

static os_instance *start(const os_start *how)
{
    os_flow *flow = os_flow_start(part, 1u << OS_GAME_SCREAMER2, how);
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
    save_size, save, load,
    stop
};

/* the step of the game's own menu (engine/flow.h; s2_sim.c) */
static os_step_next own_menu_step(void *state, int *code)
{
    (void)state;
    *code = 0;
    return s2_menu_own_step();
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
        {
            if (s2_menu3d()) os_flow_steps(own_menu_step, NULL);
            return 0;
        }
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
