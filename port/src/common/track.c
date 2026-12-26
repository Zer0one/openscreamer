/*
 * track.c - what is under a point of the track.  The drivable ground, its height and slope, the
 * walls.
 */

#include "common/maths.h"
#include <stdint.h>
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
#include "engine/state.h"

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
 *     and triangles alike (the sloping kerb is track too), each from the side
 *     it faces and no other: the point must be in the box round its corners
 *     and on the right side of every edge.
 *
 * want_height == 0 is "am I on the track at all" (0x1c09c): any face will do.
 * Otherwise (0x1bfc4) the face must not be vertical, and the height is the
 * face's plane through one of its corners, worked out with the face's stored
 * normal:  corner height - (dx * Nx + dz * Nz) / Ny.
 *
 * All of it is in whole numbers: the point, its place in the piece's frame
 * (cut towards nothing), the products and the height.  The piece's heading is
 * the one stored with it, in 2048 parts of a turn.
 */
int g_under_obj;        /* the piece found */
static int g_under_n[3];       /* its face's normal in world axes (x, y, up), as stored: not unit, either sign */

/* the drivable pieces of each cell, in stored order, found once (the search used to go
   through every piece of the track nine times) */
int   under_first[256 * 256 + 1];
int  *under_obj;
static float *under_cos, *under_sin;
void under_index(void)
{
    static const scene *known;
    if (known == g_scene) return;
    known = g_scene;
    under_obj = malloc(sizeof(int) * (size_t)(g_scene->count + 1));
    under_cos = malloc(sizeof(float) * (size_t)(g_scene->count + 1));
    under_sin = malloc(sizeof(float) * (size_t)(g_scene->count + 1));
    memset(under_first, 0, sizeof under_first);
    for (int pass = 0; pass < 2; pass++) {
        for (int o = 0; o < g_scene->count; o++) {
            const scene_object *so = &g_scene->obj[o];
            if (so->layer != 0 || !so->m) continue;
            /* the cell whose list the piece is IN, as the games walk them (0x11c00; 0x28ce6 in SCREAMER 2) */
            if (!pass) under_first[so->cell + 1]++;
            else under_obj[under_first[so->cell]++] = o;
        }
        if (!pass) for (int k = 0; k < 256 * 256; k++) under_first[k + 1] += under_first[k];
        else { for (int k = 256 * 256; k > 0; k--) under_first[k] = under_first[k - 1]; under_first[0] = 0; }
    }
    for (int o = 0; o < g_scene->count; o++) {
        const float turn = (float)((double)(float)g_scene->obj[o].t * 0.0009765625 * (double)3.1415927f);
        under_cos[o] = cosf(turn); under_sin[o] = sinf(turn);
    }
}

