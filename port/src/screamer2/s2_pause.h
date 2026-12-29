/* s2_pause.h - Screamer 2's pause screen, with its CD player: see s2_pause.c */
#ifndef OPENSCREAMER_S2_PAUSE_H
#define OPENSCREAMER_S2_PAUSE_H

#include "common/held_key.h"


extern struct s2_pz { int on, sel, n, item[4], cd, cd_sel, chan, first, last, track; float clock, pressed, dt; held_key held;
 } g_s2_pz;

void s2_pause_open(void);
void s2_pause_draw(float dt);
int s2_pause_key(int k);
void s2_music_changed(void);    /* another disc in the drive, or none (engine/engine.h, disc) */

struct os_state;
void s2_pause_state_list(struct os_state *io);

#endif
