/*
 * clock.c - the one clock (host/clock.h), from the computer's: SDL's milliseconds, its fine
 * counter and its sleep.
 */

#include <SDL.h>

#include "host/clock.h"

uint64_t host_ms(void)        { return SDL_GetTicks64(); }
uint64_t host_fine(void)      { return SDL_GetPerformanceCounter(); }
uint64_t host_fine_rate(void) { return SDL_GetPerformanceFrequency(); }
void     host_wait(unsigned ms) { SDL_Delay(ms); }
