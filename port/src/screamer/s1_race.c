/*
 * s1_race.c - the state of a race of Screamer.  Its mode, clocks and laps, the track's own
 * numbers, and starting it again.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/backdrop.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/scene.h"
#include "common/splines.h"
#include "common/track.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"
#include "screamer/s1_sound.h"

int    g_laps;
float  g_progress;      /* player +0x680: how far round the race it is, see marker_progress() */
float  g_lap_time, g_last_lap, g_best_lap;
int   g_reverse;
/* 0x21e50: every time a race is set up -- the first time, PLAY AGAIN, the
   replay, the intro -- picture and sound come up from nothing in half a
   second (0x18e34 from 0 to 1 at 2 a second); 0x21d8c takes them down the
   same way when the race is left */
float g_fade_in = 0.0f;
int   g_intro;              /* this run is the intro: a race with nobody in it (OS_INTRO) */
/* the option word 0x1d270, as the cheats leave it (OS_CHEAT): 1 / 2 the
   second / third set of props, 4 the countdown stands still, 0x10 the picture
   is mirrored (and the steering with it), 0x20 it is upside down */
int   g_cheat;
/*
 * The clocks (0x18a04, 0x19490, 0x195fc, 0x19668; build/decomp/timers.c).
 * Player +0x78c = total time and +0x794 = lap time, which only start to run
 * the first time the finish line is crossed (+0x784) -- the grid is behind
 * it.  Player +0x790 is the COUNTDOWN in the middle of the screen: 15 s at the
 * start, running from the green light, and at the line and at every
 * checkpoint -- a marker with flag 2 -- it becomes  what is left / 5 +
 * bonus_time  (TRACK_DATA in MAPnA.DTR).  At zero the engine stops pulling (flag 0x40 at
 * 0x18e19, tested by the engine 0x18da0) and the race is over once the car
 * has rolled to a stop.
 */
float  g_total_time, g_timer = 15.0f, g_bonus_time = 50.0f;
int    g_clock_on, g_time_out, g_finished, g_race_on;
int    g_final_rank, g_game_over;
struct contact g_contact;
int    g_total_laps = 3;        /* the game's option at 0x1d2ac, + 1 */
int    g_mode = 1, g_perfect, g_attack_won;
float  g_carnage_time = 20.0f;

/* TRACK_DATA in MAPnA.DTR: colour, camera_hi, bonus_time, carnage */
void track_data_load(const char *file)
{
    FILE *f = fopen(file, "r");
    if (!f) return;
    char line[256];
    int in = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, "TRACK_DATA", 10)) in = 1; continue; }
        if (*p == '*' || *p == '\r' || *p == '\n') continue;
        int colour = 0, hi = 0, bonus = 0, carnage = 0;
        int got = sscanf(p, "d%d d%d d%d d%d", &colour, &hi, &bonus, &carnage);
        if (got >= 4 && carnage > 0) g_carnage_time = (float)carnage;
        if (got >= 1 && colour >= 0 && colour < 256) g_ground_colour = colour;
        if (got >= 2 && hi > 0) g_camera_hi = (float)hi;
        if (got >= 3 && bonus > 0) g_bonus_time = (float)bonus;
        break;
    }
    fclose(f);
}
float    g_race_clock;        /* seconds since the cars were lined up */

/* line everybody up on the grid */
void race_restart(const path *r)
{
    g_race_clock = 0.0f;
    g_player_rank = g_nopp + 1;            /* 0x12c24: the player starts last ... */
    g_laps = 0; g_last_lap = 0.0f;
    g_total_time = 0.0f; g_timer = 15.0f;
    g_clock_on = g_time_out = g_finished = g_race_on = 0;
    g_final_rank = g_game_over = 0;
    g_contact.ready = 0;
    g_swoop.on = 0;
    if (getenv("OS_LAPS") && atoi(getenv("OS_LAPS")) > 0) g_total_laps = atoi(getenv("OS_LAPS"));
    if (g_mode != 1) g_total_laps = 1;
    attack_restart();
    g_perfect = 0; g_gates_done = 0;
    g_end_clock = 0.0f; g_dialog = 0; g_rpl_at = 0; g_rpl_stray = 0.0f;
    g_fade_in = 0.0f;
    if (!g_replay) { g_rpl_n = 0; g_replay_seen = 0; }
    for (int i = 0; i < g_ngate; i++) g_gate[i].done = 0;
    if (getenv("OS_TIMER")) g_timer = (float)atof(getenv("OS_TIMER"));   /* the countdown's start, for testing */
    markers_reset();
    props_reset();
    sound_restart();
    for (int k = 0; k < g_nopp; k++) {
        opponent *o = &g_opp[k];
        scene_object *keep = o->obj;
        memset(o, 0, sizeof *o);
        o->obj = keep;
        o->node = g_opp_spl[k].start;
        o->z = r->p[0][2];
        float A[2], B[2], C[2], pos[2], der[2];
        opp_piece(&g_opp_spl[k], o->node, 0, A, B, C);
        opp_curve(A, B, C, 0.0f, pos, der);
        surface_z(pos[0], pos[1], o->z, &o->z);
        o->rank = k + 1;                   /* 0x1491b: ... and the others in grid order */
        for (int it = 0; it < 12; it++) opp_place(o, k);     /* settle on the road */
    }
    /* the player: the start node of the last spline is its place on the grid */
    if (g_nopp_spl > g_player_spl && g_pobj) {
        const gspline *sp = &g_opp_spl[g_player_spl];
        const int32_t *n = sp->node[sp->start];
        float A[2], B[2], C[2], pos[2], der[2];
        opp_piece(sp, sp->start, 0, A, B, C);
        opp_curve(A, B, C, 0.0f, pos, der);
        car_spec keep = g_pc.spec;
        float wb = g_pc.wheelbase;
        drive_init(&g_pc, &keep, wb);
        g_pc.x = (float)n[1]; g_pc.y = (float)n[2];
        g_pc.yaw = atan2f(der[0], -der[1]);
        g_pc.z = r->p[0][2];
        surface_z(g_pc.x, g_pc.y, g_pc.z, &g_pc.z);
        float z, pitch, roll;
        if (car_ground(g_pobj->m, g_pc.x, g_pc.y, g_pc.z, g_pc.yaw, &z, &pitch, &roll)) {
            g_pc.z = z; g_pc.pitch = pitch; g_pc.roll = roll;
        }
        g_pat = path_nearest(r, g_pc.x, g_pc.y);
        g_chase.init = 0;
        g_pc.surface = 0.0f;
        player_sync();
    }
}
