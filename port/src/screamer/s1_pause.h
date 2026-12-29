/* s1_pause.h - Screamer's CD player and its question at the end of a race: see s1_pause.c */
#ifndef OPENSCREAMER_S1_PAUSE_H
#define OPENSCREAMER_S1_PAUSE_H

extern int g_dialog_sel, g_rpl_view;
/* (track: the song's number, which is the disc's track less one; first, last: the songs the screen lists;
   changed: another was chosen, and leaving plays it from its start) */
#include "common/held_key.h"

extern struct cd { int on, sel, chan, track; float press, fade; int first, last, changed, waiting; held_key held; float dt; } g_cd;
extern int g_song_now;

void s1_cd_open(void);
void s1_cd_disc(void);      /* another disc in the drive, or none: its tracks are read again */
void s1_cd_key(int key);
void s1_cd_draw(float dt);
void s1_dialog_draw(int tick);

struct os_state;
void s1_pause_state_list(struct os_state *io);   /* the pause's and the CD player's part of Screamer's state (engine/state.h) */

#endif
