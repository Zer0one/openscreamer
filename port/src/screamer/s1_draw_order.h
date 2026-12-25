/* s1_draw_order.h - which objects Screamer's engine draws, and in what order: by the numbers alone */
#ifndef OPENSCREAMER_S1_DRAW_ORDER_H
#define OPENSCREAMER_S1_DRAW_ORDER_H

#include "common/maths.h"
#include <stdint.h>
#include "screamerrally/sr_draw_transform.h"

/* STARTL 0x82e88: the grid's cells to look through.  `low` and `high` are the world bounds of what
   moves; the cells are the bounds cut down to the box a cell can carry (`box`: x, z low, x, z high;
   NULL: none).  An axis on which nothing is left keeps its own bounds, and the second axis is then
   not cut at all. */
typedef struct { int low[2], high[2], first[2], last[2]; } s1_scan;

static inline s1_scan s1_scan_cells(int x, int z, int yaw, int depth, int width, const int box[4])
{
    const int16_t *turn = sr_turn_table[(2047 - yaw) & 2047];
    const int s = turn[0], c = turn[1], eye[2] = { x, z };
    const int64_t end = -depth, side = width;
    const int a[2] = { (int)((-side * c + end * s) >> 14), (int)((end * c + side * s) >> 14) };
    const int b[2] = { (int)((side * c + end * s) >> 14), (int)((end * c - side * s) >> 14) };
    s1_scan out;
    int from[2], to[2];
    for (int k = 0; k < 2; k++) {
        int lo = a[k] < b[k] ? a[k] : b[k], hi = a[k] < b[k] ? b[k] : a[k];
        if (lo > -0x2000) lo = -0x2000;
        if (hi < 0x2000) hi = 0x2000;
        lo += eye[k]; hi += eye[k];
        if (lo < -0x100000) lo = -0x100000;
        if (hi > 0xfffff) hi = 0xfffff;
        out.low[k] = lo; out.high[k] = hi;
        from[k] = lo + 0x100000; to[k] = hi + 0x100000;
    }
    for (int k = 0; box && k < 2; k++) {
        int lo = box[k] + 0x100000, hi = box[2 + k] + 0x100000;
        lo = lo < from[k] ? from[k] : lo > to[k] ? to[k] : lo;
        hi = hi < from[k] ? from[k] : hi > to[k] ? to[k] : hi;
        if (lo == hi) break;
        from[k] = lo; to[k] = hi;
    }
    for (int k = 0; k < 2; k++) {
        int span = abs(to[k] - from[k]) >> 13;
        out.first[k] = abs(from[k]) >> 13;
        if (out.first[k] + span <= 253) span++;
        out.last[k] = out.first[k] + span;
    }
    return out;
}

/* 0x8a705, 0x8a89a: a quarter of the squared distance is kept; its root, to the nearest whole number,
   is cut to a quarter again.  What moves counts 800 nearer; each kind of object has its own share. */
static inline int64_t s1_scene_distance(int dx, int dy, int dz)
{
    return ((int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz) >> 2;
}
static inline int s1_scene_weight(int64_t units, int bias, int moves)
{
    return -(int)(lrint(sqrt((double)units)) >> 2) + (moves ? 800 : 0) - bias;
}

/* 0x8af24: a car's block -- anything's that moves -- by its distance; 0x8b04c: a track piece's by half of it */
static inline int s1_block_version(int weight, int piece)
{
    return piece ? (weight > -6000 ? 0 : weight > -8000 ? 1 : 2) : weight > -4000 ? 0 : weight > -7000 ? 1 : 2;
}
#endif
