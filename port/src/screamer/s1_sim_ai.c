/*
 * s1_sim_ai.c - the opponents.  Their splines, their speeds, the running order.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/splines.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"

gspline g_opp_spl[S1_OPP_MAX + 1];
int     g_nopp_spl;

typedef struct { float max_spd, accel, brakes, skill, sband; } opp_spec;
static opp_spec g_opp_spec[S1_OPP_MAX];
static int      g_nopp_spec;
s1_opponent g_opp[S1_OPP_MAX];
/*
 * DIFFICULTY (0x1d2b0, the OPTIONS line: 0 ROOKIE, 1 NORMAL -- the game's
 * default -- 2 PRO; 3 AFTERBURNER and 4 DUMMY are in the text but beyond what
 * the menu line reaches).  It is the LETTER of the track's data file:
 * MAPnA.DTR .. MAPnE.DTR (0x13251: 'A' + difficulty) -- each with its own
 * OPPONENTS rows (top speed 14000 / 15000 / 16800 on track 1) and its own
 * bonus_time (50 / 40 / 35 s).  Above 2 every opponent drives car 12, the
 * Bullet (0x14373).  The race's order says it (OS_DIFF without a menu).
 */
int s1_difficulty(void)
{
    int d = g_intro ? 1 : s1_race_order_now()->difficulty;       /* the intro: NORMAL (0x2777f) */
    return d < 0 ? 0 : d > 4 ? 4 : d;
}

static int g_opp_livery[S1_OPP_MAX];
static car_pose g_opp_pose[S1_OPP_MAX];
static scene_object *g_opp_shadow[S1_OPP_MAX];
int      g_nopp;
int      g_player_rank = 1;                /* player +0x688 */
int      g_player_spl;                  /* which spline's start node is the player's place */
int      g_attack_slot;
int      g_car_contact, g_lapped_one;   /* this frame: touching a car / a lap up on one */
float    g_hitcar;                      /* player +0x7c4: contact, eased */

static int s1_opp_splines_load(const char *file)
{
    FILE *f = fopen(file, "rb");
    g_nopp_spl = 0;
    if (!f) return 0;
    int32_t hdr[2];
    while (g_nopp_spl <= S1_OPP_MAX && fread(hdr, 4, 2, f) == 2) {
        gspline *sp = &g_opp_spl[g_nopp_spl];
        if (hdr[0] < 2 || hdr[0] > SPL_NODES_MAX) break;
        if (fread(sp->node, 56, (size_t)hdr[0], f) != (size_t)hdr[0]) break;
        sp->n = hdr[0];
        sp->start = (hdr[1] >= 0 && hdr[1] < hdr[0]) ? hdr[1] : 0;
        g_nopp_spl++;
    }
    fclose(f);
    return g_nopp_spl;
}

/* OPPONENTS in MAPnA.DTR: rows of  max_spd accel brakes skill sband */
static void s1_opp_specs_load(const char *file)
{
    g_nopp_spec = 0;
    FILE *f = fopen(file, "r");
    if (!f) return;
    char line[256];
    int in = 0;
    while (fgets(line, sizeof line, f) && g_nopp_spec < S1_OPP_MAX) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, "OPPONENTS", 9)) in = 1; continue; }
        if (!strncmp(p, "END_LIST", 8)) break;
        opp_spec *o = &g_opp_spec[g_nopp_spec];
        if (sscanf(p, "f%f f%f f%f f%f f%f", &o->max_spd, &o->accel, &o->brakes,
                   &o->skill, &o->sband) == 5)
            g_nopp_spec++;
    }
    fclose(f);
}

/* the three control points of the piece an opponent is on */
void s1_opp_piece(const gspline *sp, int node, int half, float A[2], float B[2], float C[2])
{
    const int32_t *n = sp->node[node];
    int nx = n[4];
    if (nx < 0 || nx >= sp->n) nx = 0;
    const int32_t *m = sp->node[nx];
    if (half == 0) {
        A[0] = (float)n[5]; A[1] = (float)n[6];
        B[0] = (float)n[8]; B[1] = (float)n[9];
        C[0] = (float)m[5]; C[1] = (float)m[6];
    } else {
        A[0] = (float)n[8]; A[1] = (float)n[9];
        B[0] = (float)m[5]; B[1] = (float)m[6];
        C[0] = (float)m[8]; C[1] = (float)m[9];
    }
}

