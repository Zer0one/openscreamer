/* s1_menu_intro.h - Screamer's introduction race with its credits: see s1_menu_intro.c */
#ifndef OPENSCREAMER_S1_MENU_INTRO_H
#define OPENSCREAMER_S1_MENU_INTRO_H

#include "common/splines.h"
#include "common/view.h"

extern struct in {
    int   st, block, out, line, xo[20];
    float t, logo_x, fade;
    gspline cam[1];
    int   have_cam, car, pending, next_car, cams_ready, cam_ok;
    float change, clock;
    camera view;
} g_in;
int s1_intro_shot(void);

void s1_intro_init(const char *data, int track);
void s1_intro_step(float dt);
void s1_intro_draw(void);

struct os_state;
void s1_intro_state_list(struct os_state *io);   /* the intro's part of Screamer's state (engine/state.h) */

#endif
