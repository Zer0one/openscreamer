/* keys.h - SDL's keys and events as the engines know them (engine/keys.h), and the events with
   the game controllers in them: what window.c and controls.c share.  See keys.c */
#ifndef OPENSCREAMER_SDL_KEYS_H
#define OPENSCREAMER_SDL_KEYS_H

#include <SDL.h>
#include "engine/keys.h"

int os_key_of(SDL_Keycode key);             /* by what is printed on it */
SDL_Keycode sdl_key_of(int key);
int os_place_of(SDL_Scancode place);        /* by where it is */
SDL_Scancode sdl_place_of(int place);
void os_event_of(const SDL_Event *from, os_event *to);

/* SDL_PollEvent, with the game controller's buttons turned into the keys the
   program already knows (controls.c) */
int controls_poll(SDL_Event *ev);

#endif
