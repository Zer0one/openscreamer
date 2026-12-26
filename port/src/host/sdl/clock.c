/*
 * clock.c - the computer's clock for the one clock (host/clock.h): SDL's milliseconds, its
 * fine counter and its sleep.  And what a run can ask of the clock at its start.
 */

#include <SDL.h>
#include <stdlib.h>

#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/port.h"

uint64_t host_real_ms(void)        { return SDL_GetTicks64(); }
uint64_t host_real_fine(void)      { return SDL_GetPerformanceCounter(); }
uint64_t host_real_fine_rate(void) { return SDL_GetPerformanceFrequency(); }
void     host_real_wait(unsigned ms) { SDL_Delay(ms); }

/*
 * Switches of one run, for checks that must repeat:
 *   OS_CLOCK=<microseconds>   the fixed clock, a picture taking that long (16667: sixty a
 *                             second).  Nothing waits for the real time then: without a screen
 *                             that holds each picture for its turn the run is as fast as the
 *                             computer.
 *   OS_SEED=<number>          with it: the seed of what the games draw by lot (0 if not given)
 *   OS_CLOCK_END=<ms>         with it: the window is closed when that much has passed
 *   OS_FRAMERATE=30|50|60     the Frame Rate, with either clock (host/clock.h), until the
 *                             launcher sets its own
 *   OS_HOSTLOG=<file>         every picture shown and the sound played, a line each (host/log.h)
 */
/* (SDL lets go of the controllers and its threads itself) */
void host_end(void)
{
    host_window_close();
    SDL_Quit();
}

/* the run's switches are the environment's (host/host.h) */
const char *host_switches(void) { return NULL; }
const char *host_switch(const char *name) { return (getenv)(name); }

void host_begin(void)
{
    const char *step = getenv("OS_CLOCK");
    host_log_open(getenv("OS_HOSTLOG"));
    if (getenv("OS_FRAMERATE")) host_frame_rate(atoi(getenv("OS_FRAMERATE")));
    if (!step) return;
    const char *seed = getenv("OS_SEED"), *end = getenv("OS_CLOCK_END");
    host_clock_fixed(strtoull(step, NULL, 10), seed ? (uint32_t)strtoul(seed, NULL, 10) : 0);
    if (end) host_clock_end(strtoull(end, NULL, 10));
}
