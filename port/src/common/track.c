/*
 * track.c - what is under a point of the track.  The drivable ground, its height and slope, the
 * walls.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/track.h"
#include "common/view.h"

/*
 * The height of the track surface under a world point.  Two ways to choose
 * when surfaces are stacked (a bridge over the road, the tunnel roof):
 *
 *   below == 0   the one whose height is closest to `ref` -- used to lay the
 *                camera path on the road it belongs to;
 *   below == 1   the HIGHEST one that is not above `ref` -- "what is under my
 *                feet", used for walking.
 *
 * Returns 0 if there is nothing there.
 */
int g_pick_mat;      /* material record of the surface last picked */
int g_pick_obj;      /* scene object that surface belongs to */


int surface_pick(float x, float y, float ref, int below, float *out)
{
    int found = 0;
    float best = 0.0f;
    if (!g_scene) return 0;
    for (int o = 0; o < g_scene->count; o++) {
        const scene_object *so = &g_scene->obj[o];
        const mesh *mm = so->m;
        if (!mm) continue;
        float dx = so->x - x, dy = so->y - y;
        if (dx*dx + dy*dy > so->radius * so->radius) continue;
        float c = cosf(so->yaw), sn = sinf(so->yaw);
        for (int fi = 0; fi < mm->nface; fi++) {
            if (fabsf(mm->normal[fi].y) < 0.5f) continue;   /* not a floor */
            int nc = mm->ncorner[fi];
            float p[4][3];
            int ok = 1;
            for (int k = 0; k < nc; k++) {
                int vi = mm->idx[fi][k];
                if (vi < 0) { ok = 0; break; }
                place(so, c, sn, &mm->vert[vi], p[k]);
            }
            if (!ok) continue;
            /* inside the polygon, seen from above? */
            int pos = 0, neg = 0;
            for (int k = 0; k < nc; k++) {
                const float *a = p[k], *b = p[(k + 1) % nc];
                float cr = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
                if (cr > 0) pos++; else if (cr < 0) neg++;
            }
            if (pos && neg) continue;
            /* height on the plane through the first three corners */
            float ux = p[1][0]-p[0][0], uy = p[1][1]-p[0][1], uz = p[1][2]-p[0][2];
            float vx = p[2][0]-p[0][0], vy = p[2][1]-p[0][1], vz = p[2][2]-p[0][2];
            float nx = uy*vz - uz*vy, ny = uz*vx - ux*vz, nz = ux*vy - uy*vx;
            if (fabsf(nz) < 1e-3f) continue;
            float z = p[0][2] - (nx * (x - p[0][0]) + ny * (y - p[0][1])) / nz;
            if (below) {
                if (z > ref) continue;
                if (!found || z > best) {
                    best = z; found = 1; g_pick_mat = mm->material[fi] / 16; g_pick_obj = o;
                }
            } else if (!found || fabsf(z - ref) < fabsf(best - ref)) {
                best = z; found = 1; g_pick_mat = mm->material[fi] / 16; g_pick_obj = o;
            }
        }
    }
    if (found) *out = best;
    return found;
}

int surface_z(float x, float y, float ref, float *out)
{
    return surface_pick(x, y, ref, 0, out);
}

/*
 * WHAT AM I LOOKING AT?  The renderer records which piece owns every pixel,
 * so this is exact: the piece under the centre of the screen.
 */
void describe_under_crosshair(void)
{
    /* OS_INSPECT=x,y looks at that pixel of the picture instead of its middle */
    int px = FB_W / 2, py = (int)g_cy;
    if (getenv("OS_INSPECT") && sscanf(getenv("OS_INSPECT"), "%d,%d", &px, &py) == 2) {
        if (px < 0) px = 0;
        if (px >= FB_W) px = FB_W - 1;
        if (py < 0) py = 0;
        if (py >= FB_H) py = FB_H - 1;
    } else { px = FB_W / 2; py = (int)g_cy; }
    int id = zb[py * FB_W + px] > 0.0f ? idb[py * FB_W + px] : -1;          /* (no depth: nobody's, whatever idb says) */
    if (id < 0 || !g_scene) {
        printf("nothing under the crosshair (sky)\n");
        fflush(stdout);
        return;
    }
    const scene_object *so = (id < g_scene->count) ? &g_scene->obj[id]
                                                   : &g_car[id - g_scene->count];
    const mesh *mm = so->m;
    if (id >= g_scene->count)
        printf("\n(this is car model AUTO%02d)", so->v);
    printf("\n--- under the crosshair ---\n"
           "mesh V%d   record run %d   pos (%.0f, %.0f)   height %.0f   "
           "heading %d/2048 (%.0f deg)   %d faces\n",
           so->v, so->layer, so->x, so->y, so->z, so->t,
           so->t * 360.0f / 2048.0f, mm->nface);
    int seen[MAT_MAX] = { 0 };
    for (int f = 0; f < mm->nface; f++) {
        int mi = mm->material[f] / 16;
        if (mi < 0 || mi >= MAT_MAX || seen[mi]) continue;
        seen[mi] = 1;
        printf("  material %d: routine %d (%s), rectangle %dx%d texels\n",
               mi, g_mat[mi].type,
               g_mat[mi].type == 16 ? "solid" :
               g_mat[mi].type == 64 ? "cut-out" :
               material_blends(g_mat[mi].type) ? "see-through" : "other",
               g_mat[mi].su, g_mat[mi].sv);
    }
    fflush(stdout);
}

