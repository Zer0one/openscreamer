/*
 * s1_test.c - the tests of a race of Screamer: the switches that drive the car by themselves,
 * do things at a set moment and print what the race is doing.  The race's flow (s1_race.c)
 * calls each where the switch used to stand in it; none does anything without its switch.
 *
 *   OS_DRIVE_DEMO=<frames>   a simple robot driver takes the car round, at 50 pictures a second,
 *                            and the console shows speed, gear, rpm and wall hits
 *   OS_VIEW, OS_VIEWCHANGE   the view it starts in, a change of view at a picture
 *   OS_RAM, OS_CRASHAT       into a wall on purpose, a crash on purpose
 *   OS_LEANDUMP, OS_OPPDUMP  the body's lean, the others' places
 *   OS_INTRO_TEST, OS_CDTEST, OS_CYCLETEST   pictures of the intro, the CD player opened,
 *                            a race left by itself (menu -> race -> menu ...)
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/draw_report.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_menu_intro.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_test.h"
#include "engine/state.h"

/* what the switches count from one picture to the next: a part of the game's state when they
   are used (s1_test_state_list) */
static struct {
    int view_set, vc_now, ram_done, crashed, lean_n, shot_n, cycle_frames, df, worst_set;
    float worst;
} T;

/* OS_VIEW=<n> with the robot: the view it starts in; OS_VIEWCHANGE="frame,view": change view
   at that frame, to test the fly-across */
void s1_test_views(int ddemo)
{
    {
        if (ddemo && getenv("OS_VIEW") && !T.view_set) {         /* once, not every frame */
            g_view = atoi(getenv("OS_VIEW")) % S1_PLAYER_VIEWS;
            T.view_set = 1;
        }
    }
    if (ddemo && getenv("OS_VIEWCHANGE")) {
        int vc_frame = -1, vc_view = 0;
        sscanf(getenv("OS_VIEWCHANGE"), "%d,%d", &vc_frame, &vc_view);
        if (T.vc_now++ == vc_frame) s1_view_change(vc_view);
    }
}

/* the robot's hands and feet for this picture */
void s1_test_driver(const path *r, s1_drive_input *in)
{
    /* the headless test driver: aim at the road ahead, lift for bends */
    int a = (g_pat + 6) % r->count, b = (g_pat + 30) % r->count;
    float want = atan2f(r->p[a][0] - g_pc.x, -(r->p[a][1] - g_pc.y));
    float e = want - g_pc.yaw;
    while (e >  (float)M_PI) e -= 2 * (float)M_PI;
    while (e < -(float)M_PI) e += 2 * (float)M_PI;
    in->steer = e * 4.0f;
    if (in->steer > 1.0f) in->steer = 1.0f;
    if (in->steer < -1.0f) in->steer = -1.0f;
    float far = atan2f(r->p[b][0] - g_pc.x, -(r->p[b][1] - g_pc.y)) - g_pc.yaw;
    while (far >  (float)M_PI) far -= 2 * (float)M_PI;
    while (far < -(float)M_PI) far += 2 * (float)M_PI;
    float safe = 16000.0f - 30000.0f * fabsf(far);
    if (safe < 4000.0f) safe = 4000.0f;
    in->throttle = (g_pc.speed < safe) ? 1.0f : 0.0f;
    in->brake    = (g_pc.speed > safe + 1500.0f) ? 1.0f : 0.0f;
    /* OS_RAM="start,frames,steer": from sample `start`, hold the
       wheel over and the pedal down for `frames` steps -- drive
       into the wall on purpose -- then hand back to the robot.
       The wall test: how deep does the car get, does it come out. */
    if (getenv("OS_RAM")) {
        int ram_start = 0, fr = 0;
        float ram_steer = 0;
        sscanf(getenv("OS_RAM"), "%d,%d,%f", &ram_start, &fr, &ram_steer);
        if (T.ram_done < fr && g_pat >= ram_start) {
            in->steer = ram_steer; in->throttle = 1.0f; in->brake = 0.0f;
            T.ram_done++;
        }
    }
}

