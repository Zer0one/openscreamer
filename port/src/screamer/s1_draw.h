/* s1_draw.h - Screamer's walk through the scene, and the cars' models: see s1_draw.c */
#ifndef OPENSCREAMER_S1_DRAW_H
#define OPENSCREAMER_S1_DRAW_H

#include "common/mesh.h"
#include "common/view.h"

extern mesh car_mesh[7];
extern int car_mesh_ok[7];

void draw_legacy_scene(const camera *cam);
int car_ground(const mesh *mm, float x, float y, float ref, float yaw, float *z, float *pitch, float *roll);
void cars_load(const char *gfxdir);

#endif