/*
 * How far the road reaches to the left and to the right of a point on it.
 *
 * The road is a chain of pieces exactly one road wide (seen from above, the
 * record-run-0 tiles of track 1 are a single file of them all the way round),
 * and each is turned to follow the road.  So the road's edges at a point are
 * simply the edges of the PIECE under it, measured across the direction of
 * travel -- no material numbers, no guessing where tarmac ends.  Only the
 * piece's corners near the road's own height count, so a barrier moulded
 * into the piece does not widen it.  `side` is the unit vector to the RIGHT.
 * Returns 0 if the point is not on a surface at all.
 */
/*
 * Is (x, y) over one of this piece's faces, seen from above?  EVERY face, as
 * the game does it (0x1c09c walks the block's whole face list, quads through
 * 0x1c12c and triangles through 0x1c37a).  An earlier version counted only
 * near-level "floor" faces; that left the sloping kerb at the road's edge out
 * of the track, so the drivable area ended a kerb's width short of the wall
 * line -- an invisible wall just inside the real one, and a car that reached
 * it was dragged to the wall line and held there (Danik, track 4).
 */
int piece_covers(const scene_object *so, float x, float y)
{
    const mesh *mm = so->m;
    float c = cosf(so->yaw), sn = sinf(so->yaw);
    for (int f = 0; f < mm->nface; f++) {
        int nc = mm->ncorner[f], pos = 0, neg = 0, ok = 1;
        float p[4][3];
        for (int k = 0; k < nc; k++) {
            int vi = mm->idx[f][k];
            if (vi < 0) { ok = 0; break; }
            place(so, c, sn, &mm->vert[vi], p[k]);
        }
        if (!ok) continue;
        for (int k = 0; k < nc; k++) {
            const float *a = p[k], *b = p[(k + 1) % nc];
            float cr = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
            if (cr > 0) pos++; else if (cr < 0) neg++;
        }
        if (!(pos && neg)) return 1;
    }
    return 0;
}

/*
 * WHAT IS UNDER THIS POINT -- the game's own search (0x11c00 -> 0x11ccc ->
 * 0x1c09c / 0x1bfc4), in the game's own order, because it stops at the FIRST
 * answer:
 *
 *   - the nine grid cells round the point, in the order of the table at
 *     0x1cec: its own, +x, -x, +z, -z, then the four corners;
 *   - in a cell, the pieces of RECORD RUN 0 in the order they are stored
 *     (run 0 is everything you can drive on, run 1 everything else);
 *   - a piece is looked at only if the point is inside its first block's
 *     bounding circle (the circle's centre is NOT turned with the piece --
 *     the game's own shortcut);
 *   - the point is turned into the piece's frame and tried three times: as
 *     it is, then 10 and 20 units along both axes, so a seam between pieces
 *     does not count as a gap;
 *   - the faces of the piece's first block in the order of ITS list, quads
 *     and triangles alike (the sloping kerb is track too).
 *
 * want_height == 0 is "am I on the track at all" (0x1c09c): any face will do.
 * Otherwise (0x1bfc4) the face must not be vertical, and the height is the
 * face's plane through one of its corners, worked out in whole numbers with
 * the face's stored normal:  corner height - (dx * Nx + dz * Nz) / Ny.
 *
 * Until 2026-10-11 the port took, of every drivable face over the point, the
 * one nearest the car's present height.  The game does no such thing.
 */
