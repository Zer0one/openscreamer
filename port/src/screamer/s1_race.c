/*
 * s1_race.c - a race of Screamer.  Its state -- mode, clocks and laps, the track's own
 * numbers -- and starting it again; and at the end of the file the race's flow, one picture
 * after another until it is left.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/flow.h"
#include "engine/keys.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/controls.h"
#include "host/frame.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/backdrop.h"
#include "common/between.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/splines.h"
#include "common/text.h"
#include "common/track.h"
#include "common/track_test.h"
#include "common/view.h"
#include "common/viewer.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_draw_smoke.h"
#include "screamer/s1_draw_world.h"
#include "screamer/s1_hud.h"
#include "screamer/s1_hud_cockpit.h"
#include "screamer/s1_menu_intro.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_race_setup.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "screamer/s1_test.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"
#include "screamer/s1_sound.h"
#include "engine/state.h"

int    g_laps;
float  g_progress;      /* player +0x680: how far round the race it is, see s1_marker_progress() */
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
void s1_track_data_load(const char *file)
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
void s1_race_restart(const path *r)
{
    g_race_clock = 0.0f;
    g_player_rank = g_nopp + 1;            /* 0x12c24: the player starts last ... */
    if (s1_race_linked()) g_player_rank = s1_race_link_place() + 1;      /* 0x12d1b */
    g_laps = 0; g_last_lap = 0.0f;
    g_total_time = 0.0f; g_timer = 15.0f;
    g_clock_on = g_time_out = g_finished = g_race_on = 0;
    g_final_rank = g_game_over = 0;
    g_contact.ready = 0;
    g_swoop.on = 0;
    between_cut();
    if (s1_race_order_now()->laps > 0) g_total_laps = s1_race_order_now()->laps;
    if (g_mode != 1) g_total_laps = 1;
    s1_attack_restart();
    g_perfect = 0; g_gates_done = 0;
    g_end_clock = 0.0f; g_dialog = 0; g_rpl_at = 0; g_rpl_stray = 0.0f;
    g_fade_in = 0.0f;
    if (!g_replay) { g_rpl_n = 0; g_replay_seen = 0; }
    for (int i = 0; i < g_ngate; i++) g_gate[i].done = 0;
    if (getenv("OS_TIMER")) g_timer = (float)atof(getenv("OS_TIMER"));   /* the countdown's start, for testing */
    s1_markers_reset();
    s1_props_reset();
    s1_sound_restart();
    if (!s1_race_linked())                  /* (the players tell where they stand) */
        for (int k = 0; k < g_nopp; k++) s1_opponent_start(&g_opp[k], k);
    s1_opponents_show();
    /* the player: the start node of the last spline is its place on the grid */
    if (g_nopp_spl > g_player_spl && g_pobj) {
        const gspline *sp = &g_opp_spl[g_player_spl];
        const int32_t *n = sp->node[sp->start];
        s1_car_spec keep = g_pc.spec;
        float wb = g_pc.wheelbase, rear = g_pc.axle_rear;
        s1_drive_init(&g_pc, &keep, wb, rear);
        g_pc.x = (float)n[1]; g_pc.y = (float)n[2];
        const scene_dir *d = nearest_dir(g_pc.x, g_pc.y);        /* 0x13ded: along the road there */
        if (d) g_pc.yaw = d->angle;
        s1_player_stand(r->p[0][2]);
        g_pat = path_nearest(r, g_pc.x, g_pc.y);
        g_chase.init = 0;
        g_pc.surface = 0.0f;
        s1_player_sync();
    }
}

/*
 * THE RACE'S FLOW.  A track on the command line (s1_engine.c) is made ready (s1_race_setup.c)
 * and then shown a picture after another: the keys, the race's steps for the time that went
 * by -- 50 a second, or 30 (s1_race_rate) -- the camera, the picture and the screens over it.  The intro is such a
 * race with nobody in it.  Without the cars (OS_NOCARS, or no scene) it is the look round the
 * track (common/viewer.c), which is also what the developer's switch adds to a race.
 */

static int shot;                /* which camera had the last picture (common/between.h): 0 the car's own */
static int beside;              /* the trackside camera had the last picture (s1_race_camera) */

/* what the flow keeps from one picture to the next */
static struct {
    path *r;                    /* the lap's path */
    int track;
    int records_ok;             /* this race's laps count as records */
    int running;
    float phys_acc;             /* time the race's steps have not had yet */
    int halfway;                /* ... its turn waits for the others: 1 in the last step, 2 over the CD player; */
    float dt;                   /* ... that turn's time */
    float told;                 /* the network game: since the others were told, with the CD player open */
    int shift_key;              /* a gear change asked for, until a step takes it */
    int stage;                  /* where the flow's step goes on (s1_race_flow) */
    const s1_race_order *order; /* what this race was told */
    s1_race_result result;      /* ... and what it leaves for the menu */
    sky sk;
    viewer v;
} run;

