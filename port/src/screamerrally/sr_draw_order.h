#ifndef OS_RALLY_SCENE_ORDER_H
#define OS_RALLY_SCENE_ORDER_H

#include "screamerrally/sr_draw_transform.h"
#include <math.h>
#include <stdlib.h>

/* STRT3FX 0x821fb..0x8225b. The list stores squared world distance
 * divided by eight. FISTP rounds its square root before division by four. */
static inline int16_t rally_scene_weight(uint32_t units,int bias,int dynamic)
{
    return (int16_t)((dynamic?300:0)-bias-(lrint(sqrt((double)units))>>2));
}

/* STRT3FX 0x7a3ec..0x7a50a. The scan starts half a cell before
 * the rotated bounds and visits an extra cell unless it meets the map edge. */
typedef struct {
    int world_low,world_high,first_cell,last_cell;
} rally_scene_axis;

static inline rally_scene_axis rally_scan_axis(int eye,int a,int b)
{
    int low = a < b ? a : b, high = a > b ? a : b;
    if (low > -8192) low = -8192;
    if (high < 8192) high = 8192;
    low = eye+low < -0x100000 ? -0x100000 : eye+low;
    high = eye+high > 0xfffff ? 0xfffff : eye+high;
    rally_scene_axis axis={.world_low=low,.world_high=high};
    low += 0x100000-4096;
    high += 0x100000+4096;
    axis.first_cell = abs(low)>>13;
    axis.last_cell = axis.first_cell + (abs(high-low)>>13);
    if (axis.last_cell <= 253) axis.last_cell++;
    return axis;
}

/* STRT3FX 0x81fbc. Dynamic actors use inclusive world bounds before
 * the distance test. SHRD ESI,EBP,3 publishes a 32-bit distance key. */
static inline int rally_dynamic_in_bounds(int x,int z,rally_scene_axis xs,rally_scene_axis zs)
{
    return x>=xs.world_low && x<=xs.world_high && z>=zs.world_low && z<=zs.world_high;
}

/* Both MMP layers and the dynamic list store the low 32 bits after SHRD. */
static inline uint32_t rally_scene_distance(int dx,int dy,int dz)
{
    uint64_t sum=(uint64_t)((int64_t)dx*dx)+(uint64_t)((int64_t)dy*dy)+(uint64_t)((int64_t)dz*dz);
    return (uint32_t)(sum>>3);
}

/* The original uses two SHRDs on EDX:EAX. In the second one bit 32
 * of the product becomes the sign bit of the result. */
static inline int rally_sphere_edge(int value, int factor)
{
    uint64_t p = (uint64_t)((int64_t)value*factor);
    return (int32_t)(((p>>17)&INT32_MAX) | ((p>>1)&0x80000000u));
}

static inline int rally_sphere_in_view(const int delta[3], const rally_rotation *axes, int radius,
                                int far_z, int scale, int mirror, int cy, int bottom)
{
    int v[3];
    for (int k = 0; k < 3; ++k) {
        uint32_t dot = 0;
        for (int j = 0; j < 3; ++j) dot += (uint32_t)delta[j]*(uint32_t)(axes->axis[j][k]>>1);
        v[k] = (int32_t)dot >> 13;
    }
    int near_z = v[2]-radius;
    if (near_z>0 || v[2]+radius<=-far_z) return 0;
    int factor = scale*(0x800000/(near_z-128));
    if (mirror) factor >>= 1;
    int cx = 80*scale;
    return rally_sphere_edge(v[0]-radius,factor)+cx >= 0 &&
           rally_sphere_edge(v[0]+radius,factor)+cx <= 160*scale-1 &&
           rally_sphere_edge(v[1]-radius,factor)+cy >= 0 &&
           rally_sphere_edge(v[1]+radius,factor)+cy <= bottom;
}

#endif
