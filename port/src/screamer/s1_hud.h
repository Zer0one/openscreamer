/* s1_hud.h - Screamer's race screen: see s1_hud.c */
#ifndef OPENSCREAMER_S1_HUD_H
#define OPENSCREAMER_S1_HUD_H

int s1_radar_zoom(void);                 /* 24, 48 or 72, 0 = no radar */

void s1_hud_draw(int instruments);

struct os_state;
void s1_hud_state_list(struct os_state *io);   /* the race screen's part of Screamer's state (engine/state.h) */

#endif
