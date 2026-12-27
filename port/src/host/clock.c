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
    uint64_t heard_us, heard_rest;   /* the time as it is heard (host_clock_heard), and what a division left of it */
    uint32_t seed;
    unsigned asked;                  /* readings since it last moved */
    int      ended;
} fixed_clock;

/* NULL: the computer's clock.  Set before the program's state is saved (os_state_save), the
   pointer comes back with it between the parts, and what it points at is never put back. */
static fixed_clock *g_fixed;

/* THE FRAME RATE and the pace that comes of it, kept in the same way.  The computer's clock goes on
   from where it stood when the rate was chosen, so that a change neither jumps nor goes back. */
typedef struct {
    int      rate, past_fifty;
    uint64_t ms, fine;               /* the clock when the rate was chosen ... */
    uint64_t real_ms, real_fine;     /* ... and the computer's then */
} clock_pace;
static clock_pace *g_pace;

void host_clock_open(void)
{
    if (!g_pace) g_pace = os_keep_calloc(1, sizeof *g_pace);
    if (g_pace) g_pace->rate = HOST_RATE;
}

int host_frame_rate_now(void) { return g_pace ? g_pace->rate : HOST_RATE; }
int host_clock_pace(void)     { return g_pace && g_pace->rate == HOST_RATE_FAST && !g_pace->past_fifty ? HOST_RATE_FAST : HOST_RATE; }

static uint64_t paced(uint64_t from, uint64_t real_from, uint64_t real)
{
    return from + (real - real_from) * (uint64_t)host_clock_pace() / HOST_RATE;
}

static void pace_choose(int rate, int past_fifty)
{
    if (!g_pace || (rate == g_pace->rate && past_fifty == g_pace->past_fifty)) return;
    const uint64_t ms = host_real_ms(), fine = host_real_fine();
    g_pace->ms = paced(g_pace->ms, g_pace->real_ms, ms); g_pace->real_ms = ms;
    g_pace->fine = paced(g_pace->fine, g_pace->real_fine, fine); g_pace->real_fine = fine;
    g_pace->rate = rate;
    g_pace->past_fifty = past_fifty;
}

void host_frame_rate(int rate)
{
    pace_choose(rate == HOST_RATE_FAST || rate == HOST_RATE_SLOW ? rate : HOST_RATE, g_pace && g_pace->past_fifty);
}

void host_clock_past_fifty(int can)
{
    pace_choose(host_frame_rate_now(), can != 0);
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
    os_keep_free(g_pace);
    g_fixed = NULL;
    g_pace = NULL;
}

int host_clock_is_fixed(void) { return g_fixed != NULL; }

static void fixed_on(uint64_t us)
{
    g_fixed->us += us;
    const uint64_t heard = us * HOST_RATE + g_fixed->heard_rest, pace = (uint64_t)host_clock_pace();
    g_fixed->heard_us += heard / pace;
    g_fixed->heard_rest = heard % pace;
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

uint64_t host_clock_heard(void) { return g_fixed ? g_fixed->heard_us : 0; }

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
    if (!g_fixed) return g_pace ? paced(g_pace->ms, g_pace->real_ms, host_real_ms()) : host_real_ms();
    fixed_asked();
    return g_fixed->us / 1000;
}

uint64_t host_fine(void)
{
    if (!g_fixed) return g_pace ? paced(g_pace->fine, g_pace->real_fine, host_real_fine()) : host_real_fine();
    fixed_asked();
    return g_fixed->us;
}

uint64_t host_fine_rate(void)
{
    return g_fixed ? 1000000 : host_real_fine_rate();
}

void host_wait(unsigned ms)
{
    if (!g_fixed) host_real_wait((ms * HOST_RATE + (unsigned)host_clock_pace() - 1) / (unsigned)host_clock_pace());     /* (never nothing for something: loops wait so) */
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
