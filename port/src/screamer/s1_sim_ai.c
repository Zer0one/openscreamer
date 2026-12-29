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
#include "screamer/s1_sim_collision.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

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
int        g_opp_car[S1_OPP_MAX];      /* the row of CARS.DTR each drives */
car_pose g_opp_pose[S1_OPP_MAX];
scene_object *g_opp_shadow[S1_OPP_MAX];
int      g_nopp;
int      g_player_rank = 1;                /* player +0x688 */
int      g_player_spl;                  /* which spline's start node is the player's place */
int      g_attack_slot;
static int g_opp_crashed;               /* OS_OPPCRASH has crashed its car */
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

#define S1_WHOLE(v) ((float)(int)(v))          /* cut, as the program cuts (0x4d7b4) */

/* 0x1d54c + 0x1e7a4: the piece's point, and the way it goes there: towards the point 0.002 further on */
static void s1_curve_at(const s1_opponent *o, const gspline *sp, float pos[2], float way[2])
{
    float A[2], B[2], C[2], on[2];
    s1_opp_piece(sp, o->node, o->half, A, B, C);
    for (int two = 0; two < 2; two++) {
        const double u = two ? (double)(float)((double)o->u + 0.002f) : o->u;
        const double first = (float)((1.0 - u) * (1.0 - u) * 0.5), last = (float)(u * u * 0.5);
        const double middle = (float)(1.0 - (first + last));
        float *to = two ? on : pos;
        to[0] = (float)(C[0] * last + A[0] * first + B[0] * middle);
        to[1] = (float)(C[1] * last + B[1] * middle + A[1] * first);
    }
    const double x = (float)((double)on[0] - pos[0]), y = (float)((double)on[1] - pos[1]);
    const double one = (float)(1.0 / sqrt(x * x + y * y));
    way[0] = (float)(x * one); way[1] = (float)(y * one);
}

/* 0x222c0: how much ground a whole piece's worth of `u` covers here */
static double s1_curve_pace(const s1_opponent *o, const gspline *sp)
{
    float A[2], B[2], C[2], by[2];
    s1_opp_piece(sp, o->node, o->half, A, B, C);
    for (int k = 0; k < 2; k++)
        by[k] = (float)(((double)A[k] - B[k] * 2.0 + C[k]) * o->u + B[k] - A[k]);
    const float len = (float)sqrt((double)by[1] * by[1] + (double)by[0] * by[0]);
    return len == 0.0f ? 1.0 : len;
}

/* 0x2269c: the heading of a direction, within one turn */
static float s1_way_heading(const float way[2])
{
    const double turn = 6.2831855f, side = (float)fabs(acos(way[0]));
    float a = (float)(way[1] > 0.0f ? side + 1.5707964f : 7.853982f - side);
    while (a < 0.0f) a = (float)(a + turn);
    while (a >= 6.2831855f) a = (float)(a - turn);
    return a;
}

/* 0x1d6ac: the push from a collision carries on for a moment and fades; three seconds after the last
   one the car drifts back to its line */
static void s1_opp_offset(s1_opponent *o)
{
    o->offx = S1_WHOLE((double)o->shove_x * o->shove * S1_DRIVE_DT + o->offx);
    o->offy = S1_WHOLE((double)o->shove_y * o->shove * S1_DRIVE_DT + o->offy);
    o->shove = (float)((double)s1_drive_damp(79) * o->shove);
    if (o->shove < 10.0f) o->shove = 0.0f;
    if (o->offx != o->offx_was || o->offy != o->offy_was) o->off_age = 0.0f;
    else {
        o->off_age = (float)((double)S1_DRIVE_DT + o->off_age);
        if (o->off_age >= 3.0f) {
            o->offx = S1_WHOLE((double)o->offx * s1_drive_damp(96));
            o->offy = S1_WHOLE((double)o->offy * s1_drive_damp(96));
        }
    }
}

/* 0x1cd34: where the car is this frame: last frame's point of its curve, pushed aside; on that road, unless it flies */
static void s1_opp_place(s1_opponent *o)
{
    s1_opp_offset(o);
    o->offx_was = o->offx; o->offy_was = o->offy;               /* 0x1ccc8 */
    o->speed_was = o->speed;
    o->x = o->at[0] + o->offx;
    o->y = o->at[1] + o->offy;
    if (!o->crash) o->z = o->ground;
    o->pitch = (float)((double)o->tilt[0] + o->tip);
    o->yaw   = (float)((double)o->heading + o->turn);
    o->roll  = (float)((double)o->tilt[1] + o->lean);
    o->shadow = o->ground - 2.0f;
    o->shown_yaw = (float)((double)o->yaw + o->spin);
}

