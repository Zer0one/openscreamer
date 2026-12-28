/* logo.h - the 3dfx logo before a game's first screen in 3Dfx, from the player's own file: see logo.c */
#ifndef OPENSCREAMER_LOGO_H
#define OPENSCREAMER_LOGO_H

struct os_state;

int  logo_part(void);                           /* 1: this part is the logo's, and it is over at once where there is none */
void logo_card_close(void);                     /* its card is let go; the next picture opens another (raster.c, glide_close) */
void logo_state_list(struct os_state *io);      /* its part of a game's state (engine/state.h) */

#endif
