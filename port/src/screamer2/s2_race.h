/* s2_race.h - a race of Screamer 2: see s2_race.c */
#ifndef OPENSCREAMER_S2_RACE_H
#define OPENSCREAMER_S2_RACE_H

#include "screamer2/s2_draw.h"
#include "screamer2/s2_sim.h"

extern s2_car_state g_s2_was[S2_CARS], g_s2_is[S2_CARS];
extern s2_camera_state g_s2_cam_was, g_s2_cam_is;
extern s2_camera_state g_s2_cam2_was, g_s2_cam2_is;   /* two players: the second's camera after the game's last two frames */
extern int g_s2_cam_car[2];                           /* ... and the car each of the two cameras follows */
extern int g_s2_feel_finished;
extern float g_s2_end_t;
extern int g_s2_end_sel;
extern int g_s2_track;
extern char g_s2_team[4][16];

void s2_race_begin(int track, const char *gfxdir);
/* THE PICTURE'S TWO TURNS in this race, the launcher's options (OS_MIRROR, OS_UPDOWN; off: not
   given): 0x10 mirrored, 0x20 upside down, as Screamer's option word has them.  The port's own
   in this game, made on Screamer's model: the finished 3D picture is turned before the race
   screen goes on, the player's wheel is reversed when it is mirrored, and what the race screen
   draws by the scene -- "1ST" over the leader, the bends' arrows -- turns with it.  Never in the
   attract race. */
int s2_race_turns(void);
float s2_step(void);
float s2_every(void);
void s2_race_read(void);
void s2_race_step(void);
int s2_track_data(const char *file, int v[11]);
void s2_race_again(void);
int s2_race(int argc, char **argv);

struct os_state;
void s2_race_state_list(struct os_state *io);

#endif
