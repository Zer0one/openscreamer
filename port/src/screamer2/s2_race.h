/* s2_race.h - a race of Screamer 2: see s2_race.c */
#ifndef OPENSCREAMER_S2_RACE_H
#define OPENSCREAMER_S2_RACE_H

#include "screamer2/s2_draw.h"
#include "screamer2/s2_sim.h"

extern s2_car_state g_s2_was[S2_CARS], g_s2_is[S2_CARS];
extern s2_camera_state g_s2_cam_was, g_s2_cam_is;
extern int g_s2_feel_finished;
extern float g_s2_end_t;
extern int g_s2_end_sel;
extern int g_s2_track;
extern char g_s2_team[4][16];

void s2_race_begin(int track, const char *gfxdir);
float s2_step(void);
float s2_every(void);
void s2_race_read(void);
void s2_race_step(void);
int s2_track_data(const char *file, int v[11]);
void s2_race_again(void);
int s2_race(int argc, char **argv);

#endif
