#ifndef OPENSCREAMER_SR_MENU_ATTRACT_DRAW_H
#define OPENSCREAMER_SR_MENU_ATTRACT_DRAW_H

#include <SDL.h>
#include "screamerrally/sr_menu_attract.h"
#include "screamerrally/sr_menu_text.h"

void rally_attract_blank(SDL_Renderer *renderer, SDL_Texture *texture, const char *stage);
void rally_attract_draw(const rally_attract_frame *frame, const rally_text_line *text);

#endif
