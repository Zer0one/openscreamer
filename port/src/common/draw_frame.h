/* draw_frame.h - one picture of the world: see draw_frame.c */
#ifndef OPENSCREAMER_DRAW_FRAME_H
#define OPENSCREAMER_DRAW_FRAME_H

#include "common/backdrop.h"
#include "common/scene.h"
#include "common/view.h"

extern const scene *g_scene;

int software_draws_as_dos(void);
void render_frame(const camera *cam, const sky *s);

#endif
