/*
 * path.c - the road's centre line, for the cameras and the robot driver.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/port.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/track.h"
#include "common/view.h"

/* ------------------------------------------------------------ camera path */

/*
 * The path the camera drives along: MAPnOPP.SPL, the line the computer
 * opponents follow.
 *
 * THE .SPL FILES ARE CUBIC BEZIER CURVES.  Each 56-byte node is a point, the
 * index of the next node, and two handles:
 *
 *     +0x04  x, y, z      the point
 *     +0x10  next         index of the next node (the chain closes on node 0)
 *     +0x14  x, y         handle on the way IN to this point
 *     +0x20  x, y         handle on the way OUT of it
 *
 * and the piece of curve from node A to node B = A.next is the Bezier
 * (A.point, A.out, B.in, B.point).  Checked against the road itself: sampled
 * that way, 200 of 200 points of track 1's opponent line lie on a road tile.
 * With the handles swapped it is 140, and joining the points with straight
 * lines 157 -- the old port did roughly that, which is why its camera wandered
 * onto the grass in the bends.
 *
 * The curve is then resampled at an even PATH_STEP, so one sample is one
 * fixed distance.  The height is not in the spline; path_drape() takes it from
 * the surface of the track.
 */
#define PATH_STEP 400.0f
#define SPL_MAX_NODES 4096

