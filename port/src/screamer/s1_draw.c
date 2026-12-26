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
#include "common/draw_order.h"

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
                if (!seen[so->cell & 0xffff] || scene_distance((int)so->x - (int)cam->x, (int)so->y - (int)cam->y,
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