void s1_test_crash(void)
{
    if (getenv("OS_CRASHAT")) {     /* seconds into the race: crash on purpose */
        if (!T.crashed && g_race_clock >= (float)atof(getenv("OS_CRASHAT"))) { T.crashed = 1; s1_crash_hit(); }
    }
}

void s1_test_lean(void)
{
    if (getenv("OS_LEANDUMP") && fabsf(g_ppose.body_pitch) + fabsf(g_ppose.body_roll) > 0.0f) {
        if (T.lean_n++ % 10 == 0)
            printf("  body  %.1fs  %3.0f km/h  pitch %+5.1f deg  roll %+5.1f deg  drop %+3.0f\n",
                   g_race_clock, s1_drive_kmh(&g_pc), g_ppose.body_pitch * 57.3f,
                   g_ppose.body_roll * 57.3f, g_ppose.body_drop);
    }
}

/* 1: the intro's eight pictures are taken */
int s1_test_intro(void)
{
    if (getenv("OS_INTRO_TEST")) {       /* a picture every 2.5 s, eight of them, then stop */
        if (g_in.clock >= 1.5f + 2.5f * (float)T.shot_n) {
            char name[64];
            snprintf(name, sizeof name, "intro_%d.ppm", T.shot_n++);
            write_ppm(name);
            if (T.shot_n >= 8) return 1;
        }
    }
    return 0;
}

void s1_test_cd(void)
{
    if (getenv("OS_CDTEST") && !g_cd.on && g_race_clock > 7.0f) {      /* a test: open it, cursor on button n */
        s1_cd_open(); g_cd.sel = atoi(getenv("OS_CDTEST")) % 7; g_cd.track = 3; g_cd.changed = g_cd.track != g_song_now;
    }
}

/* 1: the race is left by itself */
int s1_test_cycle(void)
{
    if (getenv("OS_CYCLETEST")) { if (++T.cycle_frames > 90) return 1; }
    return 0;
}

/* the robot's log; 1: its frames are done */
int s1_test_log(int ddemo)
{
    if (T.df % 50 == 0 || T.df == ddemo)
        printf("drive %5.1fs  t=%4d  %3.0f km/h  gear %d  %4.0f rpm  steer %+5.1f deg"
               "  z %6.0f  pitch %+4.1f  hits %d%s\n", T.df / 50.0f, g_pat,
               s1_drive_kmh(&g_pc), g_pc.gear, g_pc.rpm, g_pc.steer * 57.3f, g_pc.z,
               g_pc.pitch * 57.3f, g_wall_hits,
               g_pc.spin ? " SPIN" : g_pc.slide > 0 ? " skid" : "");
    if (getenv("OS_OPPDUMP") && T.df % 250 == 0) {
        printf("  %5.1fs  player POS %d  ", T.df / 50.0f, g_player_rank);
        for (int k = 0; k < g_nopp; k++)
            printf(" [%d: P%d lap %d at %.2f %3.0fkm/h]", k, g_opp[k].rank, g_opp[k].mk_laps,
                   g_opp[k].progress, g_opp[k].speed * 340.0f / 21000.0f);
        printf("\n");
    }
    {
        /* how far inside the nearest wall the car's middle is */
        const scene_wall *w = nearest_wall(g_pc.x, g_pc.y);
        if (w) {
            float nx = cosf(w->angle), ny = -sinf(w->angle);
            float depth = ((g_pc.x - w->x) * nx + (g_pc.y - w->y) * ny)
                          * g_wall_in[w - g_scene->wall];
            if (!T.worst_set || depth < T.worst) { T.worst = depth; T.worst_set = 1; }
            if (T.df % 50 == 0 || T.df == ddemo)
                printf("        marker %d  slip %.2f   car is %.0f inside the nearest "
                       "wall (least so far %.0f)\n", g_mark_at, g_pc.surface,
                       depth, T.worst);
        }
    }
    if (T.df++ >= ddemo) { write_ppm("demo.ppm"); return 1; }
    return 0;
}

/* F12's list of what is on the picture: the track's pieces by name, the race's own without */
void s1_test_report(const char *ppm, const camera *cam)
{
    draw_report(ppm, cam, NULL, NULL);
}

/* THE TEST SWITCHES' STATE (engine/state.h) */
void s1_test_state_list(os_state *io)
{
    os_state_var(io, T);
}
