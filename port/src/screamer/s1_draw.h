/* s1_draw.h - Screamer's walk through the scene, and the cars' models: see s1_draw.c */
#ifndef OPENSCREAMER_S1_DRAW_H
#define OPENSCREAMER_S1_DRAW_H

#include "common/mesh.h"
#include "common/view.h"

extern mesh s1_car_mesh[7];
extern int s1_car_mesh_ok[7];

void s1_draw_legacy_scene(const camera *cam);
int s1_car_ground(const mesh *mm, float x, float y, float ref, float yaw, float *z, float *pitch, float *roll);
void s1_cars_load(const char *gfxdir);

#endif