/* a key; 1: the race is left */
static int s1_race_key(viewer *v, int k)
{
    path *r = run.r;
    if (g_cd.on && k != OS_KEY_F12) { s1_cd_key(k); if (k == OS_KEY_F5) fps_toggle(); return 0; }
    if (g_intro) {                       /* 0x211d0: ESC, ENTER or SPACE ends it (and accelerate, below) */
        if (k == OS_KEY_ESCAPE || k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) g_in.st |= 2;
        if (k == OS_KEY_F12) { write_ppm("intro.ppm"); printf("saved intro.ppm\n"); }
        if (k == OS_KEY_F5) fps_toggle();
        return 0;
    }
    if (viewer_key_hidden(k)) return 0;
    /* the end screen's five seconds take no ESC, P, M nor BACKSPACE (0x211d0: the race is over);
       the replay after them does */
    if ((g_finished || g_game_over) && !g_replay && !g_dialog && v->mode == VIEWER_DRIVE
        && (k == OS_KEY_ESCAPE || k == 'p' || k == OS_KEY_PAUSE || k == 'm' || k == OS_KEY_BACKSPACE)) return 0;
    switch (k) {
    case OS_KEY_ESCAPE:
        if (viewer_mouse_free(v)) { }
        else if (g_replay) g_rpl_at = g_rpl_n;                /* skip the replay */
        else if (s1_race_linked()) return 1;                  /* 0x21234: at once */
        /* 0x1fe86: leaving a race is answered with PLAY AGAIN? over the
           darkened picture, in every mode but the network game -- the
           championship too, when the race was left or lost on time.
           ESC on the question itself is NO. */
        else if (v->mode == VIEWER_DRIVE && !g_dialog && !getenv("OS_DRIVE_DEMO")) { g_dialog = 1; g_dialog_sel = 0; }
        else return 1;
        break;
    /* 0x211d0: the radar's key -- 24, 48, 72, off, and round again */
    case 'm':   g_cfg.radar = (g_cfg.radar + 1) & 3; break;
    case 'n':   if (v->mode == VIEWER_DRIVE) s1_player_car(r, g_spec_now + 1); break;
    case OS_KEY_BACKSPACE:
        if (v->mode == VIEWER_DRIVE && !g_replay) g_reset_key = 1;     /* done in the next step, so the replay has it */
        break;
    case OS_KEY_RETURN:
        /* in the championship a race is run once: ENTER leaves it when it is over */
        if (g_dialog) {                  /* YES: the race again.  NO: leave */
            if (g_dialog_sel == 0) {
                if (run.records_ok) s1_records_enter(run.track);        /* 0x1febf */
                g_replay = 0; g_replay_seen = 0; s1_view_start(); s1_race_restart(r);
            }
            else return 1;
        }
        /* (a finished championship race leaves by itself after the end
           screen's five seconds; one that ran out of time gets the question) */
        else if (g_replay) { g_rpl_at = g_rpl_n; }            /* skip the rest of the replay */
        /* ENTER does nothing else in a race.  It once restarted it (a
           testing key of the port's), then skipped the end screen; in the
           original the five seconds of the end screen cannot be cut short
           (Danik, 2026-10-09; 0x21048 only counts them down). */
        break;
    case 'p':
        if (v->mode == VIEWER_DRIVE && !g_dialog) s1_cd_open();     /* 0x211d0: over the replay too */
        else v->paused = !v->paused;
        break;
    case OS_KEY_PAUSE:                     /* (START, and the keyboard's Pause: the CD player, over the still race) */
        if (v->mode == VIEWER_DRIVE && !g_dialog && !g_replay && !g_finished && !g_game_over) s1_cd_open();
        break;
    case OS_KEY_UP:
        if (g_dialog) { g_dialog_sel = 0; snd_play(SND_CLICK); }
        viewer_key(v, k);
        break;
    case OS_KEY_DOWN:
        if (g_dialog) { g_dialog_sel = 1; snd_play(SND_CLICK); }
        viewer_key(v, k);
        break;
    case 'c':
        if (g_replay) {                  /* trackside, then the four driving views */
            g_rpl_view = g_rpl_view == S1_PLAYER_VIEWS - 1 ? -1 : s1_view_next(g_rpl_view);
            if (g_rpl_view >= 0) s1_view_change(g_rpl_view);
        }
        else if (v->mode == VIEWER_DRIVE) {
            s1_view_choose(s1_view_next(s1_view_now()));
        }
        break;
    case OS_KEY_F5:  fps_toggle(); break;
    case OS_KEY_F1: case OS_KEY_F2: case OS_KEY_F3: case OS_KEY_F4:
        if (v->mode == VIEWER_DRIVE) s1_view_choose((k - OS_KEY_F1) % S1_PLAYER_VIEWS);
        break;
    case OS_KEY_F11: host_full_screen(); break;
    case OS_KEY_F12: viewer_shot(v, s1_test_report); break;
    default: viewer_key(v, k); break;
    }
    return 0;
}

