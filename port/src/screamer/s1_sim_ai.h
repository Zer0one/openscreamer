/* s1_sim_ai.h - the opponents: see s1_sim_ai.c */
#ifndef OPENSCREAMER_S1_SIM_AI_H
#define OPENSCREAMER_S1_SIM_AI_H

#include "common/path.h"
#include "common/scene.h"
#include "common/splines.h"
#include "screamer/s1_sim_markers.h"

/* -------------------------------------------------------------- opponents */

/*
 * THE OTHER NINE CARS, from the game (frame 0x2002f calls 0x1cd34, 0x1c750,
 * 0x1c800, 0x1c78c, 0x1c7c0, 0x1c83c on each 0x590-byte record at 0x10ab4;
 * build/decomp/opponent.c).
 *
 * MAPnOPP.SPL holds TEN splines, not one: `int count, int start_node, count x
 * 56 bytes`, ten times over.  Opponent k drives spline k; the tenth is the
 * player's.  Each spline's start node is that car's place on the GRID -- two
 * columns, the player last.
 *
 * The curve (0x1d54c + 0x1e7a4) is a uniform quadratic B-spline over the
 * nodes' HANDLES, two pieces per node:
 *     piece 0:  node.in,  node.out, next.in
 *     piece 1:  node.out, next.in,  next.out
 *     point(u) = A*(1-u)^2/2 + C*u^2/2 + B*(the rest)
 * (the node's own point is not on it; it is only the grid position).
 *
 * An opponent does not steer or skid.  It has a speed (0x1ced0):
 *     target = max_spd * PACE of the marker stretch it is in
 *              (+ `skill` if the player is ahead of it -- that is the catch-up)
 *     below target: speed += accel * dt     above: speed -= brakes * dt
 * and each frame it moves that far along its curve (0x1d2fc).  Its position
 * is the curve's point plus a sideways offset that collisions give it and
 * that drains away after three seconds (0x1d6ac).  max_spd, accel, brakes,
 * skill are the nine rows of OPPONENTS in MAPnA.DTR.
 *
 * Contact between cars is the game's too (s1_cars_collide, below), and so are
 * how a car stands on the road (0x1cb9c: one point, track_under) and the
 * running order (0x20418, at the end of s1_opponents_step).
 */
#define S1_OPP_MAX 9

typedef struct {
    int   node, half;       /* which piece of its curve */
    float u;                /* 0..1 along that piece */
    float speed;
    float offx, offy;       /* pushed aside by a collision */
    float off_age;
    float shove, shove_x, shove_y;   /* still being pushed (+0x450, +0x460/468) */
    float spin;             /* knocked round: added to its heading, then eases back (+0x4c8) */
    /* crashing (+0x2f8): 1 tumbling, 4 spinning round twice */
    int   crash, bounces;
    float vy, up, tip, turn, lean, tip_rate, turn_rate, lean_rate, prev_speed;
    float prev_yaw, body;   /* for the lean in bends (0x1df24) */
    float x, y, z, yaw, pitch, roll;
    int   mark_at;          /* marker last reached (+0x320): PACE, and how far it has got */
    int   mk_count, mk_laps;             /* markers passed this lap (+0x324), laps done (+0x40c) */
    unsigned char mk_seen[S1_MARKERS_MAX];  /* +0x328 */
    float progress;         /* +0x408, see s1_marker_progress() */
    int   rank;             /* +0x410: its place in the running order */
    scene_object *obj;
} s1_opponent;
#define S1_RACE_HOLD 6.0f               /* held until the green light (0x20d45), then go */

extern gspline g_opp_spl[S1_OPP_MAX + 1];
extern int g_nopp_spl;
extern s1_opponent g_opp[S1_OPP_MAX];
extern int g_nopp;
extern int g_player_rank;
extern int g_player_spl;
extern int g_attack_slot;
extern int g_car_contact, g_lapped_one;
extern float g_hitcar;

int s1_difficulty(void);
void s1_opp_piece(const gspline *sp, int node, int half, float A[2], float B[2], float C[2]);
void s1_opp_place(s1_opponent *o, int k);
void s1_opp_assign_cars(void);
void s1_opponents_init(const path *r, const char *data, int track);
void s1_opponents_step(const path *r);

#endif
