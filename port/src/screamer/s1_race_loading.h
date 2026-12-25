/* s1_race_loading.h - the loading screen before a race: see s1_race_loading.c */
#ifndef OPENSCREAMER_S1_RACE_LOADING_H
#define OPENSCREAMER_S1_RACE_LOADING_H

#include "engine/flow.h"

int s1_loading_begin(int track, int cheat);
os_step_next s1_loading_step(int *goes_on);

struct os_state;
void s1_loading_state_list(struct os_state *io);   /* the loading picture's part of Screamer's state (engine/state.h) */

#endif
