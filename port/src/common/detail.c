/*
 * detail.c - DETAIL: one value for the three games, and the scenery of its two highest levels.
 *
 * THE VALUE.  Each game has LOW, MEDIUM and HIGH in its options; Ultra and Ultra+ are the port's.  The
 * player chooses once: in the launcher or the frontend, or in the menu of the game that is played, and the
 * last choice is every game's.  The games' own files and replays keep their own three values.
 *   outside -> menu   host_detail_told changes when the frontend's player chose (never when it was told by
 *                     this side), and the menu takes what was chosen.  What the menu has seen is in its
 *                     state: a picture run again (run-ahead, rewind) turns the line once.
 *   menu -> outside   detail_choose.  The frontend answers by reading the option back: the same value.
 * A race takes the value as it begins (detail_race).
 *
 * THE SCENERY.  Screamer 2 and Screamer Rally draw as far as TRACK_DATA's depth, and of that only the
 * squares the authors listed for the square the camera is in (common/scene.c, scene_rally_visible_cells).
 * Ultra and Ultra+ draw half as far again.  What the lists leave out is not always fit to be seen: the
 * tracks have no land but the road's, so scenery far from it may stand in the sky, and buildings have no
 * back.  Ultra+ passes over the lists and shows that too.  Ultra draws what the authors show from the
 * camera's square or from any within ULTRA_REACH squares of it: scenery they meant to be seen from about
 * here, and sooner than they show it.  (Measured over a lap of the 14 tracks, looking ahead, aside and
 * back: of the scenery the lists leave out, a reach of 1 gives back a quarter, 2 two fifths, 3 half; from 3
 * on, what stands in the sky comes back with it.)  What is left of it is in `left`, below.  Screamer has no lists: its one ULTRA stands for both.
 */
#include <stdint.h>
#include <stdlib.h>
#include "common/detail.h"
#include "engine/flow.h"
#include "engine/state.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "launcher/launcher_settings.h"

static struct {
    int32_t level;                      /* what the menu's line shows */
    int32_t ultra;                      /* the Ultra a menu with one of them goes back to */
    int32_t told;                       /* host_detail_told as it was seen, + 1; 0: not yet */
    int32_t race;                       /* the race's */
} now = { DETAIL_ULTRA, DETAIL_ULTRA, 0, DETAIL_ULTRA };

static int fit(int level) { return level < 0 ? 0 : level >= DETAIL_LEVELS ? DETAIL_LEVELS - 1 : level; }

int detail_level(void)
{
    const char *run = getenv("OS_DETAIL");
    if (run) return fit(atoi(run));
    launcher_settings_load();
    return fit(g_launch.detail);
}

void detail_choose(int level)
{
    level = fit(level);
    if (host_detail_chosen(level)) return;
    if (getenv("OS_DETAIL")) { const char word[2] = { (char)('0' + level), 0 }; setenv("OS_DETAIL", word, 1); return; }
    launcher_settings_load();
    g_launch.detail = level;
    launcher_settings_save();
}

int detail_in_menu(void) { return host_detail_menu(); }

/* what was chosen last: outside, or in the menu.  Where nobody chose outside since, the menu's line counts:
   after a state is loaded, or a picture is run again, the option is set back to what the line has. */
static int line(void)
{
    const int told = host_detail_told() + 1;
    if (now.told != told) {
        now.told = told;
        now.level = detail_level();
        if (now.level >= DETAIL_ULTRA) now.ultra = now.level;
    } else if (detail_level() != now.level) detail_choose(now.level);
    return now.level;
}

int detail_menu(int stored)
{
    const int game = 1 << os_game();
    if (!(g_cfg.detail_seen & game)) {
        g_cfg.detail_seen |= game;
        if (stored >= 0 && stored < DETAIL_HIGH && detail_level() == DETAIL_ULTRA) detail_choose(stored);
        cfg_save();
    }
    return line();
}

int detail_menu_turn(int by, int one_ultra)
{
    const int levels = one_ultra ? DETAIL_ULTRA + 1 : DETAIL_LEVELS;
    int level = now.level < levels ? now.level : levels - 1;
    level = (level + by + levels) % levels;
    if (one_ultra && level == DETAIL_ULTRA) level = now.ultra;
    now.level = level;
    if (level >= DETAIL_ULTRA) now.ultra = level;
    detail_choose(level);
    return level;
}

int detail_race(void)
{
    if (!os_flow_loading()) {
        now.race = line();
        os_flow_found();                /* (a state's race is begun again at its own level) */
    }
    return now.race;
}

int g_ultra;

int g_scenery_track;

/* THE EXCEPTIONS to Ultra's rule: squares of a track's map, drawn only where the authors' own list for the
   camera's square has them, and no further than they do.  Scenery of another stretch of the road, a few
   squares away but higher up, with no land under it from here.  Found by a lap of each track; nothing in the
   files tells them from the rest. */
static const struct { unsigned char game, track, x0, x1, z0, z1; } left[] = {
    { OS_GAME_SCREAMER2, 2, 122, 123, 137, 142 },       /* the tops of trees behind the bank before the start: bare trunks over it */
    { OS_GAME_SCREAMER2, 2, 123, 124, 125, 126 },       /* the far side of a bank, edge on: slivers over the trees */
    { OS_GAME_SCREAMER2, 5, 131, 134, 102, 105 },       /* the village street, over the first houses: in the sky */
    { OS_GAME_RALLY, 1, 124, 128, 121, 126 },           /* hedges and trees beside the slope of a long wall: nothing under them */
    { OS_GAME_RALLY, 2, 118, 121, 133, 136 },           /* firs over the first bends: in the sky */
    { OS_GAME_RALLY, 6, 121, 124, 130, 131 },           /* the edge of a cliff above the last bends: its foot is in the sky */
};

void detail_except(unsigned char *squares)
{
    for (unsigned i = 0; i < sizeof left / sizeof left[0]; i++) {
        if (left[i].game != os_game() || left[i].track != g_scenery_track) continue;
        for (int z = left[i].z0; z <= left[i].z1; z++)
            for (int x = left[i].x0; x <= left[i].x1; x++) squares[z << 8 | x] = 2;
    }
}

void detail_scenery(int level, int track)
{
    g_scenery_track = track;
    g_ultra = level == DETAIL_ULTRA_PLUS ? ULTRA_WIDE : level == DETAIL_ULTRA ? ULTRA_LISTS : ULTRA_OFF;
}

void detail_state_list(os_state *io)
{
    os_state_var(io, now);
    if (os_state_reading(io) && now.told) line();       /* (at once: a part's end puts `now` back, and asks the option again) */
}
