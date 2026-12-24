/* frame.h - a picture's turn in a race: see frame.c */
#ifndef OPENSCREAMER_FRAME_H
#define OPENSCREAMER_FRAME_H

#include <SDL.h>

void  frame_clock(void);
float frame_time(void);
float frame_bench(float dt, float *fade);
void  frame_fade_in(float *fade, float dt);
int   frame_title_turn(void);
void  frame_full_screen(SDL_Window *win);
int   frame_shots(void);
void  frame_show(SDL_Texture *tex, SDL_Renderer *ren);
void  frame_fade_out(SDL_Texture *tex, SDL_Renderer *ren);

#endif
