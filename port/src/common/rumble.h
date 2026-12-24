/* rumble.h - the controller's two motors: see rumble.c */
#ifndef OPENSCREAMER_RUMBLE_H
#define OPENSCREAMER_RUMBLE_H

extern struct kick { float low, high, hold; } g_kick;
extern float g_rumble_low, g_rumble_high;

void rumble_kick(float low, float high, float seconds);
void rumble_show(int driving);

#endif