void s1_opp_place(s1_opponent *o, int k)
{
    const gspline *sp = &g_opp_spl[k];
    float A[2], B[2], C[2], pos[2], der[2];
    s1_opp_piece(sp, o->node, o->half, A, B, C);
    opp_curve(A, B, C, o->u, pos, der);
    o->x = pos[0] + o->offx;
    o->y = pos[1] + o->offy;
    o->yaw = atan2f(der[0], -der[1]);            /* forward = (sin yaw, -cos yaw) */
    if (o->obj) {
        /*
         * 0x1cb9c: an opponent stands on ONE point, not four wheels -- the
         * height of the drivable surface under its middle -- and is tilted
         * to that surface's slope (the surface's normal turned into the
         * car's frame, x pi / 46080 of its 16384-unit length: 1.117 x the
         * slope).  No smoothing, no suspension, no lean in the bends.
         */
        float z;
        if (track_under(o->x, o->y, 1, &z)) {
            o->z = z;
            slope_tilt(o->yaw, &o->pitch, &o->roll);
            o->roll = -o->roll;                 /* (+ is the right side up) */
            if (getenv("OS_TILTCHECK")) {       /* against the four-wheel measure, which is independent */
                static float worst_roll, worst_pitch, steepest;
                static int n;
                float z4, p4, r4;
                if (s1_car_ground(o->obj->m, o->x, o->y, o->z, o->yaw, &z4, &p4, &r4)) {
                    if (fabsf(o->roll - r4) > worst_roll) worst_roll = fabsf(o->roll - r4);
                    if (fabsf(o->pitch - p4) > worst_pitch) worst_pitch = fabsf(o->pitch - p4);
                    if (fabsf(r4) > steepest) steepest = fabsf(r4);
                }
                if (++n % 20000 == 0)
                    printf("tilt check: steepest banking met %.1f deg; one-point lean differs from the "
                           "four-wheel one by at most %.1f deg, nose-up by %.1f deg\n",
                           steepest * 57.3f, worst_roll * 57.3f, worst_pitch * 57.3f);
            }
        }
        /* 0x1cb9c again: pushed OFF the drivable area while doing more than
           3000 units/s, an opponent is stopped dead -- and stopping dead is
           more than the 5000 that makes it crash, below.  This is how you
           send one flying: shove it off the road. */
        if (o->speed > 3000.0f && !on_track(o->x, o->y)) o->speed = 0.0f;

        /*
         * 0x1cffc, 0x1d824: AN OPPONENT CRASHES when it has lost more than
         * 5000 units/s of speed since the last frame (a collision did that).
         * One of two things, by where it is: it is thrown up and tumbles --
         * the player's crash, with the same numbers, turning 12 rad/s nose
         * over tail and 12 rad/s round -- or it stays on the road and spins
         * twice round, starting at 24 rad/s.
         */
        if (!o->crash && o->prev_speed - o->speed > 5000.0f && !getenv("OS_NOCRASH")) {
            if ((((int)o->x + (int)o->y) >> 2) & 1) {
                o->crash = 4; o->turn = 0.0f; o->turn_rate = 24.0f;
            } else {
                o->crash = 1; o->bounces = 0; o->vy = 3000.0f; o->up = 0.0f;
                o->tip = o->turn = o->lean = 0.0f;
                o->tip_rate = o->turn_rate = 12.0f; o->lean_rate = 0.0f;
            }
            if (getenv("OS_OPPDUMP")) printf("opponent %d %s\n", k, o->crash == 4 ? "spins" : "tumbles");
        }
        if (getenv("OS_OPPCRASH")) {        /* "car,seconds,kind": crash an opponent on purpose (1 tumble, 4 spin) */
            static int done = 0;
            int who = 0, kind = 1; float when = 0.0f;
            sscanf(getenv("OS_OPPCRASH"), "%d,%f,%d", &who, &when, &kind);
            if (!done && who == k && g_race_clock >= when) {
                done = 1;
                if (kind == 4) { o->crash = 4; o->turn = 0.0f; o->turn_rate = 24.0f; }
                else {
                    o->crash = 1; o->bounces = 0; o->vy = 3000.0f; o->up = 0.0f;
                    o->tip = o->turn = o->lean = 0.0f;
                    o->tip_rate = o->turn_rate = 12.0f; o->lean_rate = 0.0f;
                }
            }
        }
        o->prev_speed = o->speed;
        if (o->crash == 1) {
            float d = s1_drive_damp(97);
            o->up += o->vy * S1_DRIVE_DT; o->vy -= 6000.0f * S1_DRIVE_DT;
            o->tip_rate *= d;  o->tip  += o->tip_rate * S1_DRIVE_DT;
            o->turn_rate *= d; o->turn += o->turn_rate * S1_DRIVE_DT;
            o->lean_rate *= d; o->lean += o->lean_rate * S1_DRIVE_DT;
            if (o->up <= 0.0f) {
                o->bounces++;
                o->up = 0.0f; o->vy = -o->vy * 0.4f;
                o->tip = o->turn = o->lean = 0.0f;
                o->lean_rate = (o->bounces & 1) ? -0.6f : 0.6f;
                o->tip_rate = -1.0f; o->turn_rate = 0.0f;
                if (o->bounces > 3) { o->crash = 0; o->tip = o->lean = 0.0f; }
            }
        } else if (o->crash == 4) {
            o->turn_rate *= s1_drive_damp(97);
            o->turn += o->turn_rate * S1_DRIVE_DT;
            if (o->turn >= 12.566371f || o->turn_rate < 0.05f) { o->turn = 0.0f; o->crash = 0; }
        }
        o->obj->x = o->x; o->obj->y = o->y; o->obj->z = o->z + (o->crash == 1 ? o->up : 0.0f);
        o->obj->yaw = o->yaw + o->spin + (o->crash ? o->turn : 0.0f);   /* nose is local -Z: see s1_player_sync */
        o->obj->pitch = -o->pitch + (o->crash == 1 ? o->tip : 0.0f);
        o->obj->roll = -o->roll + (o->crash == 1 ? o->lean : 0.0f);
        o->obj->phase = g_opp_livery[k] | 0x4000 | (o->speed <= 4000.0f ? 0x2000 : 0);
        {
            int kind = g_nmark ? g_mark[((o->mark_at % g_nmark) + g_nmark) % g_nmark].kind : 0;
            g_opp_pose[k].env = kind == 0 ? 0 : kind == 1 ? 0x8000 : 0xff00;
        }
        s1_wheels_step(&g_opp_pose[k], o->speed, 0.0f, S1_DRIVE_DT);
        shadow_follow(g_opp_shadow[k], o->obj);
        if (g_opp_shadow[k] && o->crash == 1) {         /* the shadow stays on the road, level */
            g_opp_shadow[k]->z = o->z + 4.0f;
            g_opp_shadow[k]->pitch = -o->pitch; g_opp_shadow[k]->roll = -o->roll;
        }
    }
}

