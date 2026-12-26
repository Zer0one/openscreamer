/*
 * s1_race_attack.c - time attack and its ghost.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

/* after each physics step: walls, then keep the car on the ground */
/*
 * TIME ATTACK (mode 4; set-up 0x12e14, frame 0x202b0, finish 0x23ef0, the
 * loop round it 0x1fd64; build/decomp/time_attack.c).
 *
 * One lap, alone, from the grid.  The whole run is RECORDED, one 40-byte
 * record a frame (0x231d0): position x, height, z; pitch, heading, roll
 * (floats, radians); the texture-frame word; the reflection picture; the
 * progress round the lap; the race clock.  There are two such recordings
 * (headers of 36 bytes at 0x18e88, the one being written is 0x18ed0): when a
 * run is finished and is the first, or faster than the other recording's
 * total time, it is written to REPLAYS\MAPn.ATK (0x1b964: the header, then
 * the records) and becomes the GHOST -- the next run records into the other
 * one while this one is played back as a second car, by the clock (0x23018;
 * its place run along a curve through four records, 0x22724 -- s1_ghost_curve)
 * and not collided with.  "YOU MADE IT!"
 * if the ghost was beaten (or there was none), else "TRY AGAIN" (0x24174).
 * The grid place alternates with the recording (0x13ded: slot = recording +
 * opponents - 1), so the ghost starts beside you.  RESUME in the menu loads
 * the file's ghost; NEW starts without one.
 *
 * Port: the file has the game's layout, but whether the DOS game reads the
 * port's files (or the other way) is NOT tested; a ghost loaded from a file
 * does not turn its wheels (that is not in the record).
 */
#define GHOST_MAX 30000                          /* ten minutes */
typedef struct { int32_t x, h, y; float pitch, yaw, roll; int32_t phase, env; float progress, time; } ghost_frame;
/* ... and beside each frame, the port's own: the wheels and the body on its springs as the player's
   car had them -- all that Screamer's routines write of a car_pose but the reflections' picture,
   which the frame has (s1_suspension_step, s1_wheels_step) */
typedef struct { float spin, steer, body_pitch, body_roll, body_drop, env_scroll; } ghost_pose;
typedef struct { ghost_frame *f; ghost_pose *pose; int n, car; float total; } ghost_run;
static ghost_run     g_run[2];
static int           g_run_now, g_have_ghost, g_attack_flip, g_ghost_at;
static scene_object *g_ghost;
static car_pose      g_ghost_pose;
static int           g_attack_track = 1;

static void s1_attack_file(char *file, size_t n) { snprintf(file, n, "REPLAYS/MAP%d%s.ATK", g_attack_track, g_reverse ? "I" : ""); }

static void s1_attack_save(const ghost_run *run)                   /* 0x1b964 */
{
    char file[64];
    s1_attack_file(file, sizeof file);
    FILE *f = fopen(file, "wb");
    if (!f) { fprintf(stderr, "time attack: cannot write %s\n", file); return; }
    int32_t h[9] = { GHOST_MAX, run->n, run->n, 1, g_run_now, 0, run->car, 0, 0 };
    memcpy(&h[7], &run->total, 4);
    fwrite(h, 4, 9, f);
    fwrite(run->f, sizeof(ghost_frame), (size_t)run->n, f);
    fclose(f);
    printf("time attack: %.2f s saved to %s\n", run->total, file);
}

static int s1_attack_load(void)                                    /* 0x1ba3c */
{
    ghost_run *run;
    char file[64];
    s1_attack_file(file, sizeof file);
    FILE *f = fopen(file, "rb");
    if (!f) return 0;
    int32_t h[9];
    int ok = fread(h, 4, 9, f) == 9 && h[2] > 0 && h[2] <= GHOST_MAX;
    /* the file says which of the two recordings it was; the next run uses the other */
    run = &g_run[ok ? h[4] & 1 : 0];
    ok = ok && fread(run->f, sizeof(ghost_frame), (size_t)h[2], f) == (size_t)h[2];
    fclose(f);
    if (!ok) return 0;
    run->n = h[2];
    run->car = h[6];
    memcpy(&run->total, &h[7], 4);
    memset(run->pose, 0, sizeof(ghost_pose) * (size_t)run->n);
    g_run_now = (h[4] & 1) ^ 1;
    return 1;
}