int path_build(path *r, const char *file)
{
    FILE *f = fopen(file, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", file); return -1; }
    static int32_t node[SPL_MAX_NODES][14];
    int32_t hdr[2];
    if (fread(hdr, 4, 2, f) != 2 || hdr[0] < 2 || hdr[0] > SPL_MAX_NODES ||
        fread(node, 56, (size_t)hdr[0], f) != (size_t)hdr[0]) {
        fclose(f);
        fprintf(stderr, "bad spline %s\n", file);
        return -1;
    }
    fclose(f);
    int n = hdr[0];

    /* walk the chain finely, dropping a sample every PATH_STEP of distance */
    r->count = 0;
    float carry = 0.0f, px = 0.0f, py = 0.0f;
    int have = 0, k = 0;
    for (int seg = 0; seg < n; seg++) {
        const int32_t *a = node[k];
        int nx = a[4];
        if (nx < 0 || nx >= n) break;
        const int32_t *b = node[nx];
        float P0[2] = { (float)a[1], (float)a[2] }, C1[2] = { (float)a[8], (float)a[9] };
        float C2[2] = { (float)b[5], (float)b[6] }, P1[2] = { (float)b[1], (float)b[2] };
        for (int j = 0; j < 512; j++) {
            float t = (float)j / 512.0f, m = 1.0f - t;
            float x = m*m*m*P0[0] + 3*m*m*t*C1[0] + 3*m*t*t*C2[0] + t*t*t*P1[0];
            float y = m*m*m*P0[1] + 3*m*m*t*C1[1] + 3*m*t*t*C2[1] + t*t*t*P1[1];
            if (have) carry += sqrtf((x - px) * (x - px) + (y - py) * (y - py));
            if ((!have || carry >= PATH_STEP) && r->count < MAX_SAMPLES) {
                r->p[r->count][0] = x;
                r->p[r->count][1] = y;
                r->p[r->count][2] = 0.0f;
                r->count++;
                carry = 0.0f;
            }
            px = x; py = y; have = 1;
        }
        k = nx;
        if (k == 0) break;
    }
    return r->count >= 8 ? 0 : -1;
}

/*
 * SCREAMER 2's ride: along the middle of the road.  Its MAPnOPP.SPL is one line
 * for all the cars, the same curve as Screamer's (0x1099a, 0x4a831: a quadratic
 * B-spline over the handles) -- but the cars there steer for themselves and the
 * line is only what they aim at: it runs up to two road-widths wide of the road
 * in places.  So the ride is laid over the MMP's road-centre points instead,
 * taken in order: from the one nearest the grid, always the nearest not yet
 * used that lies ahead, then smoothed and set out at the even PATH_STEP.
 */
void path_from_road(path *r, const scene *sc)
{
    static float px[SCENE_MAX_WALL + 1], py[SCENE_MAX_WALL + 1];
    static unsigned char used[SCENE_MAX_WALL];
    int n = 0, at = 0;
    if (sc->ndir < 16 || r->count < 8) return;
    float best = 1e30f, dx = r->p[4][0] - r->p[0][0], dy = r->p[4][1] - r->p[0][1];
    for (int i = 0; i < sc->ndir; i++) {
        float d = (sc->dir[i].x - r->p[0][0]) * (sc->dir[i].x - r->p[0][0]) + (sc->dir[i].y - r->p[0][1]) * (sc->dir[i].y - r->p[0][1]);
        used[i] = 0;
        if (d < best) { best = d; at = i; }
    }
    for (;;) {
        px[n] = sc->dir[at].x; py[n] = sc->dir[at].y; n++;
        used[at] = 1;
        int next = -1;
        best = 6000.0f * 6000.0f;                       /* further than that is not the next point: the lap is closed */
        for (int i = 0; i < sc->ndir; i++) {
            if (used[i]) continue;
            float ex = sc->dir[i].x - px[n - 1], ey = sc->dir[i].y - py[n - 1], d = ex * ex + ey * ey;
            if (d < best && ex * dx + ey * dy > 0.0f) { best = d; next = i; }
        }
        if (next < 0) break;
        dx = sc->dir[next].x - px[n - 1]; dy = sc->dir[next].y - py[n - 1];
        at = next;
    }
    if (n < sc->ndir * 3 / 4) {                         /* not one loop: keep the cars' line */
        fprintf(stderr, "ride: the road's centre points do not make one lap (%d of %d): along the cars' line\n", n, sc->ndir);
        return;
    }
    for (int pass = 0; pass < 4; pass++) {              /* the points are whole numbers on a grid: round the corners off */
        float fx = px[0], fy = py[0], lx = px[n - 1], ly = py[n - 1];
        for (int k = 0; k < n; k++) {
            float cx = px[k], cy = py[k];
            float nx = k + 1 < n ? px[k + 1] : fx, ny = k + 1 < n ? py[k + 1] : fy;
            px[k] = 0.25f * lx + 0.5f * cx + 0.25f * nx; py[k] = 0.25f * ly + 0.5f * cy + 0.25f * ny;
            lx = cx; ly = cy;
        }
    }
    px[n] = px[0]; py[n] = py[0];
    r->count = 0;
    float carry = PATH_STEP;
    for (int k = 0; k < n; k++) {
        float sx = px[k + 1] - px[k], sy = py[k + 1] - py[k], len = sqrtf(sx * sx + sy * sy);
        for (float d = PATH_STEP - carry; d < len && r->count < MAX_SAMPLES; d += PATH_STEP) {
            r->p[r->count][0] = px[k] + sx * d / len;
            r->p[r->count][1] = py[k] + sy * d / len;
            r->p[r->count][2] = 0.0f;
            r->count++;
            carry = 0.0f;
        }
        carry = fmodf(carry + len, PATH_STEP);
    }
}

/* lay the camera path onto the track's own surface */
void path_drape(path *r)
{
    float ref = 0.0f;
    int hits = 0;
    /* start from the height of the piece nearest the first sample */
    if (g_scene) {
        float best = 1e30f;
        for (int o = 0; o < g_scene->count; o++) {
            const scene_object *so = &g_scene->obj[o];
            if (!so->m || so->layer != 0) continue;
            float dx = so->x - r->p[0][0], dy = so->y - r->p[0][1];
            if (dx*dx + dy*dy < best) { best = dx*dx + dy*dy; ref = so->z; }
        }
    }
    for (int i = 0; i < r->count; i++) {
        float z;
        if (surface_z(r->p[i][0], r->p[i][1], ref, &z)) { ref = z; hits++; }
        else if (getenv("OS_PATHLOG")) printf("path: sample %d (%.0f, %.0f) is over no track surface\n", i, r->p[i][0], r->p[i][1]);
        r->p[i][2] = ref;
    }
    /* the tiles meet at an angle where a slope starts; round that off so the
       camera does not jerk (the ROAD is not smoothed, only the camera) */
    for (int pass = 0; pass < 3; pass++) {
        float prev = r->p[r->count - 1][2], first = r->p[0][2];
        for (int k = 0; k < r->count; k++) {
            float cur = r->p[k][2];
            float next = (k + 1 < r->count) ? r->p[k + 1][2] : first;
            r->p[k][2] = 0.25f * prev + 0.5f * cur + 0.25f * next;
            prev = cur;
        }
    }
    printf("camera path: %d samples, %d of them over a track surface\n",
           r->count, hits);
}

/* the camera's place on the path at parameter t (in samples) */
void path_at(const path *r, float t, float cam_height, camera *cam)
{
    int i0 = ((int)floorf(t) % r->count + r->count) % r->count;
    int i1 = (i0 + 1) % r->count;
    int i2 = (i0 + 3) % r->count;
    float f = t - floorf(t);
    cam->x = r->p[i0][0] + (r->p[i1][0] - r->p[i0][0]) * f;
    cam->y = r->p[i0][1] + (r->p[i1][1] - r->p[i0][1]) * f;
    cam->z = r->p[i0][2] + (r->p[i1][2] - r->p[i0][2]) * f + cam_height;
    cam->yaw = atan2f(r->p[i2][1] - r->p[i0][1], r->p[i2][0] - r->p[i0][0]);
}

/* the path sample nearest a point -- "where on the lap am I?" */
int path_nearest(const path *r, float x, float y)
{
    int bi = 0;
    float best = 1e30f;
    for (int i = 0; i < r->count; i++) {
        float dx = r->p[i][0] - x, dy = r->p[i][1] - y;
        float d = dx * dx + dy * dy;
        if (d < best) { best = d; bi = i; }
    }
    return bi;
}