int g_under_obj;        /* the piece found */
/* a point that falls between two faces is tried again a little further on: three times,
   10 apart, in Screamer (0x11ccc); five times, 4 apart, in Screamer 2 (0x28db7) */
static int   g_under_tries = 3;
static float g_under_step = 10.0f;
static float g_under_n[3];     /* its face's normal in world axes (x, y, up), as stored: not unit, either sign */

/* the drivable pieces of each cell, in stored order, found once (the search used to go
   through every piece of the track nine times) */
int   under_first[256 * 256 + 1];
int  *under_obj;
static float *under_cos, *under_sin;
void under_index(void)
{
    static const scene *known;
    int *const cell_first = under_first;
    int *cell_obj = under_obj;
    float *obj_cos = under_cos, *obj_sin = under_sin;
    if (known != g_scene) {
        known = g_scene;
        cell_obj = malloc(sizeof(int) * (size_t)(g_scene->count + 1));
        obj_cos = malloc(sizeof(float) * (size_t)(g_scene->count + 1));
        obj_sin = malloc(sizeof(float) * (size_t)(g_scene->count + 1));
        memset(under_first, 0, sizeof under_first);
        for (int pass = 0; pass < 2; pass++) {
            for (int o = 0; o < g_scene->count; o++) {
                const scene_object *so = &g_scene->obj[o];
                if (so->layer != 0 || !so->m) continue;
                int kx = ((int)so->x + 0x100000) >> 13, ky = ((int)so->y + 0x100000) >> 13;
                if (kx < 0 || kx > 255 || ky < 0 || ky > 255) continue;
                /* SCREAMER 2: the cell whose list the piece is IN, as the game walks them (0x28ce6) */
                if (os_game() == 2) { kx = so->cell & 255; ky = so->cell >> 8; }
                if (!pass) cell_first[ky * 256 + kx + 1]++;
                else cell_obj[cell_first[ky * 256 + kx]++] = o;
            }
            if (!pass) for (int k = 0; k < 256 * 256; k++) cell_first[k + 1] += cell_first[k];
            else { for (int k = 256 * 256; k > 0; k--) cell_first[k] = cell_first[k - 1]; cell_first[0] = 0; }
        }
        for (int o = 0; o < g_scene->count; o++) { obj_cos[o] = cosf(g_scene->obj[o].yaw); obj_sin[o] = sinf(g_scene->obj[o].yaw); }
    }
    under_obj = cell_obj; under_cos = obj_cos; under_sin = obj_sin;
}

