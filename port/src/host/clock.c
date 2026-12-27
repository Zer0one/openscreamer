/*
 * clock.c - the one clock (clock.h): the computer's, passed on as the host gives it, or the
 * fixed one, kept here.
 *
 * THE FIXED CLOCK counts microseconds.  It starts at one second (some code takes 0 for
 * "never"), goes on by a picture's time when the host has shown one and by what host_wait is
 * asked, and by nothing else: reading it does not move it.  One exception keeps a loop that
 * waits by reading the clock alone from standing for ever: after 200000 readings with no
 * move, a millisecond passes.  So the time a part of the program sees depends only on what it
 * showed and waited for -- the same on every run.
 */

#include <stdint.h>
#include <stdlib.h>

#include "engine/state.h"
#include "host/clock.h"
#include "host/port.h"
#include "host/sound.h"

typedef struct {
    uint64_t us, step_us, end_us;
    uint32_t seed;
    unsigned asked;                  /* readings since it last moved */
    int      ended;
} fixed_clock;

/* NULL: the computer's clock.  Set before the program's state is saved (os_state_save), the
   pointer comes back with it between the parts, and what it points at is never put back. */
static fixed_clock *g_fixed;

/* THE FRAME RATE, kept in the same way. */
static int *g_rate;

void host_clock_open(void)
{
    if (!g_rate) g_rate = os_keep_calloc(1, sizeof *g_rate);
    if (g_rate) *g_rate = HOST_RATE;
}

int host_frame_rate_now(void) { return g_rate ? *g_rate : HOST_RATE; }

void host_frame_rate(int rate)
{
    if (g_rate) *g_rate = rate == HOST_RATE_FAST || rate == HOST_RATE_SLOW ? rate : HOST_RATE;
}

void host_clock_fixed(uint64_t step_us, uint32_t seed)
{
    if (!g_fixed) g_fixed = os_keep_calloc(1, sizeof *g_fixed);
    if (!g_fixed) return;
    if (!g_fixed->us) g_fixed->us = 1000000;
    g_fixed->step_us = step_us ? step_us : 16667;
    g_fixed->seed = seed;
}

void host_clock_let_go(void)
{
    os_keep_free(g_fixed);
    os_keep_free(g_rate);
    g_fixed = NULL;
    g_rate = NULL;
}

int host_clock_is_fixed(void) { return g_fixed != NULL; }

static void fixed_on(uint64_t us)
{
    g_fixed->us += us;
    g_fixed->asked = 0;
    host_sound_clock();
}

static void fixed_asked(void)
{
    if (++g_fixed->asked > 200000) fixed_on(1000);
}

void host_clock_shown(void)
{
    if (g_fixed) fixed_on(g_fixed->step_us);
}

void host_clock_on(uint64_t us)
{
    if (g_fixed && us) fixed_on(us);
}

void host_clock_again(void)
{
    if (!g_fixed) return;
    g_fixed->us = 1000000;
    g_fixed->asked = 0;
    g_fixed->end_us = 0;
    g_fixed->ended = 0;
}

void host_clock_end(uint64_t ms)
{
    if (g_fixed) g_fixed->end_us = ms ? g_fixed->us + ms * 1000 : 0;
}

int host_clock_ended(void)
{
    if (!g_fixed || !g_fixed->end_us || g_fixed->ended || g_fixed->us < g_fixed->end_us) return 0;
    return g_fixed->ended = 1;
}

uint64_t host_ms(void)
{
    if (!g_fixed) return host_real_ms();
    fixed_asked();
    return g_fixed->us / 1000;
}

uint64_t host_fine(void)
{
    if (!g_fixed) return host_real_fine();
    fixed_asked();
    return g_fixed->us;
}

uint64_t host_fine_rate(void)
{
    return g_fixed ? 1000000 : host_real_fine_rate();
}

void host_wait(unsigned ms)
{
    if (!g_fixed) host_real_wait(ms);
    else fixed_on((uint64_t)ms * 1000);
}

/* the fixed clock's time is a game's state (engine/state.h); the computer's clock is nobody's */
void host_clock_state_list(os_state *io)
{
    fixed_clock none = { 0 }, *c = g_fixed ? g_fixed : &none;
    os_state_var(io, c->us);
    os_state_var(io, c->asked);
}

uint32_t host_chance(void)
{
    return (uint32_t)host_ms() + (g_fixed ? g_fixed->seed : 0);
}
