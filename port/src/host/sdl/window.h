/* window.h - the events every screen reads, as SDL has them: see window.c */
#ifndef OPENSCREAMER_WINDOW_H
#define OPENSCREAMER_WINDOW_H

#include <SDL.h>
#include "host/host.h"

#define SDL_PollEvent(e) poll_event(e)

int poll_event(SDL_Event *e);

#endif
