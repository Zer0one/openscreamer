/*
 * s2_world.c - what Screamer 2's routines ask of the track.  Its ground and its walls.
 */

#include "common/maths.h"
#include <stdlib.h>

#include "host/port.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/scene.h"
#include "common/track.h"
#include "screamer2/s2_sim.h"
#include "screamer2/s2_world.h"

/* SCREAMER 2's routines ask what is under a wheel (the hook for 0x28ce6, s2_sim.c): the
   same search, and besides the height the surface's normal -- turned to point UP, as the
   wheel routine wants it (0x19cac pushes the car along its level part) -- and the piece's
   road kind */
/*
 * SCREAMER 2'S OWN "WHAT IS UNDER THIS POINT" (0x28ce6 -> 0x28db7 -> 0x4c24c, with 0x4c504 a
 * four-cornered face and 0x4c7de a three-cornered one), in whole numbers as the game does it:
 *
 *  - the nine cells round the point in the order of the table at 0x112e84, each cell's
 *    drivable pieces in stored order; a piece is looked at when the point is inside its first
 *    block's circle (radius, centre: the block's first three words);
 *  - the point is turned into the piece's frame (0x10388: cut to whole numbers) and up to
 *    five times moved 4 along both axes until a face holds it;
 *  - the faces in the order of the block's list at +0x28; a face holds the point when it is
 *    inside the corners' box and on the inner side (>= 0) of every edge of a TRIANGLE of it --
 *    corners 0 1 2, or for a four-cornered face else 0 2 3 -- one winding only;
 *  - the plane is THAT TRIANGLE's, from its corners (not the face's stored normal): n = A x B
 *    with A = corner 0 - the second, B = corner 0 - the third; a triangle standing on edge
 *    (n's height 0) is passed over; height = second corner's - ((point - it) . n) / n.height,
 *    the division cut off;
 *  - asked with 1 (0x4c474) the answer is only whether a face holds the point: no plane, and
 *    a face standing on edge counts;
 *  - the normal is turned back into the world (0x10388 again) as it is, not made to point up;
 *    the road's kind is the piece record's last word.
 */
int s2_edge(const int a[3], const int b[3], int px, int pz)
{
    return (a[0] - b[0]) * (pz - a[2]) + (b[2] - a[2]) * (px - a[0]);
}

