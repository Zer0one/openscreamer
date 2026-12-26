#ifndef OPENSCREAMER_SR_MENU_BANKS_H
#define OPENSCREAMER_SR_MENU_BANKS_H

#include "engine/state.h"

int sr_menu_geometry_list(unsigned *active,const unsigned char *list,int acquire);
/* the state of what the menu has read of the game's files; `active` is its banks in hand */
void sr_menu_banks_state(os_state *io,unsigned *active);

#endif
