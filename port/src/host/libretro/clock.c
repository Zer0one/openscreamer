/*
 * clock.c - the computer's clock (host/clock.h).  The core runs on the fixed clock, which
 * libretro.c moves; nothing asks for the computer's.  It is answered all the same, and a wait on
 * it does not wait: a core never sleeps.
 */

#include <time.h>

#include "host/clock.h"

uint64_t host_real_fine(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

uint64_t host_real_ms(void)        { return host_real_fine() / 1000u; }
uint64_t host_real_fine_rate(void) { return 1000000u; }
void     host_real_wait(unsigned ms) { (void)ms; }
