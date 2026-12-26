/* rumble.h - the controller's two motors: see rumble.c */
#ifndef OPENSCREAMER_RUMBLE_H
#define OPENSCREAMER_RUMBLE_H

extern struct kick { float low, high, hold; } g_kick;
extern float g_rumble_low, g_rumble_high;

void rumble_kick(float low, float high, float seconds);
void rumble_fade(float dt);
void rumble_give(float low, float high);
void rumble_show(int driving);

struct os_state;
void rumble_state_list(struct os_state *io);   /* the rumble's part of a game's state (engine/state.h) */

#endif
