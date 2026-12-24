/* s1_hud_cockpit.h - Screamer's dashboard and the cockpit picture: see s1_hud_cockpit.c */
#ifndef OPENSCREAMER_S1_HUD_COCKPIT_H
#define OPENSCREAMER_S1_HUD_COCKPIT_H

extern int g_dash[29];
extern int g_have_dash;
extern float g_needle_speed, g_needle_rpm;

void cockpit_load(int model, int livery);
void cockpit_draw(void);
void dash_load(int model);
void dash_step(void);

#endif