int s2_world_ground(int only_whether, int x, int y, int *height, int normal[3], int *kind)
{
    static const int cell[9][2] = { {0,0}, {1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {-1,-1}, {1,-1}, {-1,1} };
    if (getenv("OS_S2FLAT")) { *height = 0; normal[0] = 0; normal[1] = 16384; normal[2] = 0; *kind = atoi(getenv("OS_S2FLAT")); return 1; }   /* a test: a level world of one road kind */
    if (!g_scene) return 0;
    under_index();
    const int cx = (x + 0x100000) >> 13, cy = (y + 0x100000) >> 13;
    for (int ci = 0; ci < 9; ci++) {
        const int kx = cx + cell[ci][0], ky = cy + cell[ci][1];
        if (kx < 0 || kx > 255 || ky < 0 || ky > 255) continue;
        for (int at = under_first[ky * 256 + kx]; at < under_first[ky * 256 + kx + 1]; at++) {
            const int o = under_obj[at];
            const scene_object *so = &g_scene->obj[o];
            const mesh *mm = so->m;
            const int ox = (int)so->x, oh = (int)so->z, oz = (int)so->y;
            const int dx = x - ox, dz = y - oz;
            const int bx = dx - (int)mm->bound_cx, bz = dz - (int)mm->bound_cz, br = (int)mm->bound_r;
            if (bz * bz + bx * bx > br * br) continue;
            /* the sums in double, as the original's (0x28db7, 0x10388: the FPU at 53 bits, only the
               sine and the cosine kept as floats): in float the height is now and then one unit off */
            const float turn = (float)((double)so->t * 0.0009765625 * (double)3.14159274f);
            const double c = (float)cos((double)turn), sn = (float)sin((double)turn);
            int px = (int)((double)dz * sn + (double)dx * c) + ox;
            int pz = (int)((double)dz * c - (double)dx * sn) + oz;
            for (int tries = 0; tries < 5; tries++, px += 4, pz += 4)
                for (int k = 0; k < mm->ncoll; k++) {
                    const int f = mm->coll[k];
                    if (f < 0) continue;
                    const int nc = mm->ncorner[f];
                    int v[4][3], lo[2], hi[2], which = 0;
                    if (nc != 3 && nc != 4) continue;
                    for (int j = 0; j < nc; j++) {
                        const vec3 *p = &mm->vert[mm->idx[f][j]];
                        v[j][0] = (int)p->x + ox; v[j][1] = (int)p->y + oh; v[j][2] = (int)p->z + oz;
                        if (!j || v[j][0] < lo[0]) lo[0] = v[j][0];
                        if (!j || v[j][0] > hi[0]) hi[0] = v[j][0];
                        if (!j || v[j][2] < lo[1]) lo[1] = v[j][2];
                        if (!j || v[j][2] > hi[1]) hi[1] = v[j][2];
                    }
                    if (px > hi[0] || px < lo[0] || pz > hi[1] || pz < lo[1]) continue;
                    if (s2_edge(v[0], v[1], px, pz) >= 0 && s2_edge(v[1], v[2], px, pz) >= 0 && s2_edge(v[2], v[0], px, pz) >= 0) which = 1;
                    else if (nc == 4 && s2_edge(v[0], v[2], px, pz) >= 0 && s2_edge(v[2], v[3], px, pz) >= 0 &&
                             s2_edge(v[3], v[0], px, pz) >= 0) which = 2;
                    if (!which) continue;
                    /* asked only WHETHER there is ground (0x28ce6(1) -> 0x4c474: the wall test's
                       question about each corner of the car): any face that holds the point will
                       do, one standing on edge too -- no plane is made */
                    if (only_whether) { *kind = so->kind; g_under_obj = o; return 1; }
                    const int *p1 = v[which], *p2 = v[which + 1];
                    const int ax = v[0][0] - p1[0], ay = v[0][1] - p1[1], az = v[0][2] - p1[2];
                    const int qx = v[0][0] - p2[0], qy = v[0][1] - p2[1], qz = v[0][2] - p2[2];
                    const int nz = ax * qy - ay * qx, ny = qx * az - ax * qz, nx = ay * qz - az * qy;
                    if (ny == 0) continue;
                    *height = -((px - p1[0]) * nx + (pz - p1[2]) * nz) / ny + p1[1];
                    {
                        const double cb = (float)cos(-(double)turn), sb = (float)sin(-(double)turn);
                        normal[0] = (int)((double)nz * sb + (double)nx * cb);
                        normal[1] = ny;
                        normal[2] = (int)((double)nz * cb - (double)nx * sb);
                    }
                    *kind = so->kind;
                    g_under_obj = o;
                    return 1;
                }
        }
    }
    return 0;
}

/* for SCREAMER 2's routines (the hook for 0x2a371): the record of the road-centre point or
   wall segment nearest a place, as the track's file has it */
/*
 * SCREAMER 2'S NEAREST ROAD POINT / WALL (0x2a371), as the game looks: only in the nine grid
 * cells round the point -- the rows from the one before to the one after, in each the
 * columns likewise, each cell's list in stored order -- by the squares of whole numbers,
 * the first of equals; none there = none.
 */
int s2_world_nearest(int walls, int x, int y, float rec[7])
{
    if (!g_scene) return 0;
    const int cx = (x + 0x100000) >> 13, cy = (y + 0x100000) >> 13;
    int least = 0x7ffffff8, found = -1;
    for (int row = cy - 1; row <= cy + 1; row++)
        for (int col = cx - 1; col <= cx + 1; col++) {
            if (row < 0 || row > 255 || col < 0 || col > 255) continue;
            const int cell = row * 256 + col;
            if (walls) {
                for (int i = 0; i < g_scene->nwall; i++) {
                    const scene_wall *w = &g_scene->wall[i];
                    if (w->cell != cell) continue;
                    const int d = ((int)w->x - x) * ((int)w->x - x) + ((int)w->y - y) * ((int)w->y - y);
                    if (d < least) { least = d; found = i; }
                }
            } else {
                for (int i = 0; i < g_scene->ndir; i++) {
                    const scene_dir *w = &g_scene->dir[i];
                    if (w->cell != cell) continue;
                    const int d = ((int)w->x - x) * ((int)w->x - x) + ((int)w->y - y) * ((int)w->y - y);
                    if (d < least) { least = d; found = i; }
                }
            }
        }
    if (found < 0) return 0;
    if (walls) {
        const scene_wall *w = &g_scene->wall[found];
        rec[0] = w->angle; rec[1] = w->x; rec[2] = w->y; rec[3] = w->x1; rec[4] = w->y1; rec[5] = w->x2; rec[6] = w->y2;
    } else {
        const scene_dir *d = &g_scene->dir[found];
        rec[0] = d->angle; rec[1] = d->x; rec[2] = d->y;
    }
    return 1;
}
