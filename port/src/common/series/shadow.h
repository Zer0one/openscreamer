#ifndef OS_SERIES_SHADOW_H
#define OS_SERIES_SHADOW_H

#include "common/maths.h"
#include <stdint.h>

/* Planar 3Dfx shadow placement in S2 (0x2cfd0) and Rally (0x2d0bc).
 * The x86 routines square integer camera offsets in a 32-bit register,
 * then truncate the displaced world position towards zero. A nonpositive
 * squared distance produces an off-map anchor in both executables. */
static inline int series_shadow_anchor(int position[2], int x, int z, int eye_x, int eye_z)
{
    uint32_t dx = (uint32_t)x - (uint32_t)eye_x;
    uint32_t dz = (uint32_t)z - (uint32_t)eye_z;
    uint32_t squared = dx * dx + dz * dz;
    if (!squared || squared > INT32_MAX)
        return 0;
    double inverse = 1.0 / sqrt((double)squared);
    double placed_x = trunc(x + ((double)x - eye_x) * inverse * 30.0);
    double placed_z = trunc(z + ((double)z - eye_z) * inverse * 30.0);
    if (placed_x < INT32_MIN || placed_x > INT32_MAX || placed_z < INT32_MIN || placed_z > INT32_MAX)
        return 0;
    position[0] = (int)placed_x;
    position[1] = (int)placed_z;
    return 1;
}

#endif