/* one step of the race, once it is known what the player holds */
static void s1_race_step_car(const s1_drive_input *in)
{
    s1_drive_step(&g_pc, in);
    /* 0x15b9c: the springs, the skid, the start with spinning wheels or the crash, the spin, the smoke */
    if (g_pobj && g_pobj->m && !getenv("OS_NOLEAN")) s1_suspension_step(&g_ppose, &g_pc, g_pobj->m);
    const int launch = g_pc.launch, skid = s1_drive_skid(&g_pc);
    if (skid || getenv("OS_SMOKETEST")) s1_smoke_puff();
    if (skid || !launch) g_skidding = skid;       /* (0x18112: a start's noise stays until its state is over) */
    if (s1_drive_launch(&g_pc)) { g_skidding = 1; s1_smoke_puff(); }
    s1_crash_step(g_step);
    s1_drive_spin(&g_pc);
    s1_smoke_step();
}

/* ... and all the rest of it.  (In the network game the others tell where they are in between: 0x20213.) */
static void s1_race_step_rest(const path *r)
{
    s1_opponents_step();
    s1_player_env(r);
    s1_props_step();
    s1_opponents_contact();
    s1_opponents_show();
    s1_anims_step();
    s1_dash_step();
    s1_sound_step();
    s1_rumble_step(g_step);
    s1_test_lean();                  /* (OS_LEANDUMP) */
    s1_wheels_step(&g_ppose, g_pc.speed,
                g_pc.steer_max > 0.0f ? g_pc.steer / g_pc.steer_max : 0.0f, g_step);
    s1_camera_step();
}

/*
 * HOW LONG THE NEXT STEP IS (host/settings.h, screamer_physics).  A replay's is as it was recorded; linked
 * machines have that of the one that started the game; the race of the intro, which nobody drives, is of 50.
 */
static void s1_race_rate(void)
{
    s1_drive_rate(g_intro ? 50 : g_replay && g_rpl_at < g_rpl_n ? (g_rec[g_rpl_at].reset & S1_REPLAY_THIRD ? 30 : 50)
                  : s1_race_linked() ? s1_race_link_physics() : screamer_physics());
}

/*
 * WHERE THE PICTURES ARE NOT THE STEPS, at Frame Rate 60 or with steps of a thirtieth, the race has its
 * steps as ever, and each picture is drawn between the last two of them (common/between.h), as far on
 * as the time the steps have not had yet.  (At 30 too: a step and a picture are as long there, but a
 * picture that comes a hair early would have none, and the next one two.)
 */
static int s1_between(void)
{
    return (host_frame_rate_now() == HOST_RATE_FAST || g_step != 0.02f) && !g_dialog && !g_cd.on;     /* (those are over a still picture) */
}

static void s1_race_camera(viewer *v);
static int s1_race_picture(float dt);

static void s1_between_keep(void)
{
    camera view;
    s1_race_camera(&run.v);
    viewer_view(&run.v, &view);
    /* (a chase camera begins with the first step after its car was put down) */
    between_keep((g_intro ? g_in.cam_ok : g_chase.init) ? &view : NULL, shot);
}

/* the race for the time that went by: what the player holds, then its steps.  0: a network game waits
   for the others in the middle of the last one (run.halfway) */
