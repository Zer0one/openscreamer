#pragma once
/* Which triangles may be drawn together when each reads the pixel it writes over
 * (glide_opengl.c, glide_vulkan.c). */
#include "common/maths.h"
struct footprint { float x[3], y[3]; };
/* The rasterizer owns each shared edge once. A second triangle can read
 * the same framebuffer snapshot when its covered pixels are disjoint. */
static int separates_triangles(const struct footprint *a, const struct footprint *b)
{
    for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3, k = (i + 2) % 3;
        double nx = a->y[i] - a->y[j], ny = a->x[j] - a->x[i];
        double side = nx*(a->x[k]-a->x[i]) + ny*(a->y[k]-a->y[i]);
        if (side == 0) continue;
        if (side < 0) { nx = -nx; ny = -ny; }
        double guard = fabs(nx) + fabs(ny);
        int outside = 1, opposite = 1, shared = 0;
        for (int v = 0; v < 3; ++v) {
            double distance = nx*(b->x[v]-a->x[i]) + ny*(b->y[v]-a->y[i]);
            if (distance > -guard) outside = 0;
            if (distance > 0) opposite = 0;
            if (b->x[v] == a->x[i] && b->y[v] == a->y[i]) shared |= 1;
            if (b->x[v] == a->x[j] && b->y[v] == a->y[j]) shared |= 2;
        }
        if (outside || (shared == 3 && opposite)) return 1;
    }
    return 0;
}
