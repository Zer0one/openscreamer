/* s1_hud_cockpit.h - Screamer's dashboard and the cockpit picture: see s1_hud_cockpit.c */
#ifndef OPENSCREAMER_S1_HUD_COCKPIT_H
#define OPENSCREAMER_S1_HUD_COCKPIT_H

extern int g_dash[29];
extern int g_have_dash;
extern float g_needle_speed, g_needle_rpm;

void s1_cockpit_load(int model, int livery);
void s1_cockpit_draw(void);
void s1_dash_load(int model);
void s1_dash_step(void);

#endif
