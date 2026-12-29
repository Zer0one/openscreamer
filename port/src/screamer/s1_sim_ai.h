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
 * A frame of the program (0x2002c) goes through its routines one after another, all
 * the cars in each, and so does s1_opponents_step(): the car is put where the LAST frame's
 * point of the curve is; then the new point is found, and the markers, the ground and the tilt go by
 * that.  The contacts come when the player has moved and stands (s1_opponents_contact()),
 * and only then is the car shown (s1_opponents_show()).
 *
 * Places, offsets and heights are whole numbers, kept in floats as the player's are.
 */
#define S1_OPP_MAX 9

enum { S1_OPP_TUMBLES = 1, S1_OPP_TUMBLE_DUE, S1_OPP_SPIN_DUE, S1_OPP_SPINS };       /* +0x2f8 */

typedef struct {
    int   node, half;       /* +0x24c, +0x254  which piece of its curve */
    float u;                /* +0x250  0..1 along that piece */
    float at[2];            /* +0x258, +0x260  the point there */
    int   bend;             /* +0x25c  the node's flags; 1: the car leans in this bend */
    float heading, heading_was;     /* +0x27c, +0x280  the curve's direction there */
    float speed, speed_was; /* +0x418, +0x178 */
    int   braking;          /* +0x2c0  the brake lights */
    float offx, offy;       /* +0x454, +0x45c  pushed aside by a collision */
    float offx_was, offy_was;        /* +0x160, +0x168 */
    float off_age;          /* +0x46c  how long since it was pushed */
    float shove, shove_x, shove_y;   /* +0x450, +0x460, +0x468  still being pushed */
    float ground, tilt[2];  /* +0x238, +0x23c, +0x244  the road under the new point, and the tilt to it (nose up, left side up) */
    /* crashing: thrown up and tumbling, or spinning round twice on the road */
    int   crash, bounces;   /* +0x2f8, +0x300 */
    float vy, tip, turn, lean, tip_rate, turn_rate, lean_rate;       /* +0x2fc, +0x314.., +0x304.. */
    /* where it is, as the others meet it and as it is shown */
    float x, y, z;          /* +0x498, +0x4a0, +0x49c */
    float pitch, yaw, roll; /* +0x4a4, +0x4a8, +0x4ac */
    float spin;             /* +0x4c8  knocked round: added to its heading, then eases back */
    float shown_yaw;        /* +0x4bc */
    float shadow;           /* +0x2c4  the shadow's height */
    float body_pitch, body_roll;     /* +0x4b0, +0x4b8  the body's lean in a bend */
    float circle[2][2];     /* +0x434, +0x440  its two circles */
    int   full;             /* +0x414  near enough to lean, touch and overtake */
    int   mark_at;          /* +0x320  marker last reached: how far it has got */
    float pace;             /* +0x3fc  that marker's PACE */
    int   mk_kind;          /* +0x3f4  and its kind */
    int   mk_count, mk_laps;         /* +0x324, +0x40c  markers passed this lap, laps done */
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
extern car_pose g_opp_pose[S1_OPP_MAX];
extern scene_object *g_opp_shadow[S1_OPP_MAX];
extern int g_player_rank;
extern int g_player_spl;
extern int g_attack_slot;
extern int g_car_contact, g_lapped_one;
extern float g_hitcar;

int s1_difficulty(void);
void s1_opp_piece(const gspline *sp, int node, int half, float A[2], float B[2], float C[2]);
void s1_opponent_start(s1_opponent *o, int k);
void s1_opp_assign_cars(void);
extern int g_opp_car[S1_OPP_MAX];
void s1_opponents_init(const path *r, const char *data, int track);
void s1_opponents_step(void);
void s1_opponents_contact(void);
void s1_opponents_show(void);

struct os_state;
void s1_opponents_state_list(struct os_state *io);   /* the opponents' part of Screamer's state (engine/state.h) */

#endif