/*
 * An opponent and the lap's markers (0x1db84): like the player it looks only
 * at the marker it last reached and that one's two neighbours.  A marker
 * counts when the one before it has been passed and it has not; the line
 * with every marker passed is a lap.
 */
static void s1_opp_markers(s1_opponent *o)
{
    for (int d = -1; d <= 1 && g_nmark; d++) {
        int i = ((o->mark_at + d) % g_nmark + g_nmark) % g_nmark;
        const s1_marker *m = &g_mark[i];
        float dx = o->x - m->x, dy = o->y - m->y;
        if (fabsf(dx) >= m->radius || fabsf(dy) >= m->radius) continue;
        if (sqrtf(dx * dx + dy * dy) > m->radius) continue;
        o->mark_at = i;
        if ((i != 0 && !o->mk_seen[i - 1]) || o->mk_seen[i]) {
            if (i == 0 && o->mk_count == g_nmark) {
                memset(o->mk_seen + 1, 0, sizeof o->mk_seen - 1);
                o->mk_count = 1;
                o->mk_laps++;
            }
        } else {
            o->mk_seen[i] = 1;
            o->mk_count++;
        }
    }
    o->progress = s1_marker_progress(o->mark_at, o->mk_laps, o->x, o->y);
}

/*
 * Give the opponents their cars.  The game (0x142e8) walks the car table and
 * hands each opponent the next row, skipping the one the player took.
 */
