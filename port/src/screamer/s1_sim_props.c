/*
 * s1_sim_props.c - the objects beside the road that can be hit, and the moving scenery.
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
#include "common/path.h"
#include "common/raster.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/splines.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_race.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_collision.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"
#include "engine/state.h"

/*
 * THE KNOCK-OVER PROPS (0x15178 sets them out, 0x124c0 is the car hitting
 * one, 0x205b4 moves one that has been hit; build/decomp/props_and_animations.c).
 *
 * MAPnOST.SPL is not a path at all: every node of its one spline is ONE PROP.
 * Its point is where the prop stands and the number where a spline keeps its
 * height (+0x0C) is the prop's KIND: the row of OSTACLES in MAPnDAT.DTR.  A
 * row has three names -- cone / bunny / skittle, tyre stack / lily / TNT,
 * gate / girl / straw -- and a game option (0x1d270 & 3) picks the column;
 * the port uses the first unless OS_PROPS=1 or 2.
 *
 * A prop stands on the track under it, turned the way the road runs.  The car
 * hits it when either of its two circles comes within radius + 200 of it:
 * the prop is thrown the way the car is heading at 1.4 x the car's speed and
 * upwards at 0.02 x per frame.  In the air it loses 2000 units/s of speed,
 * falls at 500 units/s per second, tumbles in proportion to its speed, bounces
 * off the ground keeping 0.8 of its fall until that is under 50, and where it
 * would leave the track it turns back with 0.3 of its speed.  Then it lies
 * where it stopped, and can be hit again.
 *
 * The game adds the upward speed to the height once per FRAME, whatever the
 * frame took, so how high a prop flies depended on the PC.  The port steps 50
 * times a second, the most the game does, and adds it once a step: a PC that
 * keeps up.  Its place is in whole units, cut at every frame as the game's.
 */
#define S1_WHOLE(v) ((float)(int)(v))          /* cut, as the program cuts (0x4d7b4) */
#define PROPS_MAX 64
#define PROP_KINDS 8
typedef struct {
    float x, y, z, yaw, tilt[3];
    float x0, y0, z0, yaw0, pitch0, roll0;
    float gz;               /* the ground under it while it flies */
    float dx, dy, v, vz;
    int   flying;
    int   counted;          /* +0x3c: has been knocked over this race */
    scene_object *obj;
} prop;
static prop  g_prop[PROPS_MAX];
static int   g_nprop;
static mesh  g_prop_mesh[PROP_KINDS];
static int   g_prop_mesh_ok[PROP_KINDS];
static int   g_props_hit;
static int   g_prop_kicked;             /* OS_PROPKICK has thrown its prop */

int s1_props_total(void) { return g_nprop; }
int s1_props_hit(void)   { return g_props_hit; }

void s1_props_reset(void)
{
    g_props_hit = 0;
    for (int i = 0; i < g_nprop; i++) {
        prop *q = &g_prop[i];
        q->counted = 0;
        q->x = q->x0; q->y = q->y0; q->z = q->z0; q->yaw = q->yaw0;
        q->tilt[0] = q->pitch0; q->tilt[1] = 0.0f; q->tilt[2] = q->roll0;
        q->gz = q->z0;
        q->v = q->vz = 0.0f; q->flying = 0;
    }
}

static void s1_props_show(void)
{
    for (int i = 0; i < g_nprop; i++) {
        prop *q = &g_prop[i];
        if (!q->obj) continue;
        q->obj->x = q->x; q->obj->y = q->y; q->obj->z = q->z;
        q->obj->yaw = q->yaw + q->tilt[1];
        q->obj->pitch = -q->tilt[0]; q->obj->roll = q->tilt[2];  /* the opponents' signs: s1_sim_ai.c */
    }
}

