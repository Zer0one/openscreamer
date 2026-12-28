/* s1_race.h - the state of a race of Screamer: see s1_race.c */
#ifndef OPENSCREAMER_S1_RACE_H
#define OPENSCREAMER_S1_RACE_H

#include "common/path.h"

/* ------------------------------------------------------------ the player */

/*
 * The player's car.  s1_sim_drive.c is the game's own model of how it moves; what
 * follows is the part that ties it to the track, from the game as well:
 *
 *   ground      s1_player_wheels(): the four wheels on the drivable surface
 *               (0x11a30, 0x16698), found by track_under();
 *   walls       player_walls(): the body's four corners against the track's
 *               own wall segments (0x11e74, 0x11f98, 0x16b88, 0x16c90);
 *   camera      the view table's routines (0x19aa0...), see g_views.
 */
#define S1_CAR_SPECS_MAX  16
/*
 * THE SPECIAL MODES (the game-mode word at 0x1d25c: 1 normal, 0x20 cone
 * carnage, 0x40 slalom; build/decomp/modes.c).  Both: the player alone on the
 * track (set-up 0x1311c / 0x1309c makes no opponents, and the race frames
 * 0x20350 / 0x203b4 update only the player), ONE lap (0x2a216 passes 0 for
 * the lap option), from the grid place of the last opponent (0x13ded), and the
 * time given at the line and the checkpoints is TRACK_DATA's fourth number,
 * "carnage", instead of bonus_time (0x1962f).
 *   cone carnage  props from MAPnCNG.SPL; every frame in which a new prop was
 *                 knocked over adds one second (0x18b50); PERFECT = all hit.
 *   slalom        props from MAPnSLA.SPL, gates from MAPnSLA.MRK (32 bytes:
 *                 radius, .., +0x10 seconds, +0x14 x, +0x1c y); driving
 *                 through a gate once adds its seconds and plays DOOR
 *                 (0x18b98); PERFECT = every gate and not one prop touched.
 * At the end (0x24204 / 0x241ac): "YOU MADE IT!" at y 90, "PERFECT!" at 120.
 */
#define S1_MODE_CONES  0x20
#define S1_MODE_SLALOM 0x40
#define S1_MODE_ATTACK 4
#define S1_MODE_NETWORK 0x10    /* the menu's word for it: its race is an ordinary one with s1_race_order.network */

extern int g_laps;
extern float g_progress;
extern float g_lap_time, g_last_lap, g_best_lap;
extern int g_reverse;
extern float g_fade_in;
extern int g_intro;
extern int g_cheat;
extern float g_total_time, g_timer, g_bonus_time;
extern int g_clock_on, g_time_out, g_finished, g_race_on;
extern int g_final_rank, g_game_over;
/* the four wheels (0x11a30): place and height of the ground there, and the same without the skid; made into the car's
   height and tilt (0x16698) */
extern struct contact { int ready; int at[4][2], h[4], hc[4]; float ground, cam_pitch, cam_roll; } g_contact;
extern int g_total_laps;
extern int g_mode, g_perfect, g_attack_won;
extern float g_carnage_time;
extern float g_race_clock;

void s1_track_data_load(const char *file);
void s1_race_restart(const path *r);
int s1_race(int argc, char **argv);

struct os_state;
void s1_race_state_list(struct os_state *io);   /* the race's part of Screamer's state (engine/state.h) */

#endif
