/* sr_draw_world.h - Rally's walk through the scene: see sr_draw_world.c */
#ifndef OPENSCREAMER_SR_DRAW_WORLD_H
#define OPENSCREAMER_SR_DRAW_WORLD_H

#include "common/scene.h"
#include "common/view.h"

void sr_draw_world(const camera *cam, const scene_object *actors, int nactor);   /* the scene, if any, and what moves in it */

#endif
