/*
 * s1_draw_smoke.c - the smoke of Screamer's tyres and crashes.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/track.h"
#include "screamer/s1_draw_smoke.h"
#include "screamer/s1_race.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

/*
 * TYRE SMOKE (0x19818 starts a puff, 0x19970 moves them).
 *
 * A car has eight puffs (objects made from SMOKE.3DX, one upright rectangle
 * with a 6-frame see-through texture).  The tyres smoke while the wheels are
 * locked or the body is more than 0.23 rad off its heading (0x17d04), while
 * they spin off the line, and when a crash comes down (0x18518).  Every such
 * frame asks for smoke; at the first one after 0.05 s of them a puff starts at
 * each REAR wheel.  It plays its texture's frames once in 2/3 s (its record
 * +0x20 gains 1.5 x 65535 a second) and all that time it is carried along
 * with the car, turning with the body and tilted with the slope.
 *
 * Where it starts is not left to chance (0x198b7): along the axle and behind it
 * by (x & 7) and (z & 7) of the car's own whole-number place, times the low
 * six bits of the PC timer's count (0x107fd, 100 a second); the right wheel's
 * goes inwards or outwards by the count's bit 1.
 *
 * A puff always faces the screen: 0x118a4 sets bit 0x8000 of its object
 * record (+0x04) when it is made, and the engine turns such an object by its
 * own angles LESS the camera's (0x8abc7 -> 0x8b26c -> 0x4bca0).  Only the
 * player's car smokes: the opponents are given no smoke objects (0x142e8).
 */
#define PUFFS 8
typedef struct { int on, phase, x, z; scene_object *obj; } puff;
static puff  g_puff[PUFFS];
static float g_puff_time;                   /* +0x304 */
static int   g_timer_count;                 /* 0x107fd: hundredths of a second */
int   g_skidding;               /* the game's "skid sound on" flag (0x17d04, 0x18518) */
static mesh  g_smoke_mesh;
static int   g_smoke_ok;

void s1_smoke_init(const char *gfxdir)
{
    char file[600];
    snprintf(file, sizeof file, "%s/SMOKE.3DX", gfxdir);
    g_smoke_ok = (mesh_load_versioned(&g_smoke_mesh, file) == 0) && !getenv("OS_NOSMOKE");
    g_puff_time = 0.0f; g_timer_count = 0;
    for (int i = 0; i < PUFFS && g_smoke_ok && g_ncar < MAX_CARS; i++) {
        scene_object *o = &g_car[g_ncar++];
        memset(o, 0, sizeof *o);
        o->m = &g_smoke_mesh;
        o->sprite = 1;
        o->radius = 500.0f;
        o->z = -1.0e6f;
        g_puff[i].obj = o;
        g_puff[i].on = 0;
    }
}

void s1_smoke_puff(void)
{
    const s1_car_state *c = &g_pc;
    if (!g_smoke_ok || !g_pobj || !g_pobj->m) return;
    if (g_puff_time < 0.05) { g_puff_time += g_step; return; }
    g_puff_time = 0.0f;
    const int by = g_timer_count & 0x3f, half = (int)g_pobj->m->track_half;
    puff *q = g_puff;
    for (int side = 0; side < 2; side++) {
        while (q < g_puff + PUFFS && q->on) q++;
        if (q == g_puff + PUFFS || !q->obj) return;
        q->on = 1; q->phase = 0;
        q->x = (side ? -half : half) + (side && (g_timer_count & 2) ? -1 : 1) * ((int)c->x & 7) * by;
        q->z = (int)g_pobj->m->axle_rear + ((int)c->y & 7) * by;
    }
}

void s1_smoke_step(void)
{
    const s1_car_state *c = &g_pc;
    g_timer_count += g_step == 0.02f ? 2 : g_timer_count % 10 >= 6 ? 10 - g_timer_count % 10 : 3;     /* (thirtieths: 3, 3 and 4) */
    for (int i = 0; i < PUFFS; i++) {
        puff *q = &g_puff[i];
        if (!q->obj) continue;
        if (!q->on) { q->obj->z = -1.0e6f; continue; }
        int at[3];
        s1_drive_body_place(c, q->x, q->z, at);
        q->obj->x = (float)((int)c->x + at[0]);
        q->obj->z = (float)((int)c->z + at[1]);
        q->obj->y = (float)((int)c->y + at[2]);
        q->phase = (int)((double)(float)(g_step * 1.5) * 65535.0f + q->phase);       /* 0x118e8 */
        q->obj->phase = q->phase;
        if (q->phase >= 0x10000) { q->on = 0; q->obj->z = -1.0e6f; }
    }
}

void s1_smoke_dump(void)
{
    static int n = 0;
    if (!getenv("OS_SMOKEDUMP") || n++ % 100) return;
    for (int i = 0; i < PUFFS; i++)
        if (g_puff[i].obj)
        {
            float road = 0.0f;
            const int hit = track_under(g_puff[i].obj->x, g_puff[i].obj->y, 1, &road);
            printf("  puff %d on=%d phase %.2f at %.0f, %.0f, %.0f  (car %.0f, %.0f, %.0f) frame %d, road %s%.0f\n",
                   i, g_puff[i].on, g_puff[i].phase / 65536.0f, g_puff[i].obj->x, g_puff[i].obj->y,
                   g_puff[i].obj->z, g_pc.x, g_pc.y, g_pc.z, g_puff[i].obj->phase, hit ? "" : "(none) ", road);
        }
}

/* THE SMOKE'S STATE (engine/state.h) */
void s1_smoke_state_list(os_state *io)
{
    for (int i = 0; i < PUFFS; i++) os_state_bytes(io, &g_puff[i], offsetof(puff, obj));
    os_state_var(io, g_skidding); os_state_var(io, g_puff_time); os_state_var(io, g_timer_count);
}
