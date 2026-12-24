/* frame.h - a picture's turn in a race: see frame.c */
#ifndef OPENSCREAMER_FRAME_H
#define OPENSCREAMER_FRAME_H

void  frame_clock(void);
float frame_time(void);
float frame_bench(float dt, float *fade);
void  frame_fade_in(float *fade, float dt);
int   frame_title_turn(void);
int   frame_shots(void);
void  frame_show(void);
void  frame_fade_out(void);

#endif