static int s1_race_drive(float dt, int autopilot)
{
    path *r = run.r;
    s1_drive_input in = { 0 };
    /* 0x24d40: the six controls, from the keys of CONTROLS.CFG and the game controller */
    controls_state ct;
    controls_read(0, &g_player[0], &ct);
    in.throttle = ct.throttle;
    in.brake    = ct.brake;
    in.steer    = ct.steer;
    int in_analog = (ct.steer_analog ? 2 : 0) | (ct.brake_analog ? 4 : 0);
    if (ct.shift) run.shift_key = ct.shift;
    if (g_intro && ct.throttle != 0.0f) g_in.st |= 2;        /* 0x211ff: accelerate ends the attract race too */
    if (autopilot) in_analog = 0;
    if (g_cheat & 0x10) in.steer = -in.steer;                /* 0x1631c: mirrored picture, mirrored wheel */
    if (autopilot) s1_test_driver(r, &in);
    run.phys_acc += dt;
    s1_race_rate();
    const int linked = s1_race_linked(), early = linked && s1_race_link_early(), steps = run.phys_acc >= g_step;
    if (g_dialog || g_cd.on) run.phys_acc = 0.0f;       /* the question, and the CD player, are over a still picture */
    for (; run.phys_acc >= g_step; s1_race_rate()) {
        run.phys_acc -= g_step;
        if (s1_between()) s1_between_keep(); else between_cut();
        if (g_intro) {                   /* 0x2780c: only the others, the scenery and the credits */
            g_race_clock += g_step;
            g_race_on = (g_race_clock >= S1_RACE_HOLD);
            s1_opponents_step();
            s1_opponents_show();
            s1_props_step();
            s1_anims_step();
            s1_intro_step(g_step);
            if (g_in.st == 4) run.running = 0;
            continue;
        }
        in.shift = run.shift_key; run.shift_key = 0;
        if (!g_rec) g_rec = calloc(S1_REPLAY_MAX, sizeof *g_rec);
        if (g_replay) {                  /* 0x22e74: the controls come from the recording */
            if (g_rpl_at >= g_rpl_n) {   /* ... until it runs out: 0x22dd8 */
                g_replay = 0; g_replay_seen = 1; g_dialog = 1; g_dialog_sel = 0;
                if (g_rpl_file) { g_dialog = 0; run.running = 0; }
                if (getenv("OS_REPLAYCHECK"))
                    printf("replay: %d steps, strayed at most %.1f units from the race\n", g_rpl_n, g_rpl_stray);
                run.phys_acc = 0.0f;
                break;
            }
            in = g_rec[g_rpl_at].in;
            in_analog = g_rec[g_rpl_at].reset & 6;
            if (g_rec[g_rpl_at].reset & 1) s1_player_reset(r, g_pat);
            float stray = hypotf(g_pc.x - g_rec[g_rpl_at].x, g_pc.y - g_rec[g_rpl_at].y);
            if (stray > g_rpl_stray) g_rpl_stray = stray;
            g_rpl_at++;
        } else if (g_rpl_n < S1_REPLAY_MAX) {                         /* 0x22f34 */
            g_rec[g_rpl_n].in = in;
            g_rec[g_rpl_n].x = g_pc.x; g_rec[g_rpl_n].y = g_pc.y;
            g_rec[g_rpl_n].reset = g_reset_key | in_analog | (g_step != 0.02f ? S1_REPLAY_THIRD : 0);
            g_rpl_n++;
            if (g_reset_key) s1_player_reset(r, g_pat);
            g_reset_key = 0;
        } else if (g_reset_key) { s1_player_reset(r, g_pat); g_reset_key = 0; }
        /* 0x21048 + 0x1fd64: five seconds of the end screen, then the
           replay of a finished normal race, then the question */
        if ((g_finished || g_game_over) && !g_replay
            && (!autopilot || linked || getenv("OS_REPLAYCHECK"))) {
            g_end_clock += g_step;
            if (linked) {                    /* 0x21112: whoever came in waits for those on their way; out of time, he goes */
                if (g_end_clock >= 5.0f && (!g_finished || s1_race_link_over())) run.running = 0;
            } else if (g_end_clock >= 5.0f && s1_race_order_now()->championship && g_finished) {
                run.running = 0;             /* 0x1fe86: the championship goes straight on to its standings */
                run.phys_acc = 0.0f;
                break;
            } else if (g_end_clock >= 5.0f) {
                if (g_mode == 1 && g_finished && !g_replay_seen && !getenv("OS_NOREPLAY")) {
                    g_replay = 1; g_rpl_view = -1;
                    s1_race_restart(r);
                } else { g_dialog = 1; g_dialog_sel = 0; }
                run.phys_acc = 0.0f;
                break;
            }
        }
        g_race_clock += g_step;
        g_race_on = (g_race_clock >= S1_RACE_HOLD);
        g_pc.waiting = !g_race_on;       /* the pedal still works: it revs the engine (s1_sim_drive.c) */
        if (g_time_out && !getenv("OS_NOTIMER")) {
            in.throttle = 0.0f;
            /* 0x18a04: out of time AND stopped = the race is over */
            if (g_pc.speed < 1.0f) g_game_over = 1;
        }
        if (g_finished || g_game_over) { in.throttle = 0.0f; in.brake = 0.4f; }
        s1_test_crash();                 /* (OS_CRASHAT) */
        g_pc.analog = in_analog;
        g_pc.crashed = g_crash.on;
        g_pc.time_out = g_time_out && !getenv("OS_NOTIMER");      /* the car rolls out and brakes by itself */
        if (linked) s1_race_link_step(run.phys_acc < g_step);
        s1_race_step_car(&in);
        if (linked && !early && run.phys_acc < g_step && !s1_race_link_meet()) { run.halfway = 1; return 0; }
        s1_race_step_rest(r);
    }
    if (linked && !early && g_cd.on) {   /* 0x213de: over the CD player the others are told every half second, */
        run.told += dt;                  /* and have no more pictures than that; corrected, they are told at every picture */
        if (run.told >= 0.5f) {
            run.told = 0.0f;
            if (!s1_race_link_meet()) { run.halfway = 2; return 0; }
        }
    } else if (early && (steps || g_cd.on)) s1_race_link_say();
    return 1;
}