int track_under(float x, float y, int want_height, float *out)
{
    static const int cell[9][2] = { {0,0}, {1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {-1,-1}, {1,-1}, {-1,1} };
    if (!g_scene) return 0;
    under_index();
    const int *const cell_first = under_first, *const cell_obj = under_obj;
    const float *const obj_cos = under_cos, *const obj_sin = under_sin;
    int cx = ((int)x + 0x100000) >> 13, cy = ((int)y + 0x100000) >> 13;
    for (int ci = 0; ci < 9; ci++) {
        int kx = cx + cell[ci][0], ky = cy + cell[ci][1];
        if (kx < 0 || kx > 255 || ky < 0 || ky > 255) continue;
        for (int at = cell_first[ky * 256 + kx]; at < cell_first[ky * 256 + kx + 1]; at++) {
            int o = cell_obj[at];
            const scene_object *so = &g_scene->obj[o];
            const mesh *mm = so->m;
            float dx = x - so->x, dy = y - so->y;
            float bx = dx - mm->bound_cx, by = dy - mm->bound_cz;
            if (bx * bx + by * by > mm->bound_r * mm->bound_r) continue;
            float c = obj_cos[o], sn = obj_sin[o];
            float lx = dx * c + dy * sn, lz = -dx * sn + dy * c;        /* into the piece's frame */
            for (int tries = 0; tries < g_under_tries; tries++, lx += g_under_step, lz += g_under_step)
                for (int k = 0; k < mm->ncoll; k++) {
                    int f = mm->coll[k];
                    if (f < 0) continue;
                    int nc = mm->ncorner[f], pos = 0, neg = 0, ok = 1;
                    for (int j = 0; j < nc; j++) {
                        int va = mm->idx[f][j], vb = mm->idx[f][(j + 1) % nc];
                        if (va < 0 || vb < 0) { ok = 0; break; }
                        const vec3 *a = &mm->vert[va], *b = &mm->vert[vb];
                        float cr = (b->x - a->x) * (lz - a->z) - (b->z - a->z) * (lx - a->x);
                        if (cr > 0) pos++; else if (cr < 0) neg++;
                    }
                    if (!ok || (pos && neg)) continue;
                    g_under_obj = o;
                    if (!want_height) return 1;
                    int nx = (int)lroundf(mm->normal[f].x * 16384.0f);
                    int ny = (int)lroundf(mm->normal[f].y * 16384.0f);
                    int nz = (int)lroundf(mm->normal[f].z * 16384.0f);
                    if (ny == 0) continue;
                    const vec3 *v0 = &mm->vert[mm->idx[f][0]];
                    int num = ((int)lx - (int)v0->x) * nx + ((int)lz - (int)v0->z) * nz;
                    *out = so->z + v0->y + (float)(-num / ny);
                    g_under_n[0] = (float)nx * c - (float)nz * sn;
                    g_under_n[1] = (float)nx * sn + (float)nz * c;
                    g_under_n[2] = (float)ny;
                    return 1;
                }
        }
    }
    return 0;
}

int on_track(float x, float y)
{
    if (!g_scene) return 1;
    return track_under(x, y, 0, NULL);
}

/*
 * The tilt that lays a thing heading `yaw` flat on the face track_under() has
 * just found -- how the game stands an opponent (0x1cb9c) and a prop
 * (0x15240, 0x20880) on a slope: the face's stored normal is turned into the
 * thing's own frame and each of its two level parts, x pi / 46080 of the
 * normal's 16384 units, is an angle (1.117 x the slope).
 *
 * The port's lean is + when the RIGHT side is higher.  (-fy, fx) is the left,
 * and a road rising to the right has its normal leaning left; with the sign
 * the other way round the opponents leaned AGAINST every banked bend, at
 * twice the banking (Danik's screenshot: on two wheels at 45 degrees).
 */
void slope_tilt(float yaw, float *pitch, float *roll)
{
    float nx = g_under_n[0], ny = g_under_n[1], nz = g_under_n[2];
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    if (nz < 0.0f) len = -len;
    if (len != 0.0f) { nx /= len; ny /= len; }
    float fx = sinf(yaw), fy = -cosf(yaw);
    *pitch = -1.117f * (nx * fx + ny * fy);
    *roll  = 1.117f * (nx * -fy + ny * fx);
}

/*
 * Which side of each wall is the track on?  +1 = the side its normal points
 * away from... measured, not assumed: the track files have walls authored
 * both ways round.  Take the side that has track 200 units from the wall's
 * middle; if that does not decide it, the side the road's centre line is on.
 */
float g_wall_in[SCENE_MAX_WALL];

void walls_prepare(void)
{
    int undecided = 0;
    for (int i = 0; g_scene && i < g_scene->nwall; i++) {
        const scene_wall *w = &g_scene->wall[i];
        float nx = cosf(w->angle), ny = -sinf(w->angle);
        int neg = on_track(w->x - nx * 200.0f, w->y - ny * 200.0f);
        int pos = on_track(w->x + nx * 200.0f, w->y + ny * 200.0f);
        if (neg != pos) { g_wall_in[i] = pos ? 1.0f : -1.0f; continue; }
        const scene_dir *d = nearest_dir(w->x, w->y);
        float side = d ? (d->x - w->x) * nx + (d->y - w->y) * ny : -1.0f;
        g_wall_in[i] = side > 0.0f ? 1.0f : -1.0f;
        undecided++;
    }
    if (g_scene)
        printf("walls: %d segments, inside found from the track surface for %d, "
               "from the centre line for %d\n", g_scene->nwall,
               g_scene->nwall - undecided, undecided);
}

/* the nearest wall segment / road-direction point (0x120c0, modes 1 and 0) */
const scene_wall *nearest_wall(float x, float y)
{
    const scene_wall *best = NULL;
    float bd = 1e30f;
    for (int i = 0; g_scene && i < g_scene->nwall; i++) {
        const scene_wall *w = &g_scene->wall[i];
        float d = (w->x - x) * (w->x - x) + (w->y - y) * (w->y - y);
        if (d < bd) { bd = d; best = w; }
    }
    return best;
}

const scene_dir *nearest_dir(float x, float y)
{
    const scene_dir *best = NULL;
    float bd = 1e30f;
    for (int i = 0; g_scene && i < g_scene->ndir; i++) {
        const scene_dir *w = &g_scene->dir[i];
        float d = (w->x - x) * (w->x - x) + (w->y - y) * (w->y - y);
        if (d < bd) { bd = d; best = w; }
    }
    return best;
}
