/*
 * s1_draw.c - Screamer's walk through the scene, and the cars' models.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer2/s2_draw.h"
#include "screamerrally/sr_draw_order.h"

void s1_draw_legacy_scene(const camera *cam)
{
    const uint8_t *seen = s2_seen_cells(cam);
    const uint64_t range = (uint64_t)((double)(g_far_z + 8192.0f) * (double)(g_far_z + 8192.0f)) >> 3;
    /* the pieces' places and sizes side by side (they do not move: made once a scene), so that the
       two thousand far ones are passed over without reading their records -- draw_object's own
       test of the distance, a little wider (it decides the borderline ones itself) */
    static const scene *near_of;
    static float (*near_at)[4];
    if (near_of != g_scene) {
        near_of = g_scene;
        near_at = malloc(sizeof *near_at * (size_t)(g_scene->count + 1));
        for (int o = 0; near_at && o < g_scene->count; o++) {
            const scene_object *so = &g_scene->obj[o];
            near_at[o][0] = so->x; near_at[o][1] = so->y; near_at[o][2] = so->z; near_at[o][3] = so->radius;
        }
    }
    /* pass 0: everything solid; pass 1: the see-through materials on top */
    for (int pass = 0; pass < 2; pass++) {
        for (int o = 0; o < g_scene->count; o++) {
            if (seen) {
                const scene_object *so = &g_scene->obj[o];
                if (!seen[so->cell & 0xffff] || sr_scene_distance((int)so->x - (int)cam->x, (int)so->y - (int)cam->y,
                                                                     (int)so->z - (int)cam->z) >= range) continue;
            }
            if (near_at) {
                const float dx = near_at[o][0] - cam->x, dy = near_at[o][1] - cam->y, dz = near_at[o][2] - cam->z;
                const float lim = g_drawdist + near_at[o][3];
                if (dx * dx + dy * dy + dz * dz > lim * lim * 1.001f) continue;
            }
            const scene_object *so = &g_scene->obj[o];
            g_ground_now = (so->layer == 0);
            if (so->m && layer_wanted(so)) draw_object(so, o, pass, cam);
            g_ground_now = 0;
        }
        for (int k = 0; k < g_ncar; k++)
            if (&g_car[k] != g_hide && (!g_hide || g_car[k].shadow_owner != g_hide))
                draw_object(&g_car[k], g_scene->count + k, pass, cam);
    }
}
mesh s1_car_mesh[7];
int  s1_car_mesh_ok[7];

/*
 * Stand a car on the track: the height and tilt that put its four wheels on
 * the surface, using the port's own surface lookup.  NOT what runs in a
 * race -- that is s1_player_contact() and the opponents' one-point rule, both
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
int s1_car_ground(const mesh *mm, float x, float y, float ref, float yaw,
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

/* load the seven car models; who drives which is decided later */
void s1_cars_load(const char *gfxdir)
{
    g_ncar = 0;
    for (int k = 0; k < 7; k++) {
        char file[600];
        snprintf(file, sizeof file, "%s/AUTO%02d.3DX", gfxdir, k);
        s1_car_mesh_ok[k] = (mesh_load_versioned(&s1_car_mesh[k], file) == 0);
    }
    char sfile[600];
    snprintf(sfile, sizeof sfile, "%s/SHADOW.3DX", gfxdir);
    g_shadow_ok = (mesh_load_versioned(&g_shadow_mesh, sfile) == 0);
}