/* where the picture is taken from */
static void s1_race_camera(viewer *v)
{
    s1_chase_camera(&v->cam);
    if (g_intro && g_in.cam_ok) { v->cam = g_in.view; g_hide = g_pobj; g_vh = FB_H; }
    /* the race is over: the game's trackside camera, the car in view.  The camera flies there
       from the view in use, as for any other change (0x19c04); a replay cuts to it (0x19cbe) */
    camera side;
    int post = 0;
    shot = g_intro ? s1_intro_shot() : 0;
    if (!((g_finished || g_game_over || (g_replay && g_rpl_view < 0)) && !getenv("OS_NOTRACKSIDE")
        && s1_trackside_camera(&side, &post))) beside = 0;
    else {
        shot = post + 1;
        if (!beside && !g_replay) { camera from; s1_view_pose(&from); s1_swoop_start(&from, &side); between_flight(shot); }
        beside = 1;
        v->cam = side;
        if (!g_replay) s1_swoop_add(&v->cam);
        g_hide = NULL;
        g_vh = FB_H;                    /* row 3 is a full-height view */
        g_cy = 0.65f * FB_H;
    }
    if (g_dialog) { g_vh = FB_H; g_cy = EYE_LINE * (float)FB_H; }      /* 0x219fb: the whole height, from the cockpit too */
    v->t = (float)g_pat;
}

/* the screens over the picture; 1: the run ends here (a test) */
static int s1_race_screens(const viewer *v, float dt)
{
    int end = 0;
    if (g_intro) {
        s1_intro_draw();
        end = s1_test_intro();           /* (OS_INTRO_TEST) */
    }
    else if (v->mode == VIEWER_DRIVE && g_dialog) { }      /* 0x219d0 draws the track again by itself, without the race's screen */
    else if (v->mode == VIEWER_DRIVE && !v->overhead && !getenv("OS_NOHUD"))
        /* 0x19c23, 0x1a11c: the instruments of the outside views stay on while the camera flies,
           the dashboard waits until it is there; the trackside view has neither */
        s1_hud_draw(g_swoop.on ? 2 : !(g_finished || g_game_over));
    if (g_dialog) s1_dialog_draw((int)((uint32_t)host_ms() / 10));      /* (the game's clock: 1/100 s) */
    s1_test_cd();                        /* (OS_CDTEST) */
    if (g_cd.on) s1_cd_draw(dt);
    return end;
}

