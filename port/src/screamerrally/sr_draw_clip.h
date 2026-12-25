#ifndef OS_RALLY_SCREEN_CLIP_H
#define OS_RALLY_SCREEN_CLIP_H

#include "common/maths.h"
#include <stdint.h>
#include <string.h>

/* Textured screen walker, STARTL 0xd5790. Texture coordinates and
 * signed DOS depth are interpolated in view space. */
typedef struct {
    int xy[2];
    float u, v, z;
} sr_screen_vertex;

enum { SR_CLIP_CAPACITY = 24 };

static inline sr_screen_vertex sr_screen_intersection(sr_screen_vertex outside,
                                                             sr_screen_vertex inside,
                                                             int axis, int edge, int affine)
{
    int distance = edge - outside.xy[axis];
    int length = inside.xy[axis] - outside.xy[axis];
    int other = axis ^ 1;
    sr_screen_vertex result;
    result.xy[axis] = edge;
    int32_t product = (int32_t)((int64_t)distance * (inside.xy[other] - outside.xy[other]));
    result.xy[other] = outside.xy[other] + product / length;

    double a = (double)distance * (128.0 - outside.z);
    double b = (double)(length-distance) * (128.0 - inside.z);
    double t = a / (a + b);
    if (affine) {
        /* (Screamer: along the screen, without the depth) */
        t = (double)distance / length;
        result.u = (float)((int)outside.u + distance * ((int)inside.u - (int)outside.u) / length);
        result.v = (float)((int)outside.v + distance * ((int)inside.v - (int)outside.v) / length);
        result.z = (float)(outside.z + t * ((double)inside.z - outside.z));
        return result;
    }
    result.u = (float)(outside.u + t * ((double)inside.u - outside.u));
    result.v = (float)(outside.v + t * ((double)inside.v - outside.v));
    result.z = (float)(outside.z + t * ((double)inside.z - outside.z));
    return result;
}

static inline int sr_screen_clip(sr_screen_vertex polygon[SR_CLIP_CAPACITY], int count,
                                    int right, int bottom, int flat, int affine)
{
    int edges[4] = {0, 0, right, bottom};
    int crossed[4] = {0};
    for (int i = 0; i < count; i++) {
        crossed[0] |= polygon[i].xy[0] < 0;
        crossed[1] |= polygon[i].xy[1] < 0;
        crossed[2] |= polygon[i].xy[0] > right;
        crossed[3] |= polygon[i].xy[1] > bottom;
    }
    sr_screen_vertex output[SR_CLIP_CAPACITY];
    for (int side = 0; side < 4; side++) {
        if (!crossed[side]) continue;
        int axis = side & 1, edge = edges[side], used = 0;
        /* Flat colour keeps the first surviving input vertex at the front.
         * The textured walker starts with the edge to the second vertex. */
        int start_inside = side < 2 ? polygon[0].xy[axis] >= edge : polygon[0].xy[axis] <= edge;
        if (flat && start_inside) output[used++] = polygon[0];
        for (int i = 0; i < count; i++) {
            sr_screen_vertex a = polygon[i], b = polygon[(i+1) % count];
            int a_in = side < 2 ? a.xy[axis] >= edge : a.xy[axis] <= edge;
            int b_in = side < 2 ? b.xy[axis] >= edge : b.xy[axis] <= edge;
            if (a_in != b_in) {
                if (used == SR_CLIP_CAPACITY) return 0;
                output[used++] = sr_screen_intersection(a_in ? b : a, a_in ? a : b, axis, edge, affine);
            }
            if (b_in && (!flat || i+1 < count)) {
                if (used == SR_CLIP_CAPACITY) return 0;
                output[used++] = b;
            }
        }
        if (used < 3) return 0;
        memcpy(polygon, output, used * sizeof *polygon);
        count = used;
    }
    return count;
}
#endif
