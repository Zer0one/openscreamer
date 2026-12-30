/*
 * rumble.c - the controller's two motors.  The port's own; the strengths are each game's.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/rumble.h"
#include "screamer/s1_race.h"
#include "engine/state.h"

/*
 * RUMBLE.  The port's own: the game of 1995 had nothing of the kind (its
 * controls only read the keyboard and the game port).  A controller has a
 * heavy, slow motor and a light, fast one; what the car goes through is
 * turned into strengths 0..1 for the two.  Every player has his own two, on his own
 * controller: two players on one screen feel each what his own car goes through.
 *
 * SCREAMER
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
 * SCREAMER 2 AND SCREAMER RALLY (rumble_car: the two share their knock routine, the slip of their
 * tyres and the table of the kinds of ground, so one rule serves both)
 *   a knock  (walls, other cars: the force the damage is counted from -- 2000 is what the games
 *            count as a hard one) a thump by its force, as Screamer's wall
 *   off the road   the heavy motor, by the wheels there and the speed, shuddering with the place
 *   a skid   the light motor, while the slip is under 0.93 (when the tyres smoke): more the
 *            further under -- wheelspin off the line is one too
 *
 * Nothing while a replay or the intro runs, once the player's race is over, or while
 * the race stands still (the question, the CD player).  OS_NORUMBLE=1 switches it off;
 * OS_RUMBLE_GAIN=x multiplies it; OS_RUMBLELOG=1 prints
 * what is sent.
 */
static struct { float low, high, hold; } g_kick[OS_PLAYERS];
static float g_low[OS_PLAYERS], g_high[OS_PLAYERS];

void rumble_kick(int player, float low, float high, float seconds)
{
    if (low > g_kick[player].low) g_kick[player].low = low;
    if (high > g_kick[player].high) g_kick[player].high = high;
    if (seconds > g_kick[player].hold) g_kick[player].hold = seconds;
}

/* once a step of a race: a knock is held, then dies away in about a fifth of a second ... */
void rumble_fade(int player, float dt)
{
    if (g_kick[player].hold > 0.0f) g_kick[player].hold -= dt;
    else {
        g_kick[player].low -= dt * 5.0f;  if (g_kick[player].low < 0.0f) g_kick[player].low = 0.0f;
        g_kick[player].high -= dt * 5.0f; if (g_kick[player].high < 0.0f) g_kick[player].high = 0.0f;
    }
}

/* ... and the two motors get what goes on (the game's own sums) and what is left of the knock */
void rumble_give(int player, float low, float high)
{
    low += g_kick[player].low; high += g_kick[player].high;
    g_low[player] = low > 1.0f ? 1.0f : low;
    g_high[player] = high > 1.0f ? 1.0f : high;
}

/* a step of a race in Screamer 2 and Screamer Rally */
void rumble_car(int player, const rumble_feel *f, float dt)
{
    float low = 0.0f, high = 0.0f;
    rumble_fade(player, dt);
    if (f->knock > 50.0f) {
        const float k = f->knock / 3000.0f > 1.0f ? 1.0f : f->knock / 3000.0f;
        rumble_kick(player, 0.2f + 0.8f * k, 0.2f + 0.5f * k, 0.05f + 0.15f * k);
    }
    float v = f->speed / 120.0f;
    if (v > 1.0f) v = 1.0f;
    if (f->off && v > 0.02f) {
        const float jolt = (float)(((f->x + f->y) >> 6) & 15) / 15.0f;
        low += (float)f->off * 0.25f * v * (0.3f + 0.5f * jolt);
        high += (float)f->off * 0.25f * v * 0.15f;
    }
    if (f->down && f->slip < 0.93f) {
        const float s = (0.93f - f->slip) * 4.0f;
        high += 0.25f + 0.3f * (s > 1.0f ? 1.0f : s);
    }
    rumble_give(player, low, high);
    if (getenv("OS_FEELLOG"))                    /* a test */
        printf("feel %d knock %.0f slip %.3f speed %.1f down %d off %d\n", player, (double)f->knock, (double)f->slip, (double)f->speed, f->down, f->off);
}

/* once a picture, for both: 0 whenever that player is not at the wheel */
void rumble_show(int first, int second)
{
    static int on = -1;
    const int driving[OS_PLAYERS] = { first, second };
    float gain = 1.0f;
    if (on < 0) on = !getenv("OS_NORUMBLE");
    if (getenv("OS_RUMBLE_GAIN")) gain = (float)atof(getenv("OS_RUMBLE_GAIN"));
    for (int p = 0; p < OS_PLAYERS; p++) {
        if (!on || !driving[p]) { memset(&g_kick[p], 0, sizeof g_kick[p]); g_low[p] = g_high[p] = 0.0f; }
        controls_rumble(p, g_low[p] * gain, g_high[p] * gain);
        if (getenv("OS_RUMBLELOG") && (g_low[p] > 0.0f || g_high[p] > 0.0f))
            printf("rumble %.2fs  player %d  heavy %.2f  light %.2f\n", g_race_clock, p + 1, g_low[p], g_high[p]);
    }
}

/* THE RUMBLE'S STATE (engine/state.h) */
void rumble_state_list(os_state *io)
{
    os_state_var(io, g_kick); os_state_var(io, g_low); os_state_var(io, g_high);
}