/* a picture of the race; 0: the race ends without one; 2: a network game waits, the last one stays */
static int s1_race_turn(void)
{
    viewer *v = &run.v;
    if (run.halfway) {                   /* (what is left of the turn that waited) */
        if (!s1_race_link_meet()) return 2;
        if (run.halfway == 1) s1_race_step_rest(run.r);
        run.halfway = 0;
        s1_race_camera(v);
        return s1_race_picture(run.dt);
    }
    float dt = frame_time();

    viewer_picture(v);
    /* OS_DRIVE_DEMO=<frames>: a simple robot driver takes the car round and the console
       shows speed, gear, rpm and wall hits (s1_test.c).  Run it with SDL_VIDEODRIVER=dummy. */
    const int ddemo = getenv("OS_DRIVE_DEMO") ? atoi(getenv("OS_DRIVE_DEMO")) : 0;
    const int autopilot = ((ddemo != 0) && !getenv("OS_PADTEST")) || (s1_race_linked() && getenv("OS_ROBOT"));   /* OS_PADTEST: a pretended controller drives (controls.c) */
    s1_test_views(ddemo);
    if (ddemo) dt = 1.0f / 50.0f;
    dt = frame_bench(dt, &g_fade_in);
    dt = viewer_walk_test(v, dt);
    /* the controller's buttons are the car's while it is being driven, the menus' otherwise */
    {
        controls_menu_mode(v->mode != VIEWER_DRIVE || g_dialog || g_replay || g_intro || g_cd.on || g_finished || g_game_over);
        /* START pauses a race and resumes it (Danik, 2026-10-17): the CD player (its P, over
           the still race) -- and out of it again wherever its cursor is.  SELECT does not
           pause: it asks whether to leave (ESC) */
        const int s1_racing = v->mode == VIEWER_DRIVE && !g_dialog && !g_replay && !g_intro && !g_finished && !g_game_over;
        if (s1_racing || g_cd.on) controls_start_back(OS_KEY_PAUSE, OS_KEY_ESCAPE);
        else controls_start_back(OS_KEY_RETURN, OS_KEY_ESCAPE);
    }
    os_event ev;
    while (host_poll(&ev)) {
        if (ev.type == OS_EVENT_QUIT) { run.running = 0; g_window_closed = 1; }
        viewer_event(v, &ev);
        held_key_event(&g_cd.held, &ev);
        if (ev.type != OS_EVENT_KEY_DOWN || (ev.repeat && v->mode == VIEWER_DRIVE)) continue;      /* (the CD player repeats by itself) */
        if (s1_race_key(v, ev.key)) run.running = 0;
    }
    if (s1_race_linked() && s1_race_link_robot_leaves() && s1_race_key(v, OS_KEY_ESCAPE)) run.running = 0;
    viewer_keys(v, dt);
    if (v->changed) { g_chase.init = 0; g_swoop.on = 0; between_cut(); }

    if (v->mode == VIEWER_DRIVE) {
        run.dt = dt;
        if (!s1_race_drive(dt, autopilot)) return 2;
        s1_race_camera(v);
    } else viewer_move(v, dt);
    return s1_race_picture(dt);
}

/* ... the picture of it */
static int s1_race_picture(float dt)
{
    viewer *v = &run.v;
    const int ddemo = getenv("OS_DRIVE_DEMO") ? atoi(getenv("OS_DRIVE_DEMO")) : 0;
    camera view;
    viewer_view(v, &view);

    if (frame_title_turn()) {
        char title[160];
        if (v->mode == VIEWER_DRIVE)
            snprintf(title, sizeof title,
                     "OpenScreamer   %s   %3.0f km/h   gear %d   %4.0f rpm   POS %d/%d"
                     "   lap %d  %.1f s  (last %.2f, best %.2f)   %s%s   t=%d",
                     g_race_clock < S1_RACE_HOLD ? "GET READY" : "DRIVE",
                     s1_drive_kmh(&g_pc), g_pc.gear, g_pc.rpm,
                     g_player_rank, g_nopp + 1,
                     g_laps + 1, g_lap_time, g_last_lap, g_best_lap,
                     g_pc.spec.name,
                     g_pc.spin ? "  SPIN" : g_pc.slide > 0 ? "  skid" : "",
                     g_pat);
        else viewer_title(v, title, sizeof title);
        host_title(title);
    }

    /* the animation clock (0x1fcc4): 0.3 a second, wrapping at 1 */
    if (!g_dialog && !g_cd.on) g_anim_time += dt * 0.3f;     /* (the question and the CD player are over a still picture) */
    if (g_anim_time >= 1.0f) g_anim_time -= 1.0f;
    g_anim_clock = (int)(g_anim_time * 65535.0f);
    mesh_animate_all(g_anim_clock);
    s1_smoke_dump();
    if (v->mode == VIEWER_DRIVE && s1_between()) {
        const float part = run.phys_acc / g_step;
        view = between_view(&view, shot, part);
        between_show(part);
    }
    s1_render_race(&view, &run.sk);
    between_back();
    /* the trackside view has no instruments (overlay 0 in the view table) */
    /* 0x1ffec: the whole picture is turned over before the instruments go on */
    picture_turn(g_cheat & 0x10, g_cheat & 0x20);
    if (getenv("OS_MENULOG"))                        /* a test: where the race stands as each picture shows it */
        printf("race %u over %d %d end %.1f replay %d at %d question %d %d radar %d view %d %d cd %d\n", (unsigned)host_ms(), g_finished, g_game_over,
               g_end_clock, g_replay, g_rpl_at, g_dialog, g_dialog_sel, s1_radar_zoom(), g_view, g_rpl_view, g_cd.on);
    if (s1_race_screens(v, dt)) run.running = 0;
    if (s1_test_cycle()) run.running = 0;            /* (OS_CYCLETEST) */
    if (!g_intro && !g_cd.on) frame_fade_in(&g_fade_in, dt);
    rumble_show(!g_replay && !g_intro && !g_finished && !g_game_over && !g_dialog && !g_cd.on, 0);
    fps_draw();
    if (ddemo && s1_test_log(ddemo)) return 0;
    if (viewer_walk_test_done(v)) return 0;
    if (frame_shots()) run.running = 0;
    if (!run.running) picture_stands();      /* (the race's last picture: the half second of S1_RACE_FADE darkens it) */
    frame_picture();
    return 1;
}