void s1_attack_init(int track)
{
    if (g_mode != S1_MODE_ATTACK || !g_pobj || g_ncar >= MAX_CARS) return;
    g_attack_track = track;
    for (int i = 0; i < 2; i++) {
        g_run[i].f = calloc(GHOST_MAX, sizeof(ghost_frame));
        g_run[i].pose = calloc(GHOST_MAX, sizeof(ghost_pose));
        g_run[i].n = 0;
    }
    g_ghost = &g_car[g_ncar++];
    *g_ghost = *g_pobj;
    g_ghost->pose = &g_ghost_pose;
    g_ghost->z = -1.0e7f;
    g_run_now = 0;
    g_have_ghost = 0;
    if (s1_race_order_now()->ghost && s1_attack_load()) {
        g_have_ghost = 1;
        printf("time attack: ghost of %.2f s loaded\n", g_run[g_run_now ^ 1].total);
    }
}

/* at the grid: which recording, which slot, the ghost back to its start */
void s1_attack_restart(void)
{
    if (g_mode != S1_MODE_ATTACK || !g_ghost) return;
    if (g_attack_flip) { g_run_now ^= 1; g_attack_flip = 0; }
    g_run[g_run_now].n = 0;
    g_run[g_run_now].car = g_spec_now;
    g_ghost_at = 0;
    g_attack_won = 0;
    g_player_spl = g_attack_slot + g_run_now;
    if (g_player_spl >= g_nopp_spl) g_player_spl = g_nopp_spl - 1;
    if (g_player_spl < 0) g_player_spl = 0;
}

/* once a physics step, after the player's car has been placed */
/*
 * 0x22724: the ghost's place between two records P1 and P2 of its recording,
 * with the ones before and after (P0, P3) giving the direction at each end --
 * a cubic curve from P1 to P2 whose two inner points are
 *     C1 = P1 + (P2 - P0) * (|P2 - P1| / 3) / |P2 - P0|
 *     C2 = P2 + (P1 - P3) * (|P2 - P1| / 3) / |P1 - P3|
 * all in whole units, cut not rounded, as the game works it out.
 */
static void s1_ghost_curve(const ghost_frame *p0, const ghost_frame *p1, const ghost_frame *p2,
                        const ghost_frame *p3, float t, int out[3])
{
    const int P0[3] = { p0->x, p0->h, p0->y }, P1[3] = { p1->x, p1->h, p1->y };
    const int P2[3] = { p2->x, p2->h, p2->y }, P3[3] = { p3->x, p3->h, p3->y };
    float d = 0.0f, d02 = 0.0f, d13 = 0.0f;
    for (int k = 0; k < 3; k++) {
        d   += (float)(P2[k] - P1[k]) * (float)(P2[k] - P1[k]);
        d02 += (float)(P2[k] - P0[k]) * (float)(P2[k] - P0[k]);
        d13 += (float)(P1[k] - P3[k]) * (float)(P1[k] - P3[k]);
    }
    d = sqrtf(d) / 3.0f; d02 = sqrtf(d02); d13 = sqrtf(d13);
    for (int k = 0; k < 3; k++) {
        int c1 = P1[k], c2 = P2[k];
        if (d02 != 0.0f) c1 = (int)((float)P1[k] + (float)(P2[k] - P0[k]) * d / d02);
        if (d13 != 0.0f) c2 = (int)((float)P2[k] + (float)(P1[k] - P3[k]) * d / d13);
        out[k] = (int)((float)P1[k] + (float)(c1 * 3 - P1[k] * 3) * t
                       + (float)(c2 * 3 - c1 * 6 + P1[k] * 3) * t * t
                       + (float)(c1 * 3 + P2[k] - c2 * 3 - P1[k]) * t * t * t);
    }
}

