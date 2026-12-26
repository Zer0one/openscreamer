#ifndef OPENSCREAMER_SR_MENU_H
#define OPENSCREAMER_SR_MENU_H

#include "engine/state.h"
#include "screamerrally/sr_menu_text.h"

extern sr_text_line sr_strings[260];

int sr_menu(void);
/* the state: what the menu has read of the game's files (ahead of the lists that reading sets), and its record */
void sr_menu_things_state_list(os_state *io);
void sr_menu_state_list(os_state *io);

#endif