/* the race is over: its result for the menu, if that asked for it */
static void s1_race_close(void)
{
    host_mouse_capture(0);
    /* (the window stays for the next part) */
    snd_close();
    /* started from the menu and left with ESC (not by closing the window): back to it */
    if (run.order->from_menu && !g_window_closed && !getenv("OS_DRIVE_DEMO") && !getenv("OS_DEMO")) {
        s1_race_result result = run.result;
        if (run.order->championship && (g_finished || g_game_over)) {      /* 0x29acc: nothing is recorded for a race that was left */
            result.there = 1;
            result.rank = g_final_rank ? g_final_rank : g_player_rank;
            result.time = g_total_time;
            result.over = g_game_over && !g_finished;
        }
        s1_race_order_done(&result);
        if (!g_intro) cfg_save();                /* (the view, the radar: CHOICE.DAT is written as a race is left) */
        res_started();           /* handing over is not dying: the mark must not outlive this part */
        os_next(1, NULL, NULL);                  /* the menu next */
    }
}

/*
 * THE STEP the flow calls for every picture (engine/flow.h): the race's turn up to its picture,
 * and after that was shown the wait for the screen and the next turn; at the end the half
 * second in which picture and sound go down, a picture after another too.
 */
enum { S1_RACE_TURN, S1_RACE_SHOWN, S1_RACE_LEAVE, S1_RACE_FADE, S1_RACE_FADED, S1_RACE_CLOSE };

static os_step_next s1_race_flow(void *state, int *code)
{
    (void)state;
    for (;;) switch (run.stage) {
    case S1_RACE_TURN:
        if (s1_race_linked() && !s1_race_link_ready()) return OS_STEP_PICTURE;      /* (the last one again) */
        switch (s1_race_turn()) {
        case 0:  run.stage = S1_RACE_LEAVE; break;
        case 1:  run.stage = S1_RACE_SHOWN;                      /* fall through */
        default: return OS_STEP_PICTURE;                         /* (2: it waits, and the last one is shown again) */
        }
        break;
    case S1_RACE_SHOWN:
        frame_shown();
        run.stage = run.running ? S1_RACE_TURN : S1_RACE_LEAVE;
        break;
    case S1_RACE_LEAVE:
        if (run.records_ok) s1_records_enter(run.track);        /* 0x2a1a8, 0x28f42 */
        if (s1_race_linked()) s1_race_link_leave(&run.result);
        run.stage = S1_RACE_CLOSE;
        if (!g_window_closed && !g_intro && !getenv("OS_DRIVE_DEMO") && !getenv("OS_DEMO")) {      /* 0x21d8c */
            frame_fade_out_begin();
            run.stage = S1_RACE_FADE;
        }
        break;
    case S1_RACE_FADE:
        if (!frame_fade_out_turn()) { run.stage = S1_RACE_CLOSE; break; }
        run.stage = S1_RACE_FADED;
        return OS_STEP_PICTURE;
    case S1_RACE_FADED:
        host_idle();
        run.stage = S1_RACE_FADE;
        break;
    default:
        s1_race_close();
        *code = 0;
        return OS_STEP_OVER;
    }
}

