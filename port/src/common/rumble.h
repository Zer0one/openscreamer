/* rumble.h - each player's controller's two motors: see rumble.c */
#ifndef OPENSCREAMER_RUMBLE_H
#define OPENSCREAMER_RUMBLE_H

#include "host/controls.h"

/* a player: 0 .. OS_PLAYERS - 1 */
void rumble_kick(int player, float low, float high, float seconds);
void rumble_fade(int player, float dt);
void rumble_give(int player, float low, float high);
void rumble_show(int first, int second);

/* what a car of Screamer 2 or Screamer Rally goes through in a frame of its race */
typedef struct {
    float knock, slip, speed;     /* the hardest knock's force, the tyres' hold (1: no slip), the speed */
    int x, y;                     /* the place */
    int down, off;                /* the wheels on the ground, and those of them off the road */
} rumble_feel;
/* off the road: the kinds of ground the two games' circuits call grass, and only they, throw up green
   blades (their smoke's first two bits) and have rolling sound 3.  Gravel, earth, sand and snow are
   the road itself on some circuits. */
static inline int rumble_off_road(int smoke, int rolling_sound) { return (smoke & 3) == 2 && rolling_sound == 3; }
void rumble_car(int player, const rumble_feel *f, float dt);

struct os_state;
void rumble_state_list(struct os_state *io);   /* the rumble's part of a game's state (engine/state.h) */

#endif
