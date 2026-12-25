/* frame.h - a picture's turn in a race: see frame.c */
#ifndef OPENSCREAMER_FRAME_H
#define OPENSCREAMER_FRAME_H

void  frame_clock(void);
float frame_time(void);
float frame_bench(float dt, float *fade);
void  frame_fade_in(float *fade, float dt);
int   frame_title_turn(void);
int   frame_shots(void);
void  frame_picture(void);          /* a race by steps: the picture is ready ... */
void  frame_shown(void);            /* ... and was shown */
void  frame_fade_out_begin(void);
int   frame_fade_out_turn(void);
void  frame_show(void);             /* a race that is still a loop: the two in one, */
void  frame_fade_out(void);         /* and the whole fade */

#endif
