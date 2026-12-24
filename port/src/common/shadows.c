/*
 * shadows.c - a car's shadow as an object of the scene.
 */

#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/series/shadow.h"
#include "common/shadows.h"
#include "common/view.h"

int place_scene_shadow(scene_object *placed, const scene_object *so, const camera *cam)
{
    int anchor[2];
    if (!series_shadow_anchor(anchor, (int)so->x, (int)so->y, (int)cam->x, (int)cam->y)) return 0;
    *placed = *so;
    placed->x = (float)anchor[0];
    placed->y = (float)anchor[1];
    placed->z -= 6.f;
    return 1;
}

mesh g_shadow_mesh;
int  g_shadow_ok;

scene_object *shadow_new(const scene_object *owner)
{
    if (!g_shadow_ok || g_ncar >= MAX_CARS || getenv("OS_NOSHADOWS")) return NULL;
    scene_object *s = &g_car[g_ncar++];
    memset(s, 0, sizeof *s);
    s->m = &g_shadow_mesh;
    s->radius = 1200.0f;
    s->phase = -1;
    s->zbias = 1.01f;
    s->shadow_owner = owner;
    return s;
}

void shadow_follow(scene_object *s, const scene_object *car)
{
    if (!s || !car) return;
    s->x = car->x; s->y = car->y; s->z = car->z + 4.0f;
    s->yaw = car->yaw; s->pitch = car->pitch; s->roll = car->roll;
}
