/* window.h - the window, its texture and the events every screen reads: see window.c */
#ifndef OPENSCREAMER_WINDOW_H
#define OPENSCREAMER_WINDOW_H

#include <SDL.h>
#include <setjmp.h>
#include "engine/player_input.h"
#include "engine/render_format.h"

#define SDL_PollEvent(e) poll_event(e)

extern player_input g_player[OS_PLAYERS];
extern jmp_buf *g_next_part;
extern int g_window_closed;

SDL_Window *sys_window(SDL_Renderer **ren);
SDL_Texture *sys_texture(int w, int h);
void show_pixels(SDL_Texture *tex, const os_pixel *pixels, int rows);
void os_go(int argc, const char *a1, const char *a2);
void fps_toggle(void);
int poll_event(SDL_Event *e);
void fps_draw(void);

#endif
