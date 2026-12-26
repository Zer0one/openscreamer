/* s2_menu_plain.h - the port's plain menu for Screamer 2: see s2_menu_plain.c */
#ifndef OPENSCREAMER_S2_MENU_PLAIN_H
#define OPENSCREAMER_S2_MENU_PLAIN_H

#include "engine/flow.h"

/* the menu, by steps: s2_menu_begin (0: there is none to show, the program is to end), then
   s2_menu_step for every picture until it answers OS_STEP_OVER with the track chosen, 1..7,
   the race's order given (s2_race_order.h) -- or 0 to leave */
int s2_menu_begin(void);
os_step_next s2_menu_step(int *track);

struct os_state;
void s2_menu_plain_state_list(struct os_state *io);     /* none while it is on the screen: said */

#endif