void s1_props_init(const path *r, const char *data, const char *gfxdir, int track)
{
    static gspline spl[1];
    static char rows[PROP_KINDS][8][24];
    char file[600];
    g_nprop = 0;
    if (getenv("OS_NOPROPS")) return;
    snprintf(file, sizeof file, "%s/MAP%dDAT.DTR", data, track);
    int nkind = dtr_rows(file, "OSTACLES", rows, PROP_KINDS);
    int column = getenv("OS_PROPS") ? atoi(getenv("OS_PROPS")) % 3 : (g_cheat & 3) % 3;     /* 0x1532c */
    for (int k = 0; k < nkind; k++)
        g_prop_mesh_ok[k] = rows[k][column][0] == 's' &&
                            mesh_by_name(&g_prop_mesh[k], gfxdir, rows[k][column] + 1);
    /* OS_PROPFILE=CNG or SLA: the layouts of the game's other two modes */
    snprintf(file, sizeof file, "%s/MAP%d%s.SPL", data, track,
             getenv("OS_PROPFILE") ? getenv("OS_PROPFILE")
             : g_mode == S1_MODE_CONES ? "CNG" : g_mode == S1_MODE_SLALOM ? "SLA" : "OST");   /* 0x14fb4 */
    if (!splines_load(file, spl, 1)) return;
    int node = spl[0].start;
    for (int i = 0; i < spl[0].n && g_nprop < PROPS_MAX && g_ncar < MAX_CARS; i++) {
        const int32_t *n = spl[0].node[node];
        int kind = n[3];
        node = (n[4] >= 0 && n[4] < spl[0].n) ? n[4] : 0;
        if (kind < 0 || kind >= nkind || !g_prop_mesh_ok[kind]) continue;
        prop *q = &g_prop[g_nprop++];
        memset(q, 0, sizeof *q);
        q->x0 = (float)n[1]; q->y0 = (float)n[2];
        const scene_dir *d = nearest_dir(q->x0, q->y0);
        q->yaw0 = d ? d->angle : 0.0f;
        /* 0x15178: it stands on the drivable surface under it, tilted to it.
           A prop with no track under it gets whatever the search found last
           -- the prop before it (track 5's normal-mode props are track 4's
           file and stand nowhere near its road) */
        {
            static float last;
            static int   have;
            float g;
            if (g_nprop == 1) have = 0;
            if (track_under(q->x0, q->y0, 1, &g)) {
                last = g; have = 1;
                slope_tilt(q->yaw0, &q->pitch0, &q->roll0);
            }
            q->z0 = have ? last : r->p[path_nearest(r, q->x0, q->y0)][2];
        }
        q->obj = &g_car[g_ncar++];
        memset(q->obj, 0, sizeof *q->obj);
        q->obj->m = &g_prop_mesh[kind];
        q->obj->phase = -1;
        q->obj->radius = 3000.0f;
    }
    s1_props_reset();
    s1_props_show();
    printf("props: %d of %d kinds\n", g_nprop, nkind);
    if (getenv("OS_PROPDUMP"))
        for (int i = 0; i < g_nprop; i++)
        {
            float g;
            int hit = surface_pick(g_prop[i].x0, g_prop[i].y0, g_prop[i].z0 + 600.0f, 1, &g);
            const scene_object *under = (hit && g_pick_obj >= 0 && g_pick_obj < g_scene->count)
                                      ? &g_scene->obj[g_pick_obj] : NULL;
            printf("  prop %2d  kind %d  at %.0f, %.0f, %.0f  stands on piece V%d (run %d), material %d %dx%d\n",
                   i, (int)(g_prop[i].obj->m - g_prop_mesh), g_prop[i].x0, g_prop[i].y0, g_prop[i].z0,
                   under ? under->v : -1, under ? under->layer : -1, hit ? g_pick_mat : -1,
                   hit && g_pick_mat >= 0 ? g_mat[g_pick_mat].su : 0, hit && g_pick_mat >= 0 ? g_mat[g_pick_mat].sv : 0);
        }
}

