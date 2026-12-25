/* s1_sim_collision.h - cars against cars, and the four wheels on the ground: see s1_sim_collision.c */
#ifndef OPENSCREAMER_S1_SIM_COLLISION_H
#define OPENSCREAMER_S1_SIM_COLLISION_H

#include "common/mesh.h"
#include "screamer/s1_sim_ai.h"

int  s1_car_radius(const mesh *mm);
void s1_car_circles(const mesh *mm, float x, float y, float yaw, float circle[2][2]);
void s1_player_collide(void);
void s1_opponents_collide(int k);
void s1_opponent_overtakes(s1_opponent *o);
void s1_player_wheels(void);
void s1_player_height(void);

struct os_state;
void s1_collision_state_list(struct os_state *io);   /* the collisions' part of Screamer's state (engine/state.h) */

#endif