void s1_opp_assign_cars(void)
{
    int row = 0;
    for (int k = 0; k < g_nopp; k++) {
        if (g_nspec == 0) break;
        if (row >= g_nspec) row = 0;
        if (row == g_spec_now) row++;
        if (row >= g_nspec) row = 0;
        if (s1_difficulty() > 2 && g_nspec > 12) row = 12;
        int model = atoi(g_spec[row].name + 4);
        if (model < 0 || model > 6 || !s1_car_mesh_ok[model]) model = 0;
        if (g_opp[k].obj) {
            g_opp[k].obj->m = &s1_car_mesh[model]; g_opp[k].obj->v = model;
            g_opp[k].obj->phase = g_spec[row].livery;
            g_opp_livery[k] = g_spec[row].livery;
        }
        row++;
    }
}

void s1_opponents_init(const path *r, const char *data, int track)
{
    char file[600];
    snprintf(file, sizeof file, "%s/MAP%dOPP.SPL", data, track);
    s1_opp_splines_load(file);
    snprintf(file, sizeof file, "%s/MAP%d%c.DTR", data, track, 'A' + s1_difficulty());
    s1_opp_specs_load(file);
    g_nopp = g_nopp_spl - 1;                     /* the last spline is the player's */
    if (g_nopp > g_nopp_spec) g_nopp = g_nopp_spec;
    if (g_nopp < 0) g_nopp = 0;
    if (getenv("OS_NOOPP")) g_nopp = 0;
    g_player_spl = g_nopp;
    if (g_mode != 1) {                           /* 0x13ded: the last opponent's place, and nobody else */
        g_player_spl = g_nopp > 0 ? g_nopp - 1 : 0;
        g_attack_slot = g_player_spl;
        g_nopp = 0;
    }
    for (int k = 0; k < g_nopp && g_ncar < MAX_CARS; k++) {
        scene_object *c = &g_car[g_ncar++];
        memset(c, 0, sizeof *c);
        c->m = &s1_car_mesh[0];
        c->radius = 1200.0f;
        g_opp[k].obj = c;
        c->pose = &g_opp_pose[k];
        g_opp_shadow[k] = shadow_new(c);
    }
    s1_opp_assign_cars();
    s1_race_restart(r);
    printf("opponents: %d (of %d splines, %d rows of numbers)\n", g_nopp, g_nopp_spl,
           g_nopp_spec);
    if (getenv("OS_GRIDDUMP")) {
        for (int k = 0; k < g_nopp; k++)
            printf("  grid %d  model AUTO%02d  at %.0f, %.0f, %.0f  heading %.2f\n", k,
                   g_opp[k].obj ? g_opp[k].obj->v : -1, g_opp[k].x, g_opp[k].y, g_opp[k].z, g_opp[k].yaw);
        printf("  player  model AUTO%02d  at %.0f, %.0f\n", g_pobj ? g_pobj->v : -1, g_pc.x, g_pc.y);
    }
}

