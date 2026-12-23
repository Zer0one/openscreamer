#ifndef OS_RALLY_RANDOM_H
#define OS_RALLY_RANDOM_H

#include <stdint.h>

/* STARTL 0xadcf0. The game and Watcom share one word for the running
 * program. The caller owns it so separate Rally instances stay independent. */
static inline unsigned rally_random_next(uint32_t *state)
{
    *state = *state * UINT32_C(1103515245) + UINT32_C(12345);
    return (*state >> 16) & 32767;
}

#endif