/* 0x1ced0: the speed */
static void s1_opp_speed(s1_opponent *o, const opp_spec *sp)
{
    const int player_is_ahead = g_player_rank < o->rank;        /* (by the running order) */
    const float usual = (float)((double)sp->max_spd * o->pace);
    const float target = player_is_ahead ? (float)(((double)sp->max_spd + sp->skill) * o->pace) : usual;
    if (o->speed < target) {
        o->braking = 0;
        o->speed = (float)((double)sp->accel * S1_DRIVE_DT + o->speed);
        if (o->speed > target) o->speed = target;
    } else if (o->speed > target) {
        if (o->speed > usual) o->braking = 1;
        o->speed = (float)((double)o->speed - (double)sp->brakes * S1_DRIVE_DT);
        if (o->speed < target) o->speed = target;
    }
}

/* 0x1d2fc: that far along the curve */
static void s1_opp_advance(s1_opponent *o, const gspline *sp)
{
    float left = (float)((double)o->speed * S1_DRIVE_DT), pos[2], way[2];
    for (;;) {
        o->u = (float)(left / s1_curve_pace(o, sp) + o->u);
        if (o->u < 1.0f) break;
        o->u = 0.0f;
        if (o->half == 0) o->half = 1;
        else {
            const int next = sp->node[o->node][4];
            o->half = 0;
            o->node = next >= 0 && next < sp->n ? next : 0;
        }
        s1_curve_at(o, sp, pos, way);
        const double x = (double)pos[0] - o->at[0], y = (double)pos[1] - o->at[1];
        left = (float)(left - sqrt(y * y + x * x));
        o->at[0] = S1_WHOLE(pos[0]); o->at[1] = S1_WHOLE(pos[1]);
    }
    s1_curve_at(o, sp, pos, way);
    o->at[0] = S1_WHOLE(pos[0]); o->at[1] = S1_WHOLE(pos[1]);
    o->bend = sp->node[o->node][3];
    o->heading_was = o->heading;
    o->heading = s1_way_heading(way);
}

/*
 * 0x1df24: IN A BEND an opponent's nose turns in and its body leans a
 * little.  v = (speed x sband)^2 x (how far its heading turned this
 * frame), held to +-2 and nothing where the curve's node does not ask for it; its heading offset
 * eases to v x 0.5 (so a knock from a collision, which sets the same offset, dies away
 * towards that), and the body blocks to v x 0.02 of roll and to as much of pitch, nose
 * down -- at most 2.3 degrees.  sband is the last number of its OPPONENTS row.
 */
static void s1_opp_lean(s1_opponent *o, const opp_spec *sp)
{
    float v = 0.0f;
    if (o->bend & 1) {
        const double fast = (double)o->speed * sp->sband;
        v = (float)(fast * fast * ((double)o->heading - o->heading_was));
    }
    if (v > 2.0f) v = 2.0f;
    else if (v < -2.0f) v = -2.0f;
    s1_drive_approach(&o->spin, (float)(v * 0.5), 0x4f);
    s1_drive_approach(&o->body_roll, (float)(v * 0.02), 0x4c);
    s1_drive_approach(&o->body_pitch, (float)-fabs(v * 0.02), 0x4c);
}

/* a turning rate that dies away, and its angle */
static void s1_opp_whirl(float *angle, float *rate)
{
    *rate = (float)((double)s1_drive_damp(97) * *rate);
    *angle = (float)((double)*rate * S1_DRIVE_DT + *angle);
}

/*
 * 0x1d824: A CRASH.  Thrown up it tumbles as the player's car does, with the same numbers, turning 12 rad/s nose
 * over tail and 12 rad/s round; or it stays on the road and spins twice round, starting at 24 rad/s.
 */
static void s1_opp_crash(s1_opponent *o)
{
    if (o->crash == S1_OPP_TUMBLE_DUE) {
        o->crash = S1_OPP_TUMBLES; o->bounces = 0; o->vy = 3000.0f;
        o->tip_rate = o->turn_rate = 12.0f; o->lean_rate = 0.0f;
    } else if (o->crash == S1_OPP_SPIN_DUE) {
        o->crash = S1_OPP_SPINS; o->turn_rate = 24.0f;
    }
    if (o->crash == S1_OPP_TUMBLES) {
        o->z = S1_WHOLE((double)o->vy * S1_DRIVE_DT + o->z);
        s1_opp_whirl(&o->tip, &o->tip_rate);
        s1_opp_whirl(&o->turn, &o->turn_rate);
        s1_opp_whirl(&o->lean, &o->lean_rate);
        o->vy = (float)(o->vy - (double)S1_DRIVE_DT * 6000.0);
        if (o->z <= o->ground) {
            o->bounces++;
            o->z = o->ground;
            o->vy = (float)-(o->vy * 0.4);
            o->tip = o->turn = o->lean = 0.0f;
            o->lean_rate = (o->bounces & 1) ? -0.6f : 0.6f;
            o->tip_rate = -1.0f; o->turn_rate = 0.0f;
        }
        if (o->bounces > 3) { o->crash = 0; o->tip = o->turn = o->lean = 0.0f; }
    } else if (o->crash == S1_OPP_SPINS) {
        s1_opp_whirl(&o->turn, &o->turn_rate);
        if (o->turn >= 12.566371f) { o->turn = 0.0f; o->crash = 0; }
    }
}