/* one 1/50 s step: the car against the props, and the ones in the air */
void s1_props_step(void)
{
    const float dt = S1_DRIVE_DT;
    const s1_car_state *c = &g_pc;
    float circle[2][2];
    int rad = 0;
    if (g_pobj && g_pobj->m) { s1_car_circles(g_pobj->m, c->x, c->y, c->yaw, circle); rad = s1_car_radius(g_pobj->m); }
    for (int i = 0; i < g_nprop; i++) {
        prop *q = &g_prop[i];
        if (!q->flying && g_pobj && !g_crash.on && !c->launch && /* (0x15b0c: nothing is touched in a crash or off the line) */
            fabsf(c->x - q->x) < 1500.0f &&
            fabsf(c->y - q->y) < 1500.0f && fabsf(c->z - q->z) < 1500.0f)
            for (int k = 0; k < 2 && !q->flying; k++) {
                const double dx = (double)circle[k][0] - (int)q->x, dy = (double)circle[k][1] - (int)q->y;
                if ((int)sqrt(dx * dx + dy * dy) - (rad + 100) >= 100) continue;
                q->dx = (float)sin((double)c->yaw); q->dy = (float)-cos((double)c->yaw);
                q->vz = (float)((double)c->speed * 0.02);
                q->v  = (float)((double)c->speed * 1.4);
                q->flying = 1;
                if (!q->counted) { q->counted = 1; g_props_hit++; }   /* 0x124c0: once a prop */
                snd_play(SND_HIT);                      /* 0x124c0 */
                rumble_kick(0, 0.25f, 0.5f, 0.06f);
            }
        /* OS_PROPKICK=prop,speed: throw one as if hit at that speed, and print its flight */
        if (getenv("OS_PROPKICK") && g_race_clock > 0.2f) {
            int which = 0; float sp = 0.0f;
            sscanf(getenv("OS_PROPKICK"), "%d,%f", &which, &sp);
            if (!g_prop_kicked && which == i) {
                g_prop_kicked = 1;
                q->dx = sinf(q->yaw); q->dy = -cosf(q->yaw);
                q->vz = sp * 0.02f; q->v = sp * 1.4f; q->flying = 1;
            }
            if (which == i && q->flying)
                printf("  prop %d  %.2fs  at %.0f, %.0f  height %.0f  speed %.0f\n", i,
                       g_race_clock, q->x, q->y, q->z, q->v);
        }
        if (!q->flying) continue;
        float ox = q->x, oy = q->y, ground = q->gz;
        q->x = S1_WHOLE((double)q->v * q->dx * dt + q->x);
        q->y = S1_WHOLE((double)q->v * q->dy * dt + q->y);
        q->tilt[0] = (float)(q->tilt[0] - (double)q->v * q->dx * dt * 0.008);
        q->tilt[2] = (float)(q->tilt[2] - (double)q->v * q->dy * dt * 0.0015);
        q->v = (float)(q->v - (double)dt * 2000.0);
        if (q->v < 0.0f) q->v = 0.0f;
        /* 0x206f4: the ground is the drivable surface under it; over nothing
           it is turned back with 0.3 of its speed and, for this frame, the
           ground is the height it is at */
        float g;
        int off = !track_under(q->x, q->y, 1, &g);
        if (off) {
            ground = q->z;
            q->x = ox; q->y = oy;
            q->dx = -q->dx; q->dy = -q->dy;
            q->v = (float)(q->v * 0.3);
        } else ground = g;
        q->vz = (float)(q->vz - (double)dt * 500.0);
        q->z = S1_WHOLE((double)q->z + q->vz);
        if (q->z <= ground) {
            q->z = ground;
            q->vz = (float)(-q->vz * 0.8);
            if (fabsf(q->vz) < 50.0f) q->vz = 0.0f;
            if (q->v == 0.0f && q->vz == 0.0f) {
                q->flying = 0;
                if (off) q->z = -20000.0f;          /* off the track: gone */
                else {                              /* it lies on its side, along the slope (0x20880) */
                    float pitch, roll;
                    slope_tilt(q->yaw + q->tilt[1], &pitch, &roll);
                    q->tilt[0] = pitch + 1.5707964f;
                }
            }
        }
        q->gz = ground;
    }
    s1_props_show();
}
s1_anim    g_anim[S1_ANIMS_MAX];
int     g_nanim;
static gspline g_anim_spl[S1_ANIMS_MAX];
static mesh    g_anim_mesh[S1_ANIMS_MAX];

static void s1_anim_place(s1_anim *a)
{
    float A[2], B[2], C[2], pos[2], der[2];
    s1_opp_piece(a->sp, a->node, a->half, A, B, C);
    opp_curve(A, B, C, a->u, pos, der);
    const int32_t *n = a->sp->node[a->node];
    int nx = (n[4] >= 0 && n[4] < a->sp->n) ? n[4] : 0;
    float z0 = (float)n[3], z1 = (float)a->sp->node[nx][3];
    a->obj->x = pos[0]; a->obj->y = pos[1];
    a->obj->z = z0 + ((float)a->half + a->u) * (z1 - z0) * 0.5f;
    if (der[0] != 0.0f || der[1] != 0.0f) a->obj->yaw = atan2f(der[0], -der[1]);
}

