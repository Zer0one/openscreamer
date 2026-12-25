/* s1_sim_collision.h - cars against cars, and the four wheels on the ground: see s1_sim_collision.c */
#ifndef OPENSCREAMER_S1_SIM_COLLISION_H
#define OPENSCREAMER_S1_SIM_COLLISION_H

#include "common/mesh.h"

void s1_car_circles(const mesh *mm, float x, float y, float yaw, float cx[2], float cy[2], float *radius);
void s1_cars_collide(void);
void s1_player_wheels(void);
void s1_player_height(void);

#endif