/* a race begins: made ready here, on the flow's turn, then on by steps */
int s1_race(int argc, char **argv)
{
    const char *data  = (argc > 1) ? argv[1] : "build/dec/MAP1";
    int track         = (argc > 2) ? atoi(argv[2]) : 1;
    const s1_race_order *order = run.order = s1_race_order_now();      /* what this race is told (s1_race_order.h) */
    g_mode = order->mode;                        /* the race, cones, slalom or time attack */
    /* 0x2a264: the lap to beat is the track's record -- in the normal game and
       the championship; the special modes get 0 */
    s1_save_load();
    g_intro = order->intro;
    if (g_intro) {                               /* 0x27710: mode 0x100, no options, LOGOL.SPR for sprites */
        g_mode = 1;
        g_spr_file = "build/dec/GRAF/LOGOL.SPR";
        g_fnt_file = "build/dec/GRAF/ATTRL.FNT";      /* the credits have their own font file */
    }
    if (!g_intro) { g_cheat = order->cheat; s1_view_start(); }
    run.records_ok = (!getenv("OS_DRIVE_DEMO") || getenv("OS_RECORDTEST")) && !order->replay && !order->network && !g_intro;   /* the robot's laps are not records */
    g_record_lap = g_record_shown = (g_mode == 1 && track >= 1 && track <= 6) ? g_save.t[track - 1].lap[0] : 0.0f;
    const char *shot  = (argc > 4 && strcmp(argv[3], "--shot") == 0)
                        ? argv[4] : NULL;
    float t0          = (argc > 5) ? (float)atof(argv[5]) : 0.0f;
    float cam_height  = (argc > 6) ? (float)atof(argv[6]) : 600.0f;
    if (argc > 7) g_layer = atoi(argv[7]);

    path *r = NULL;
    if (!s1_race_setup(data, track, &r, &run.sk)) return 1;

    lens_set(1, getenv("OS_FOCAL") ? (float)atof(getenv("OS_FOCAL")) : GAME_FOCAL);
    g_focal_y = g_focal_x / (float)g_yd * video_y_scale();
    float base_pitch = -0.10f;

    fb  = malloc(sizeof *fb       * FB_MAXW * (FB_MAXH + TALL_ROWS));     /* (the biggest: the size can change as it runs) */
    idb = malloc(sizeof(int16_t)  * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (g_s == 2 && (!fb || !idb)) res_fail("no memory for the bigger picture");

    track_tests(r);

    if (shot) {                          /* --shot: one picture into a file, no window */
        camera cam = { 0 };
        viewer_shot_camera(&cam, r, t0, cam_height, base_pitch);
        viewer_shot_turn(&cam);
        s1_render_race(&cam, &run.sk);
        if (getenv("OS_INSPECT")) describe_under_crosshair();
        write_ppm(shot);
        return 0;
    }

    if (!host_window()) os_fail(NULL);
    if (!host_window_there()) return 1;
    host_picture(FB_W, FB_H);

    viewer_help_drive();
    viewer_help_dev();
    fflush(stdout);

    const int can_drive = (g_pobj != NULL);
    /* a record's replay, chosen in VIEW RECORDS (0x291f7): the race is set up
       as it was and run from the file; when it runs out, back to the menu */
    if (g_intro) s1_intro_init(data, track);
    if (!g_intro && order->replay && s1_replay_read(order->replay_file)) {
        g_rpl_file = 1; g_replay = 1; g_rpl_view = -1;
        s1_race_restart(r);
    }
    viewer_start(&run.v, r, t0, cam_height, base_pitch, can_drive);
    run.r = r; run.track = track; run.running = 1;

    frame_clock();
    os_flow_steps(s1_race_flow, &run);       /* a picture a call from here on */
    return 0;
}

/* THE RACE'S STATE (engine/state.h): the laps and clocks, how it stands, and what the flow keeps
   from one picture to the next.  The path, the order and the backdrop are the set-up's. */
void s1_race_state_list(os_state *io)
{
    os_state_var(io, g_laps); os_state_var(io, g_progress);
    os_state_var(io, g_lap_time); os_state_var(io, g_last_lap); os_state_var(io, g_best_lap);
    os_state_var(io, g_reverse); os_state_var(io, g_fade_in); os_state_var(io, g_intro); os_state_var(io, g_cheat);
    os_state_var(io, g_total_time); os_state_var(io, g_timer); os_state_var(io, g_bonus_time);
    os_state_var(io, g_clock_on); os_state_var(io, g_time_out); os_state_var(io, g_finished); os_state_var(io, g_race_on);
    os_state_var(io, g_final_rank); os_state_var(io, g_game_over);
    os_state_var(io, g_contact);
    os_state_var(io, g_total_laps); os_state_var(io, g_mode); os_state_var(io, g_perfect); os_state_var(io, g_attack_won);
    os_state_var(io, g_carnage_time); os_state_var(io, g_race_clock);
    os_state_var(io, run.track); os_state_var(io, run.records_ok); os_state_var(io, run.running);
    os_state_var(io, run.result);
    os_state_var(io, g_step); os_state_var(io, run.phys_acc); os_state_var(io, run.told); os_state_var(io, run.halfway); os_state_var(io, run.dt); os_state_var(io, run.shift_key); os_state_var(io, run.stage);
    os_state_bytes(io, &run.v.cam, sizeof run.v - offsetof(viewer, cam));
    os_state_var(io, beside);
}