/* one 1/50 s step of every opponent */
void s1_opponents_step(const path *r)
{
    const float dt = S1_DRIVE_DT;
    (void)r;
    int go = (g_race_clock >= S1_RACE_HOLD);

    for (int k = 0; k < g_nopp; k++) {
        s1_opponent *o = &g_opp[k];
        const opp_spec *sp = &g_opp_spec[k];
        int player_is_ahead = (g_player_rank < o->rank);     /* 0x1ced0 goes by the running order */
        /* 0x24464: a whole lap ahead of this one */
        if (k == 0) g_lapped_one = 0;
        if ((o->mk_laps < g_laps && o->progress - (float)(o->mk_laps * 100) < g_progress - (float)(g_laps * 100))
            || g_laps - o->mk_laps > 1)
            g_lapped_one = 1;

        /* 0x1ced0: the speed */
        if (go) {
            s1_opp_markers(o);
            float pace = g_nmark ? g_mark[o->mark_at].pace : 1.0f;
            float target = (sp->max_spd + (player_is_ahead ? sp->skill : 0.0f)) * pace;
            if (o->speed < target) {
                o->speed += sp->accel * dt;
                if (o->speed > target) o->speed = target;
            } else if (o->speed > target) {
                o->speed -= sp->brakes * dt;
                if (o->speed < target) o->speed = target;
            }
        }

        /* 0x1d2fc: that far along the curve */
        float left = o->speed * dt;
        const gspline *spl = &g_opp_spl[k];
        for (int guard = 0; guard < 8 && left > 0.0f; guard++) {
            float A[2], B[2], C[2], pos[2], der[2];
            s1_opp_piece(spl, o->node, o->half, A, B, C);
            opp_curve(A, B, C, o->u, pos, der);
            float len = sqrtf(der[0] * der[0] + der[1] * der[1]);
            if (len < 1.0f) len = 1.0f;
            float du = left / len;
            if (o->u + du < 1.0f) { o->u += du; break; }
            left -= (1.0f - o->u) * len;
            o->u = 0.0f;
            if (o->half == 0) o->half = 1;
            else {
                o->half = 0;
                int nx = spl->node[o->node][4];
                o->node = (nx >= 0 && nx < spl->n) ? nx : 0;
            }
        }

        /* 0x1d6ac: the push from a collision carries on for a moment and
           fades; then, three seconds after the last one, the car drifts back
           to its line.  0x1df24: a car knocked round straightens up. */
        if (o->shove > 0.0f) {
            o->offx += o->shove_x * o->shove * dt;
            o->offy += o->shove_y * o->shove * dt;
            o->shove *= s1_drive_damp(79);
            if (o->shove < 10.0f) o->shove = 0.0f;
            o->off_age = 0.0f;
        }
        /*
         * 0x1df24: IN A BEND an opponent's nose turns in and its body leans a
         * little.  v = (speed x sband)^2 x (how far its heading turned this
         * frame), held to +-2; its heading offset eases to v x 0.5 (so a
         * knock from a collision, which sets the same offset, dies away
         * towards that), and the body blocks to v x 0.02 of roll and of pitch
         * -- at most 2.3 degrees.  sband is the last number of its OPPONENTS row.
         */
        {
            float v = o->speed * g_opp_spec[k].sband;
            v = v * v * wrap_pi(o->yaw - o->prev_yaw) * (50.0f / 30.0f);
            if (v > 2.0f) v = 2.0f;
            if (v < -2.0f) v = -2.0f;
            if (!go) v = 0.0f;
            o->prev_yaw = o->yaw;
            o->spin = (o->spin - v * 0.5f) * s1_drive_damp(0x4f) + v * 0.5f;
            o->body = (o->body - v * 0.02f) * s1_drive_damp(0x4c) + v * 0.02f;
            g_opp_pose[k].body_roll = o->body;
            g_opp_pose[k].body_pitch = o->body;
        }
        if (o->offx != 0.0f || o->offy != 0.0f) {
            o->off_age += dt;
            if (o->off_age >= 3.0f) {
                float kk = s1_drive_damp(0x60);
                o->offx *= kk; o->offy *= kk;
                if (fabsf(o->offx) < 1.0f && fabsf(o->offy) < 1.0f) o->offx = o->offy = 0.0f;
            }
        }

        s1_opp_place(o, k);

    }
    /*
     * THE RUNNING ORDER (0x20418).  Every car has a place; the player starts
     * last and the others in grid order.  Once the race is on and the player
     * has crossed the line, each frame the first opponent found on the wrong
     * side of the player -- further on but with a worse place, or the other
     * way round -- changes places with it.  One exchange a frame; opponents
     * never change places among themselves.
     */
    if (go && g_clock_on)
        for (int k = 0; k < g_nopp; k++)
            if ((g_progress - g_opp[k].progress) * (float)(g_opp[k].rank - g_player_rank) < 0.0f) {
                int t = g_opp[k].rank; g_opp[k].rank = g_player_rank; g_player_rank = t;
                break;
            }
}
