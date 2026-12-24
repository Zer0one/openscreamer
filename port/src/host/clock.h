/*
 * clock.h - the one clock.  No game reads the time anywhere else: every wait, every step that
 * follows the time and every blinking light asks here, and the host answers.
 *
 * Nothing here names SDL.  host/sdl/clock.c answers with the computer's clock; a host that is
 * called once a picture -- a Libretro core, the MiSTer, a check that has to repeat -- answers
 * with a clock that goes on by one picture's time when a picture is shown (the fixed clock).
 */
#ifndef OPENSCREAMER_HOST_CLOCK_H
#define OPENSCREAMER_HOST_CLOCK_H

#include <stdint.h>

uint64_t host_ms(void);              /* whole milliseconds; where it starts is the host's matter */
uint64_t host_fine(void);            /* the same time counted finely ... */
uint64_t host_fine_rate(void);       /* ... this many to the second */
void     host_wait(unsigned ms);     /* let this much time go by */

#endif
