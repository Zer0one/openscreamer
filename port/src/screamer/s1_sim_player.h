/* s1_sim_player.h - the player's car around its physics (s1_sim_drive.c): see s1_sim_player.c */
#ifndef OPENSCREAMER_S1_SIM_PLAYER_H
#define OPENSCREAMER_S1_SIM_PLAYER_H

#include "common/mesh.h"
#include "common/path.h"
#include "common/scene.h"
#include "screamer/s1_race.h"
#include "screamer/s1_sim_drive.h"

extern s1_car_state g_pc;
/* the camera's record, as the program keeps it: whole units, angles from 0 to a whole turn, its lean + to the left */
extern struct chase { int x, y, height; float yaw, pitch, lean; int init; } g_chase;
extern s1_car_spec g_spec[S1_CAR_SPECS_MAX];
extern int g_nspec, g_spec_now;
enum { S1_BULLET = 12 };         /* the Bullet's row (g_spec_now), the one car with engine sounds of its own */
extern scene_object *g_pobj;
extern int g_pat;
extern int g_wall_hits;
extern car_pose g_ppose;
extern scene_object *g_pshadow;
enum { S1_CRASH_ON = 1, S1_CRASH_DUE };          /* the program's states 1 and 2 (+0x148) */
extern struct crash { int on, bounces, view; float vy, height, pitch, roll, pitch_rate, roll_rate; } g_crash;

void s1_guides_build(const path *r);
void s1_suspension_step(car_pose *w, const s1_car_state *c, const mesh *mm, float dt);
void s1_wheels_step(car_pose *w, float speed, float steer_part, float dt);
void s1_rumble_step(float dt);
void s1_crash_hit(void);
void s1_crash_step(float dt);
void s1_player_sync(void);
void s1_player_stand(float height);
void s1_player_reset(const path *r, int sample);
void s1_player_car(const path *r, int which);
void s1_player_env(const path *r);

struct os_state;
void s1_player_state_list(struct os_state *io);   /* the player's car's part of Screamer's state (engine/state.h) */

#endif
