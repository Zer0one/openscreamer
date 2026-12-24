#ifndef OS_RALLY_COLUMN_H
#define OS_RALLY_COLUMN_H

#include <stdint.h>

/* START65H e3060..e358b. The software renderer walks both polygon edges
 * in screen X. UV coordinates at the vertices use eight subtexels. */
typedef struct {
    int x, y, u8, v8;
    float inv_z;
} rally_column_vertex;

typedef struct {
    int y, u, v;
} rally_column_edge;

/* Which of the DOS column writers steps the texture. */
enum { RALLY_COLUMN_REFLECTION, RALLY_COLUMN_GLASS, RALLY_COLUMN_TEXTURE };

typedef struct {
    int top, bottom, u, v, du, dv;
    uint32_t packed_start, packed_step;
} rally_column_span;

static inline int rally_edge_reciprocal(int width)
{
    /* Both DOS tables repeat the following entry at multiples of eleven. */
    return width == 1 ? 65535 : 65536 / (width + (width % 11 == 0));
}

static inline rally_column_edge rally_edge_at(const rally_column_vertex *a,
                                             const rally_column_vertex *b, int x, int glass)
{
    int width = b->x - a->x, step = x - a->x;
    int r = rally_edge_reciprocal(width);
    int shift = glass ? 11 : 4;
    int factor = glass ? 32 : 4096;
    int64_t u_step = ((int64_t)(b->u8 - a->u8) * r) >> shift;
    int64_t v_step = ((int64_t)(b->v8 - a->v8) * r) >> shift;
    if (glass) { u_step += u_step < 0; v_step += v_step < 0; }
    return (rally_column_edge){
        a->y + (int)(((int64_t)(b->y - a->y) * r * step) >> 16),
        (int)(a->u8 * factor + u_step * step),
        (int)(a->v8 * factor + v_step * step)
    };
}

static inline int rally_reflection_column(const rally_column_vertex *vertices, int count,
                                          int x, int last_x, int glass, rally_column_span *out)
{
    rally_column_edge edges[2];
    unsigned found = 0;
    for (int i = 0; i < count; ++i) {
        const rally_column_vertex *a = &vertices[i], *b = &vertices[(i + 1) % count];
        int side = a->x > b->x;
        if (side) { const rally_column_vertex *t = a; a = b; b = t; }
        if (a->x == b->x || x < a->x || x > b->x || (x == b->x && x != last_x)) continue;
        edges[side] = rally_edge_at(a,b,x,glass);
        found |= 1u << side;
    }
    if (found != 3) return 0;
    rally_column_edge top=edges[0], bottom=edges[1];
    int height = bottom.y - top.y;
    if (height <= 0) return 0;
    *out = (rally_column_span){
        top.y, bottom.y, top.u >> 7, top.v >> 7,
        ((bottom.u - top.u) >> 7) / height, ((bottom.v - top.v) >> 7) / height,
        0, 0
    };
    if (glass) {
        /* START65H da564..da59f uses the table initialized to 32767 / h. The
         * solid and cut-out writers first clear four bits (d87e0, bbdb0). */
        if (glass == RALLY_COLUMN_TEXTURE) { top.u &= ~15; top.v &= ~15; }
        int r = 32767 / height;
        uint32_t product = (uint32_t)((int64_t)(bottom.u - top.u) * r);
        uint32_t rotated = (product << 9) | (product >> 23);
        int dv = (int)(((int64_t)(bottom.v - top.v) * r) >> 15);
        out->u = (top.u >> 8) & 255;
        out->du = rotated & 255;
        out->packed_start = ((uint32_t)top.u << 24) | (uint16_t)top.v;
        out->packed_step = (rotated & 0xffff0000u) | (uint16_t)dv;
    }
    return 1;
}

static inline unsigned rally_column_texel(const rally_column_span *s, int row, int glass)
{
    if (glass) {
        /* The two fractional accumulators share a register. The carry into
         * the integer U byte is part of the original ADD/ADC pair. */
        uint64_t phase = s->packed_start + (uint64_t)(unsigned)row * s->packed_step;
        unsigned u = (s->u + (unsigned)row*s->du + (unsigned)(phase >> 32)) & 255;
        return (((unsigned)phase >> 8) & 255)*256 + u;
    }
    unsigned u = ((s->u + row*s->du) >> 8) & 127;
    unsigned v = ((s->v + row*s->dv) >> 8) & 127;
    return v*256 + u;
}

/* Rows written under the last sampled one, with its texel again: every indexed
 * writer closes with one (STARTL bbe6a, cc517), the 65K solid and cut-out
 * writers too, and START65H d88d0 adds a second below solid textures. */
static inline int rally_column_tail(int type, int highcolour, int high_resolution)
{
    if (!highcolour || type == 64) return 1;
    return type == 16 ? 1 + (high_resolution != 0) : 0;
}

#endif
