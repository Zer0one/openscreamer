/* s1_draw_world.h - Screamer's walk through the scene as its DOS program does it: see s1_draw_world.c */
#ifndef OPENSCREAMER_S1_DRAW_WORLD_H
#define OPENSCREAMER_S1_DRAW_WORLD_H

#include "common/backdrop.h"
#include "common/view.h"

void s1_draw_world(const camera *cam);
void s1_draw_world_reset(void);            /* a race begins */
void s1_render_race(const camera *cam, const sky *backdrop);

#endif