void s1_attack_step(void)
{
    if (g_mode != S1_MODE_ATTACK || !g_ghost) return;
    ghost_run *rec = &g_run[g_run_now], *gh = &g_run[g_run_now ^ 1];
    if (g_race_on && !g_finished && !g_game_over && rec->n < GHOST_MAX) {      /* 0x231d0 */
        ghost_frame *q = &rec->f[rec->n];
        q->x = (int32_t)g_pobj->x; q->y = (int32_t)g_pobj->y; q->h = (int32_t)g_pobj->z;
        q->pitch = g_pobj->pitch; q->yaw = g_pobj->yaw; q->roll = g_pobj->roll;
        q->phase = g_pobj->phase; q->env = g_ppose.env;
        q->progress = g_progress; q->time = g_race_clock;
        rec->pose[rec->n] = (ghost_pose){ g_ppose.spin, g_ppose.steer, g_ppose.body_pitch, g_ppose.body_roll, g_ppose.body_drop, g_ppose.env_scroll };
        rec->n++;
    }
    if (!g_have_ghost || gh->n < 2) { g_ghost->z = -1.0e7f; return; }
    while (g_ghost_at < gh->n - 1 && gh->f[g_ghost_at].time < g_race_clock) g_ghost_at++;   /* 0x23018 */
    /* the record before the one the clock has not reached yet is taken whole
       -- place, angles, texture word -- and, away from the two ends of the
       recording, the PLACE alone is then run along a curve through four
       records (0x22724) */
    int i = g_ghost_at > 0 ? g_ghost_at - 1 : 0;
    const ghost_frame *a = &gh->f[i];
    g_ghost->x = (float)a->x; g_ghost->y = (float)a->y; g_ghost->z = (float)a->h;
    g_ghost->yaw = a->yaw; g_ghost->pitch = a->pitch; g_ghost->roll = a->roll;
    if (i > 1 && gh->n - i > 2) {
        float span = gh->f[g_ghost_at].time - a->time;
        if (span != 0.0f) {
            int out[3];
            s1_ghost_curve(&gh->f[i - 1], a, &gh->f[i + 1], &gh->f[i + 2], (g_race_clock - a->time) / span, out);
            g_ghost->x = (float)out[0]; g_ghost->z = (float)out[1]; g_ghost->y = (float)out[2];
        }
    }
    /* 0x20418, time attack: second while the ghost is further on (once its
       recording has run out: if its whole time was the better one) */
    g_player_rank = 1 + (g_ghost_at < gh->n - 1 ? g_progress <= a->progress : gh->total <= g_total_time);
    g_ghost->phase = a->phase;
    const ghost_pose *p = &gh->pose[i];
    memset(&g_ghost_pose, 0, sizeof g_ghost_pose);
    g_ghost_pose.spin = p->spin; g_ghost_pose.steer = p->steer; g_ghost_pose.env_scroll = p->env_scroll;
    g_ghost_pose.body_pitch = p->body_pitch; g_ghost_pose.body_roll = p->body_roll; g_ghost_pose.body_drop = p->body_drop;
    g_ghost_pose.env = a->env;
    if (getenv("OS_MODELOG") && ((int)(g_race_clock * 50.0f)) % 250 == 0)
        printf("ghost %.0f s: %.0f units from the player, record %d of %d\n", g_race_clock,
               hypotf(g_ghost->x - g_pobj->x, g_ghost->y - g_pobj->y), i, gh->n);
    if (gh->car >= 0 && gh->car < g_nspec) {
        int model = atoi(g_spec[gh->car].name + 4);
        if (model >= 0 && model <= 6 && s1_car_mesh_ok[model]) { g_ghost->m = &s1_car_mesh[model]; g_ghost->v = model; }
    }
}

/* 0x23ef0, then 0x1fd64's save */
void s1_attack_finish(void)
{
    if (g_mode != S1_MODE_ATTACK || !g_ghost) return;
    ghost_run *rec = &g_run[g_run_now];
    g_attack_won = !g_have_ghost || g_total_time < g_run[g_run_now ^ 1].total;
    if (!g_attack_won) return;
    rec->total = g_total_time;
    s1_attack_save(rec);
    g_have_ghost = 1;
    g_attack_flip = 1;
}

/* THE TIME ATTACK'S STATE (engine/state.h): the two recordings (all of both, so that a state's
   size does not change; nothing but zeros in the other kinds of race) and where the ghost is */
void s1_attack_state_list(os_state *io)
{
    for (int i = 0; i < 2; i++) {
        os_state_block(io, g_run[i].f, GHOST_MAX * sizeof(ghost_frame));
        os_state_block(io, g_run[i].pose, GHOST_MAX * sizeof(ghost_pose));
        os_state_var(io, g_run[i].n); os_state_var(io, g_run[i].car); os_state_var(io, g_run[i].total);
    }
    os_state_var(io, g_run_now); os_state_var(io, g_have_ghost); os_state_var(io, g_attack_flip); os_state_var(io, g_ghost_at);
    car_pose_state_list(io, &g_ghost_pose);
    os_state_var(io, g_attack_track);
}