/*
 * 0x1cb9c: an opponent stands on ONE point, not four wheels -- the
 * height of the drivable surface under its middle -- and is tilted
 * to that surface's slope (slope_tilt()).  No smoothing, no suspension.
 * Pushed OFF the drivable area while doing more than 3000 units/s, it is stopped dead -- and stopping dead is
 * more than the 5000 that makes it crash (s1_opponents_contact()).  This is how you
 * send one flying: shove it off the road.
 */
static void s1_opp_stand(s1_opponent *o)
{
    float z;
    if (track_under(o->at[0] + o->offx, o->at[1] + o->offy, 1, &z)) {
        o->ground = z;
        slope_tilt(o->shown_yaw, &o->tilt[0], &o->tilt[1]);
        for (int k = 0; k < 2; k++) if (o->tilt[k] < 0.0f) o->tilt[k] = (float)((double)o->tilt[k] + 6.2831855f);
    } else if (o->speed > 3000.0f) o->speed = 0.0f;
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
        if (!s1_marker_holds(m, o->x, o->y)) continue;
        o->mark_at = i;
        o->pace = m->pace; o->mk_kind = m->kind;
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

/* 0x1ce28: the two circles a car is to the others */
static void s1_opp_circles(s1_opponent *o)
{
    if (o->obj) s1_car_circles(o->obj->m, o->x, o->y, o->yaw, o->circle);
}

/* 0x1491b: on the grid, at the start node of its spline */
void s1_opponent_start(s1_opponent *o, int k)
{
    const gspline *sp = &g_opp_spl[k];
    scene_object *keep = o->obj;
    memset(o, 0, sizeof *o);
    o->obj = keep;
    o->node = sp->start;
    o->rank = k + 1;                    /* the others in grid order, the player last */
    o->pace = 1.0f;
    s1_opp_advance(o, sp);
    o->x = o->at[0]; o->y = o->at[1];   /* (the program looks for markers where the race BEFORE this one left the car) */
    s1_opp_markers(o);
    s1_opp_stand(o);
    s1_opp_place(o);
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
        if (s1_race_linked()) row = s1_race_link_car(k) < g_nspec ? s1_race_link_car(k) : 0;    /* (each player his own) */
        g_opp_car[k] = row;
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
    if (s1_race_linked()) {                      /* 0x12d08, 0x13ddc: the other players, each on the line of his number */
        g_nopp = s1_kept_get()->link.players - 1;
        g_player_spl = s1_race_link_place();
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

/*
 * THE RUNNING ORDER (0x20418).  Every car has a place; the player starts
 * last and the others in grid order.  Once the race is on and the player
 * has crossed the line, each frame the first opponent found on the wrong
 * side of the player -- further on but with a worse place, or the other
 * way round -- changes places with it.  One exchange a frame; opponents
 * never change places among themselves.
 */
static void s1_running_order(void)
{
    if (!g_race_on || !g_clock_on) return;
    for (int k = 0; k < g_nopp; k++)
        if (((double)g_progress - g_opp[k].progress) * (g_opp[k].rank - g_player_rank) < 0.0) {
            const int t = g_opp[k].rank;
            g_opp[k].rank = g_player_rank; g_player_rank = t;
            break;
        }
}

/* 0x1e2fc: is it near enough to be simulated in full?  35000 units, from the CAMERA in the program; from the player here,
   for a race must not depend on the view it is watched from.  In the introduction, which has no player, all are */
static int s1_opp_full(const s1_opponent *o)
{
    const int x = (int)g_pc.x - (int)o->x, y = (int)g_pc.y - (int)o->y;
    if (g_intro) return 1;
    if (abs(x) >= 35000 || abs(y) >= 35000) return 0;
    const int tenth_x = (int)(x * 0.1), tenth_y = (int)(y * 0.1);
    return (float)(sqrt((double)(tenth_x * tenth_x + tenth_y * tenth_y)) * 10.0) < 35000.0f;
}

/* one 1/50 s step of every opponent, up to the contacts */
void s1_opponents_step(void)
{
    if (s1_race_linked()) { s1_race_link_others(); return; }
    s1_running_order();
    g_lapped_one = 0;
    for (int k = 0; k < g_nopp; k++) {
        s1_opponent *o = &g_opp[k];
        const opp_spec *sp = &g_opp_spec[k];
        /* 0x24464: a whole lap ahead of this one */
        if ((o->mk_laps < g_laps && o->progress - (float)(o->mk_laps * 100) < g_progress - (float)(g_laps * 100))
            || g_laps - o->mk_laps > 1)
            g_lapped_one = 1;
        if (getenv("OS_OPPCRASH")) {        /* "car,seconds,kind": crash an opponent on purpose (1 tumble, 4 spin) */
            int who = 0, kind = 1; float when = 0.0f;
            sscanf(getenv("OS_OPPCRASH"), "%d,%f,%d", &who, &when, &kind);
            if (!g_opp_crashed && who == k && g_race_clock >= when) { g_opp_crashed = 1; o->crash = kind == 4 ? S1_OPP_SPIN_DUE : S1_OPP_TUMBLE_DUE; }
        }
        s1_opp_place(o);
        o->full = s1_opp_full(o);                               /* 0x1c750 */
        if (!o->crash && g_race_on) s1_opp_speed(o, sp);
        s1_opp_advance(o, &g_opp_spl[k]);
        if (o->full) s1_opp_lean(o, sp);                        /* 0x1c800 */
        s1_opp_crash(o);
        s1_opp_markers(o);                                      /* 0x1c78c */
        if (o->full) s1_opp_circles(o);
        s1_opp_stand(o);
    }
}

/* 0x1c7c0: when the player has moved and touched whom it touches, each opponent against the ones after it, and round the player */
void s1_opponents_contact(void)
{
    if (s1_race_linked()) return;
    for (int k = 0; k < g_nopp; k++) {
        s1_opponent *o = &g_opp[k];
        if (o->crash || !o->full) continue;
        s1_opponents_collide(k);
        /*
         * 0x1cffc: AN OPPONENT CRASHES when it has lost more than
         * 5000 units/s of speed in this frame (a collision did that, or the edge of the road).
         * Which of the two crashes goes by where it is.
         */
        if (o->speed_was - o->speed > 5000.0f && !getenv("OS_NOCRASH")) {
            o->crash = ((((int)o->x + (int)o->y) >> 2) & 1) ? S1_OPP_SPIN_DUE : S1_OPP_TUMBLE_DUE;
            if (getenv("OS_OPPDUMP")) printf("opponent %d %s\n", k, o->crash == S1_OPP_SPIN_DUE ? "spins" : "tumbles");
        }
        s1_opponent_overtakes(o);
    }
}

/* 0x1c83c, 0x1db28: the car as it is drawn, and its shadow, which does not tumble with it */
void s1_opponents_show(void)
{
    if (s1_race_linked()) return;                               /* (as they were told: s1_race_link_others) */
    for (int k = 0; k < g_nopp; k++) {
        s1_opponent *o = &g_opp[k];
        car_pose *pose = &g_opp_pose[k];
        scene_object *car = o->obj, *shadow = g_opp_shadow[k];
        if (!car) continue;
        car->x = o->x; car->y = o->y; car->z = o->z;
        car->yaw = o->shown_yaw; car->pitch = -o->pitch; car->roll = o->roll;           /* nose is local -Z: see s1_player_sync */
        car->phase = g_opp_livery[k] | (o->braking ? 0 : 0x4000) | (o->speed <= 4000.0f ? 0x2000 : 0);
        if (o->full) pose->env = o->mk_kind == 0 ? 0 : o->mk_kind == 1 ? 0x8000 : 0xff00;
        pose->body_pitch = o->body_pitch;
        pose->body_roll = o->body_roll;
        s1_wheels_step(pose, o->speed, 0.0f, S1_DRIVE_DT);
        if (!shadow) continue;
        const float pitch = shadow->pitch, roll = shadow->roll;
        shadow_follow(shadow, car);
        shadow->z = o->shadow + 6.0f;                           /* (4 over the road, as every car's: shadows.c) */
        if (o->crash) { shadow->pitch = pitch; shadow->roll = roll; }
    }
}

/* THE OPPONENTS' STATE (engine/state.h): each one's record but for the object it is drawn as,
   its wheels, the running order and this step's contacts */
void s1_opponents_state_list(os_state *io)
{
    for (int k = 0; k < S1_OPP_MAX; k++) {
        os_state_bytes(io, &g_opp[k], offsetof(s1_opponent, obj));
        car_pose_state_list(io, &g_opp_pose[k]);
    }
    os_state_var(io, g_opp_livery); os_state_var(io, g_opp_car);
    os_state_var(io, g_nopp); os_state_var(io, g_player_rank); os_state_var(io, g_player_spl); os_state_var(io, g_attack_slot);
    os_state_var(io, g_car_contact); os_state_var(io, g_lapped_one); os_state_var(io, g_hitcar);
    os_state_var(io, g_opp_crashed);
}
