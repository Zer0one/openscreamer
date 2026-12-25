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
 * TYRE SMOKE (0x19818 starts a puff, 0x19970 moves them; build/decomp/smoke.c).
 *
 * A car has eight puffs (objects made from SMOKE.3DX, one upright rectangle
 * with a 6-frame see-through texture).  While the car is skidding -- wheels
 * locked, sliding, the body more than 0.23 rad off its heading, spinning, or
 * spinning its wheels off the line -- every 0.05 s one puff starts at each
 * REAR wheel, up to 357 units outwards and 357 behind (by the car's place).  A puff plays
 * its texture's frames once in 2/3 s (its record +0x20 gains 1.5 x 65535 a
 * second) and all that time it is carried along with the car, turning with it.
 *
 * A puff always faces the screen: 0x118a4 sets bit 0x8000 of its object
 * record (+0x04) when it is made, and the engine turns such an object by its
 * own angles LESS the camera's (0x8abc7 -> 0x8b26c -> 0x4bca0).  Only the
 * player's car smokes: the opponents are given no smoke objects (0x142e8).
 */
#define PUFFS 8
typedef struct { int on; float phase, lx, lz; scene_object *obj; } puff;
static puff  g_puff[PUFFS];
int   g_skidding;               /* the game's "skid sound on" flag (0x17d04) */
int   g_crash_puff;             /* steps of smoke still owed after a crash landing */
float g_puff_timer;
static mesh  g_smoke_mesh;
static int   g_smoke_ok;

void s1_smoke_init(const char *gfxdir)
{
    char file[600];
    snprintf(file, sizeof file, "%s/SMOKE.3DX", gfxdir);
    g_smoke_ok = (mesh_load_versioned(&g_smoke_mesh, file) == 0) && !getenv("OS_NOSMOKE");
    for (int i = 0; i < PUFFS && g_smoke_ok && g_ncar < MAX_CARS; i++) {
        scene_object *o = &g_car[g_ncar++];
        memset(o, 0, sizeof *o);
        o->m = &g_smoke_mesh;
        o->sprite = 1;
        o->over = 1;
        o->radius = 500.0f;
        o->z = -1.0e6f;
        g_puff[i].obj = o;
        g_puff[i].on = 0;
    }
}

void s1_smoke_step(float dt)
{
    const s1_car_state *c = &g_pc;
    if (!g_smoke_ok || !g_pobj || !g_pobj->m) return;
    int skid = g_skidding = c->lock != 0.0f || c->slide > 0.0f || c->spin || fabsf(c->drift) > 0.23f
            || (c->launch && c->gear && g_race_on) || getenv("OS_SMOKETEST")
            || g_crash_puff > 0;
    if (g_crash_puff > 0) g_crash_puff--;
    if (skid) {
        if (g_puff_timer < 0.05f) g_puff_timer += dt;
        else {
            g_puff_timer = 0.0f;
            for (int side = 0; side < 2; side++)
                for (int i = 0; i < PUFFS; i++) {
                    puff *q = &g_puff[i];
                    if (q->on || !q->obj) continue;
                    /* 0x198b7: outwards by (x & 7) x 51 and back by (z & 7) x 51 of
                       the car's own whole-number position -- no dice.  (The 51 is
                       the low bits of the word at 0x7fd, which is the middle of a
                       floating-point constant: it looks like a slip of the game's
                       makers, and it is what the game does.) */
                    q->on = 1; q->phase = 0.0f;
                    q->lx = (side ? -1.0f : 1.0f) * (g_pobj->m->track_half + (float)(((int)c->x & 7) * 51));
                    q->lz = g_pobj->m->axle_rear + (float)(((int)c->y & 7) * 51);
                    break;
                }
        }
    }
    float cs = cosf(g_pobj->yaw), sn = sinf(g_pobj->yaw);
    for (int i = 0; i < PUFFS; i++) {
        puff *q = &g_puff[i];
        if (!q->obj) continue;
        if (q->on) {
            q->phase += dt * 1.5f;
            if (q->phase >= 1.0f) q->on = 0;
        }
        if (!q->on) { q->obj->z = -1.0e6f; continue; }
        q->obj->x = c->x + q->lx * cs - q->lz * sn;
        q->obj->y = c->y + q->lx * sn + q->lz * cs;
        q->obj->z = c->z;
        q->obj->phase = (int)(q->phase * 65535.0f);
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
                   i, g_puff[i].on, g_puff[i].phase, g_puff[i].obj->x, g_puff[i].obj->y,
                   g_puff[i].obj->z, g_pc.x, g_pc.y, g_pc.z, g_puff[i].obj->phase, hit ? "" : "(none) ", road);
        }
}

/* THE SMOKE'S STATE (engine/state.h) */
void s1_smoke_state_list(os_state *io)
{
    for (int i = 0; i < PUFFS; i++) os_state_bytes(io, &g_puff[i], offsetof(puff, obj));
    os_state_var(io, g_skidding); os_state_var(io, g_crash_puff); os_state_var(io, g_puff_timer);
}
