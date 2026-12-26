/*
 * rumble.c - the controller's two motors.  The port's own; the strengths are each game's.
 */

#include <stdio.h>
#include <stdlib.h>

#include "host/port.h"
#include "host/controls.h"
#include "common/rumble.h"
#include "screamer/s1_race.h"
#include "engine/state.h"

/*
 * RUMBLE.  The port's own: the game of 1995 had nothing of the kind (its
 * controls only read the keyboard and the game port).  A controller has a
 * heavy, slow motor and a light, fast one; what the car goes through is
 * turned into strengths 0..1 for the two.
 *
 *   KNOCKS (rumble_kick: a strength held for a moment, then dying away)
 *     a wall            by the speed it cost: a scrape is a tremble, a square hit a thump
 *     the crash         both motors full as the car is thrown up, then each landing,
 *                       weaker every time
 *     another car       a short thud for every moment of contact
 *     a cone or sign    a tick, mostly the light motor
 *   WHAT GOES ON AS LONG AS IT LASTS (s1_rumble_step)
 *     grass             the heavy motor, by the wheels on it and the speed, shuddering
 *                       with the same  (x + y) & 15  that jolts the wheels' heights
 *     skidding          the light motor, more the faster the car slides sideways
 *     locked wheels     both, lightly
 *     wheelspin off the line   mostly the light one
 *     a spin            the heavy one
 *
 * Nothing while a replay or the intro runs, once the race is over, or while
 * the race stands still (the question, the CD player).  OS_NORUMBLE=1 switches it off;
 * OS_RUMBLE_GAIN=x multiplies it; OS_RUMBLELOG=1 prints
 * what is sent.
 */
struct kick g_kick;
float g_rumble_low, g_rumble_high;

void rumble_kick(float low, float high, float seconds)
{
    if (low > g_kick.low) g_kick.low = low;
    if (high > g_kick.high) g_kick.high = high;
    if (seconds > g_kick.hold) g_kick.hold = seconds;
}

/* once a step of a race: a knock is held, then dies away in about a fifth of a second ... */
void rumble_fade(float dt)
{
    if (g_kick.hold > 0.0f) g_kick.hold -= dt;
    else {
        g_kick.low -= dt * 5.0f;  if (g_kick.low < 0.0f) g_kick.low = 0.0f;
        g_kick.high -= dt * 5.0f; if (g_kick.high < 0.0f) g_kick.high = 0.0f;
    }
}

/* ... and the two motors get what goes on (the game's own sums) and what is left of the knock */
void rumble_give(float low, float high)
{
    low += g_kick.low; high += g_kick.high;
    g_rumble_low = low > 1.0f ? 1.0f : low;
    g_rumble_high = high > 1.0f ? 1.0f : high;
}

/* once a picture: `driving` is 0 whenever the player is not at the wheel */
void rumble_show(int driving)
{
    static int on = -1;
    if (on < 0) on = !getenv("OS_NORUMBLE");
    const int go = on && driving;
    float gain = 1.0f;
    if (getenv("OS_RUMBLE_GAIN")) gain = (float)atof(getenv("OS_RUMBLE_GAIN"));
    if (!go) { g_kick.low = g_kick.high = g_kick.hold = 0.0f; g_rumble_low = g_rumble_high = 0.0f; }
    controls_rumble(g_rumble_low * gain, g_rumble_high * gain);
    if (getenv("OS_RUMBLELOG") && (g_rumble_low > 0.0f || g_rumble_high > 0.0f))
        printf("rumble %.2fs  heavy %.2f  light %.2f\n", g_race_clock, g_rumble_low, g_rumble_high);
}

/* THE RUMBLE'S STATE (engine/state.h) */
void rumble_state_list(os_state *io)
{
    os_state_var(io, g_kick); os_state_var(io, g_rumble_low); os_state_var(io, g_rumble_high);
}