void s1_anims_init(const char *data, const char *gfxdir, int track)
{
    static char rows[S1_ANIMS_MAX][8][24];
    char file[600];
    g_nanim = 0;
    if (getenv("OS_NOANIMS") || g_detail == 0) return;      /* LOW DETAIL has none (0x15374) */
    snprintf(file, sizeof file, "%s/MAP%dANM.SPL", data, track);
    int nspl = splines_load(file, g_anim_spl, S1_ANIMS_MAX);
    snprintf(file, sizeof file, "%s/MAP%dDAT.DTR", data, track);
    int nrow = dtr_rows(file, "ANIMATIONS", rows, S1_ANIMS_MAX);
    for (int k = 0; k < nrow && g_ncar < MAX_CARS; k++) {
        int spl = atoi(rows[k][2] + 1);
        if (rows[k][0][0] != 's' || spl < 0 || spl >= nspl || g_anim_spl[spl].n < 2) continue;
        if (!mesh_by_name(&g_anim_mesh[g_nanim], gfxdir, rows[k][0] + 1)) continue;
        s1_anim *a = &g_anim[g_nanim];
        memset(a, 0, sizeof *a);
        a->sp = &g_anim_spl[spl];
        a->node = a->sp->start;
        a->speed = (float)atof(rows[k][1] + 1);
        a->sound = rows[k][3][0] == 'd' ? atoi(rows[k][3] + 1) : -1;
        a->obj = &g_car[g_ncar++];
        memset(a->obj, 0, sizeof *a->obj);
        a->obj->m = &g_anim_mesh[g_nanim];
        a->obj->phase = -1;
        a->obj->radius = 12000.0f;
        s1_anim_place(a);
        g_nanim++;
    }
    printf("moving scenery: %d of %d rows, %d splines\n", g_nanim, nrow, nspl);
}

void s1_anims_step(void)
{
    for (int k = 0; k < g_nanim; k++) {
        s1_anim *a = &g_anim[k];
        /* only within 52000 units of the viewpoint, as the game: each one
           waits where its spline starts until the player comes near, which
           is what times the bus onto the bridge as you arrive */
        if (fabsf(g_pc.x - a->obj->x) >= 52000.0f || fabsf(g_pc.y - a->obj->y) >= 52000.0f)
            continue;
        float left = a->speed * S1_DRIVE_DT;
        for (int guard = 0; guard < 8 && left > 0.0f; guard++) {
            float A[2], B[2], C[2], pos[2], der[2];
            s1_opp_piece(a->sp, a->node, a->half, A, B, C);
            opp_curve(A, B, C, a->u, pos, der);
            float len = sqrtf(der[0] * der[0] + der[1] * der[1]);
            if (len < 1.0f) len = 1.0f;
            float du = left / len;
            if (a->u + du < 1.0f) { a->u += du; break; }
            left -= (1.0f - a->u) * len;
            a->u = 0.0f;
            if (a->half == 0) a->half = 1;
            else {
                a->half = 0;
                int nx = a->sp->node[a->node][4];
                a->node = (nx >= 0 && nx < a->sp->n) ? nx : 0;
            }
        }
        s1_anim_place(a);
        if (getenv("OS_PROPDUMP") && fmodf(g_race_clock, 2.0f) < S1_DRIVE_DT)
            printf("  moving %d  %.1fs  at %.0f, %.0f, %.0f  heading %.2f\n", k, g_race_clock,
                   a->obj->x, a->obj->y, a->obj->z, a->obj->yaw);
    }
}

/* THE PROPS' AND THE MOVING SCENERY'S STATE (engine/state.h): where each one is and how it
   flies or drives; what they are drawn as and the curves they follow are the set-up's. */
void s1_props_state_list(os_state *io)
{
    for (int i = 0; i < PROPS_MAX; i++) os_state_bytes(io, &g_prop[i], offsetof(prop, obj));
    os_state_var(io, g_nprop); os_state_var(io, g_props_hit); os_state_var(io, g_prop_kicked);
    for (int i = 0; i < S1_ANIMS_MAX; i++) os_state_bytes(io, &g_anim[i], offsetof(s1_anim, sp));
    os_state_var(io, g_nanim);
}
