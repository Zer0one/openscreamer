/* frame.h - a picture's turn in a race: see frame.c */
#ifndef OPENSCREAMER_FRAME_H
#define OPENSCREAMER_FRAME_H

void  frame_clock(void);
float frame_time(void);
float frame_bench(float dt, float *fade);
void  frame_fade_in(float *fade, float dt);
int   frame_title_turn(void);
int   frame_shots(void);
void  frame_picture(void);          /* the picture is ready for the host ... */
void  frame_shown(void);            /* ... and was shown */
void  frame_fade_out_begin(void);
int   frame_fade_out_turn(void);

struct os_state;
void frame_state_list(struct os_state *io);       /* a turn's part of a game's state (engine/state.h) */

#endif