/* 0x1c12c, 0x1c37a: is the point over this face?  (products as the processor keeps them, 32 bits) */
static int32_t by32(int a, int b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

static int face_over(const mesh *mm, int f, int x, int z)
{
    const int nc = mm->ncorner[f];
    int px[4], pz[4], low[2], high[2];
    for (int k = 0; k < nc; k++) {
        const int vi = mm->idx[f][k];
        if (vi < 0) return 0;
        px[k] = (int)mm->vert[vi].x; pz[k] = (int)mm->vert[vi].z;
        if (!k || px[k] < low[0]) low[0] = px[k];
        if (!k || px[k] > high[0]) high[0] = px[k];
        if (!k || pz[k] < low[1]) low[1] = pz[k];
        if (!k || pz[k] > high[1]) high[1] = pz[k];
    }
    if (x < low[0] || x > high[0] || z < low[1] || z > high[1]) return 0;
    for (int k = 0; k < nc; k++) {
        const int n = (k + 1) % nc;
        if ((int32_t)((uint32_t)by32(px[k] - px[n], z - pz[k]) + (uint32_t)by32(pz[n] - pz[k], x - px[k])) < 0) return 0;
    }
    return 1;
}

int track_under(float x, float y, int want_height, float *out)
{
    static const int cell[9][2] = { {0,0}, {1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {-1,-1}, {1,-1}, {-1,1} };
    if (!g_scene) return 0;
    under_index();
    const int px = (int)x, py = (int)y, cx = (px + 0x100000) >> 13, cy = (py + 0x100000) >> 13;
    for (int ci = 0; ci < 9; ci++) {
        const int kx = cx + cell[ci][0], ky = cy + cell[ci][1];
        if (kx < 0 || kx > 255 || ky < 0 || ky > 255) continue;
        for (int at = under_first[ky * 256 + kx]; at < under_first[ky * 256 + kx + 1]; at++) {
            const int o = under_obj[at];
            const scene_object *so = &g_scene->obj[o];
            const mesh *mm = so->m;
            const int dx = px - (int)so->x, dy = py - (int)so->y, r = (int)mm->bound_r;
            const int bx = dx - (int)mm->bound_cx, by = dy - (int)mm->bound_cz;
            if ((int64_t)bx * bx + (int64_t)by * by > (int64_t)r * r) continue;
            const double c = under_cos[o], sn = under_sin[o];
            int lx = (int)(dx * c + dy * sn), lz = (int)(dy * c - dx * sn);        /* into the piece's frame */
            for (int tries = 0; tries < 3; tries++, lx += 10, lz += 10)
                for (int k = 0; k < mm->ncoll; k++) {
                    const int f = mm->coll[k];
                    if (f < 0 || !face_over(mm, f, lx, lz)) continue;
                    if (!want_height) { g_under_obj = o; return 1; }
                    const int nx = (int)lroundf(mm->normal[f].x * 16384.0f);
                    const int ny = (int)lroundf(mm->normal[f].y * 16384.0f);
                    const int nz = (int)lroundf(mm->normal[f].z * 16384.0f);
                    if (ny == 0) continue;
                    const vec3 *v0 = &mm->vert[mm->idx[f][0]];
                    const int32_t fall = (int32_t)((uint32_t)by32(lx - (int)v0->x, nx) + (uint32_t)by32(lz - (int)v0->z, nz));
                    g_under_obj = o;
                    *out = (float)((int)so->z + (int)v0->y + -fall / ny);
                    g_under_n[0] = (int)(nx * c - nz * sn);
                    g_under_n[1] = (int)(nz * c + nx * sn);
                    g_under_n[2] = ny;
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
 * thing's own frame (whole numbers again) and each of its two level parts,
 * x pi / 46080 of the normal's 16384 units, is an angle (1.117 x the slope).
 *
 * pitch and roll are the game's own: an actor's first and third angles.
 */
void slope_tilt(float yaw, float *pitch, float *roll)
{
    const float turn = (float)((double)yaw - (double)1.5707964f);
    const double c = cosf(turn), sn = sinf(turn);
    const int along = (int)(g_under_n[0] * c + g_under_n[1] * sn), across = (int)(g_under_n[1] * c - g_under_n[0] * sn);
    *pitch = (float)(along * (double)3.1415927f / 46080.0);
    *roll  = (float)(across * (double)3.1415927f / 46080.0);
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

/* THE TRACK'S STATE (engine/state.h): what the last questions about the ground found. */
void track_state_list(os_state *io)
{
    os_state_var(io, g_pick_mat); os_state_var(io, g_pick_obj);
    os_state_var(io, g_under_obj); os_state_var(io, g_under_n);
}

/*
 * Stand a car on the track: the height and tilt that put its four wheels on
 * the surface, using the port's own surface lookup.  NOT what runs in a
 * race -- that is s1_player_wheels() and the opponents' one-point rule, both
 * the game's.  This only sets the player's car down before the first step
 * (race set-up, BACKSPACE) and is the independent measure OS_TILTCHECK
 * compares the opponents' tilt with.
 *
 * `yaw` is the car's heading (forward = (sin yaw, -cos yaw)); `ref` is roughly
 * where the car is now, and each wheel takes the surface CLOSEST to that
 * height.  (An earlier version took "the highest surface not above the car":
 * on track 2's steep, banked start a car that had been shoved a little way
 * into the slope then found nothing above it and stayed stuck inside the
 * road -- Danik.)  Returns 0 if no wheel found a surface.
 */
int car_ground(const mesh *mm, float x, float y, float ref, float yaw,
                      float *z, float *pitch, float *roll)
{
    float fx = sinf(yaw), fy = -cosf(yaw);          /* forward */
    float rx = -cosf(yaw), ry = -sinf(yaw);         /* right */
    float af = mm->axle_front, ar = mm->axle_rear, tr = 226.0f;
    /* front-left, front-right, rear-left, rear-right */
    const float wx[4] = { -tr, tr, -tr, tr }, wz[4] = { af, af, -ar, -ar };
    float h[4];
    int hits = 0;
    for (int k = 0; k < 4; k++) {
        h[k] = ref;
        if (surface_pick(x + rx * wx[k] + fx * wz[k], y + ry * wx[k] + fy * wz[k],
                         ref, 0, &h[k]) && fabsf(h[k] - ref) < 700.0f)
            hits++;
        else
            h[k] = ref;
    }
    if (!hits) return 0;
    /* a wheel that found nothing takes the height of the others */
    float sum = 0.0f;
    int n = 0;
    for (int k = 0; k < 4; k++) if (h[k] != ref || hits == 4) { sum += h[k]; n++; }
    float avg = n ? sum / (float)n : ref;
    for (int k = 0; k < 4; k++) if (h[k] == ref && hits < 4) h[k] = avg;
    *z     = 0.25f * (h[0] + h[1] + h[2] + h[3]);
    *pitch = atan2f(0.5f * (h[0] + h[1]) - 0.5f * (h[2] + h[3]), af + ar);
    *roll  = atan2f(0.5f * (h[1] + h[3]) - 0.5f * (h[0] + h[2]), 2.0f * tr);
    return 1;
}

/* the first numbers of TRACK_DATA in MAPnDAT.DTR: the depth, the background's rgb and palette
   entry, asmoke's rgb, a2smoke's rgb */
int track_data_read(const char *file, int v[11])
{
    FILE *f = fopen(file, "r");
    char line[256];
    int in = 0, n = 0;
    if (!f) return 0;
    while (n < 11 && fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, "TRACK_DATA", 10)) in = 1; continue; }
        if (*p == '*') continue;
        while (n < 11 && (p = strchr(p, 'd')) != NULL) { v[n++] = atoi(p + 1); p++; }
    }
    fclose(f);
    return n == 11;
}
