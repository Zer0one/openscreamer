/*
 * s2_race.c - a race of Screamer 2.  Its start, its steps, what a picture needs of the state,
 * its rumble; and at the end of the file the race's flow, one picture after another until
 * it is left.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/flow.h"
#include "engine/keys.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "engine/state.h"
#include "host/controls.h"
#include "host/frame.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/sound.h"
#include "common/track.h"
#include "common/track_test.h"
#include "common/view.h"
#include "common/viewer.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_attract.h"
#include "screamer2/s2_link.h"
#include "screamer2/s2_pause.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_race_order.h"
#include "screamer2/s2_race_setup.h"
#include "screamer2/s2_save.h"
#include "screamer2/s2_sim.h"
#include "screamer2/s2_test.h"

static int g_s2_turns;
static int g_s2_robot_f, g_s2_robot_said;       /* a test (OS_S2ROBOT): the frames the game's driver has had the car */

int s2_race_turns(void)
{
    return g_s2_turns;
}

void s2_race_begin(int track, const char *gfxdir)
{
    const s2_race_order *order = s2_race_order_now();      /* what this race is told (s2_race_order.h) */
    {
        const char *mirror = getenv("OS_MIRROR"), *updown = getenv("OS_UPDOWN");
        g_s2_turns = order->mode & 0x80 ? 0 : (mirror && atoi(mirror) ? 0x10 : 0) | (updown && atoi(updown) ? 0x20 : 0);
    }
    s2_laps = order->laps > 0 ? order->laps : 3;
    g_s2_track = track; g_s2_end_t = 0.0f; g_s2_end_sel = 0; g_s2_end_blink = 0.0f;
    s2_attract_start();
    /* the cars as the menu gives them (0x339e7): the player's team (0 until there is a menu)
       and its car -- every team's choice starts as car 1 (0x32d53) -- and the others the
       next teams and the next cars round, of four */
    int model[S2_CARS];
    model[0] = (order->player[0].car % 5 + 5) % 5;
    for (int t = 1; t < S2_CARS; t++) model[t] = (model[0] + t) % 4;
    int n = getenv("OS_S2CARS") ? atoi(getenv("OS_S2CARS")) : S2_CARS;
    if (n < 1 || n > S2_CARS) n = S2_CARS;
    /* the kind of game (0x339e7): time attack is the player and the ghost, by day; a free
       run the player alone */
    s2_mode = order->mode;
    s2_ghost_on = order->ghost;
    if (s2_mode == 4) n = 2;
    if (s2_mode == 8) n = 1;
    if (s2_mode & 0x40) n = 2;                           /* (two players: their two cars and no others, 0x339e7 case 3) */
    /* the player's team, and the others the next teams round (0x339e7); in the championship's
       fourth league every other car is its team's fifth */
    int team[S2_CARS];
    for (int t = 0; t < S2_CARS; t++) team[t] = (order->player[0].team + t) & 3;
    if (s2_mode == 2) {
        n = S2_CARS;
        if (order->league == 3) for (int t = 1; t < S2_CARS; t++) model[t] = 4;
    }
    if (order->entrants >= 1 && order->entrants <= S2_CARS) {   /* (the game's menu: the cars its record has, 0x339e7) */
        int ok = 1;
        for (int t = 0; t < order->entrants; t++)
            ok = ok && order->entrant[t].team >= 0 && order->entrant[t].team < 4 && order->entrant[t].car >= 0 && order->entrant[t].car < 5;
        if (ok) { n = order->entrants; for (int t = 0; t < n; t++) { team[t] = order->entrant[t].team; model[t] = order->entrant[t].car; } }
    }
    if ((s2_mode & 0x40) && order->players == 2 && order->player[1].team >= 0 && order->player[1].team < 4) {
        team[1] = order->player[1].team; model[1] = (order->player[1].car % 5 + 5) % 5;
    }
    controls_players(s2_mode & 0x40 ? 2 : 1);            /* (before the race's set-up asks for the second's controller) */
    s2_attack_plan(track, team, model);
    for (int t = 0; t < n && g_ncar < MAX_CARS; t++) {
        char file[600];
        snprintf(file, sizeof file, "build/dec/CARS%d%d1/AUTO%d.MLB", team[t] + 1, g_s2_cond & 1, model[t] + 1);
        const int base = mlb_add(file);
        snprintf(file, sizeof file, "build/dec/CARS%d%d1/AUTO%d.3DX", team[t] + 1, g_s2_cond & 1, model[t] + 1);
        if (base < 0 || (s2_draws_as_dos() ? mesh_load_rally_vehicle : mesh_load_race_vehicle)(&g_s2_car[t], file) != 0) { fprintf(stderr, "note: no car at %s\n", file); return; }
        mesh_rebase(&g_s2_car[t], base);
        if (getenv("OS_S2WHEELS")) printf("s2 model %d: wheelbase %.0f (front %.0f, rear %.0f), half track %.0f\n", t, g_s2_car[t].wheelbase, g_s2_car[t].axle_front, g_s2_car[t].axle_rear, g_s2_car[t].track_half);
        scene_object *o = &g_car[g_ncar++];
        memset(o, 0, sizeof *o);
        o->m = &g_s2_car[t];
        o->pose = &g_s2_pose[t];
        o->phase = -1;
        o->radius = 1200.0f;
        g_s2_obj[t] = o;
    }
    /* the reflections' map (0x2ecb0, after the cars): "env" of gfx\envp<track><look & 1>1.dat,
       flag 4 -- every car's glass reads it (g_env_mat) */
    {
        char file[600];
        snprintf(file, sizeof file, "build/dec/ENVP%d%d1/ENV.MLB", track, g_s2_cond & 1);
        g_env_mat = mlb_add(file);
        memset(g_s2_slide, 0, sizeof g_s2_slide); memset(g_s2_reflection, 0, sizeof g_s2_reflection);
    }
    /* the shadow: ASHADOW.3DX of the track's pictures, an object of its own for every car
       (0x2f519; placed by 0x1f4a8) */
    {
        char file[600];
        snprintf(file, sizeof file, "%s/MISC.MLB", gfxdir);        /* its materials: the library "misc" (0x4feb4) */
        const int base = mlb_add(file);
        snprintf(file, sizeof file, "%s/ASHADOW.3DX", gfxdir);
        g_shadow_ok = (base >= 0 && mesh_load(&g_shadow_mesh, file) == 0);
        if (g_shadow_ok) mesh_rebase(&g_shadow_mesh, base);
        for (int t = 0; t < n; t++) g_s2_shadow[t] = shadow_new(g_s2_obj[t]);
        /* the smoke (0x204af, 0x2073c): ASMOKE.3DX and A2SMOKE.3DX, a square that always
           faces the screen, eight of each a car in the game; here a pool the puffs that
           are on take turns with */
        g_s2_npuff = 0;
        if (base >= 0 && !getenv("OS_NOSMOKE")) {
            int ok = 1;
            for (int k = 0; k < 2 && ok; k++) {
                snprintf(file, sizeof file, "%s/%s.3DX", gfxdir, k ? "A2SMOKE" : "ASMOKE");
                ok = mesh_load(&g_s2_smoke[k], file) == 0;
                if (ok) mesh_rebase(&g_s2_smoke[k], base);
            }
            for (int i = 0; i < S2_PUFFS && ok && g_ncar < MAX_CARS; i++) {
                scene_object *o = &g_car[g_ncar++];
                memset(o, 0, sizeof *o);
                o->m = &g_s2_smoke[0];
                o->sprite = 1;
                o->over = 1;
                o->radius = 500.0f;
                /* The game draws its objects back to front, whole: a puff, whose middle is at
                   the wheel's foot, shows its lower half too, over the road in front of it
                   (the thicker half).  `over`: the road between it and the camera does not
                   hide that half, a crest or a wall does (over_ground). */
                o->z = -1.0e6f;
                g_s2_puff[g_s2_npuff++] = o;
            }
            /* the obstacles: their meshes are read when the game names them */
            g_s2_obst_base = base; g_s2_obst_kinds = 0; g_s2_nobst = 0;
            memset(g_s2_obst_was, 0, sizeof g_s2_obst_was); memset(g_s2_obst_is, 0, sizeof g_s2_obst_is);
            memset(g_s2_spark_was, 0, sizeof g_s2_spark_was); memset(g_s2_spark_is, 0, sizeof g_s2_spark_is);
            snprintf(g_s2_obst_dir, sizeof g_s2_obst_dir, "%s", gfxdir);
            for (int i = 0; i < S2_OBST && g_ncar < MAX_CARS - S2_SPARKS; i++) {
                scene_object *o = &g_car[g_ncar++];
                memset(o, 0, sizeof *o);
                o->phase = -1;
                o->radius = 300.0f;
                o->z = -1.0e6f;
                g_s2_obst[g_s2_nobst++] = o;
            }
            /* the track's animations */
            g_s2_nanimobj = 0;
            memset(g_s2_anim_was, 0, sizeof g_s2_anim_was); memset(g_s2_anim_is, 0, sizeof g_s2_anim_is);
            for (int i = 0; i < S2_ANIMS && g_ncar < MAX_CARS - S2_SPARKS; i++) {
                scene_object *o = &g_car[g_ncar++];
                memset(o, 0, sizeof *o);
                o->phase = -1;
                o->radius = 3000.0f;
                o->z = -1.0e6f;
                g_s2_anim[g_s2_nanimobj++] = o;
            }
            /* the sparks: AZTRI.3DX and AZ1TRI.3DX */
            g_s2_nspark = 0;
            for (int k = 0; k < 2 && ok; k++) {
                snprintf(file, sizeof file, "%s/%s.3DX", gfxdir, k ? "AZ1TRI" : "AZTRI");
                ok = mesh_load(&g_s2_tri[k], file) == 0;
                if (ok) mesh_rebase(&g_s2_tri[k], base);
            }
            for (int i = 0; i < S2_SPARKS && ok && g_ncar < MAX_CARS; i++) {
                scene_object *o = &g_car[g_ncar++];
                memset(o, 0, sizeof *o);
                o->m = &g_s2_tri[0];
                o->phase = -1;
                o->radius = 40.0f;
                o->z = -1.0e6f;
                g_s2_spark[g_s2_nspark++] = o;
            }
        }
    }
    s2_level = order->difficulty < 0 ? 0 : order->difficulty > 2 ? 2 : order->difficulty;      /* 0 pro, 1 normal, 2 rookie */
    /* the sound: the game's own calls are answered by the port's mixer (s2_sim.c) */
    s2_sound_start(track);
    volumes_apply(1.0f);
    if (!s2_race_start(track, g_s2_cond, n, team, model)) { fprintf(stderr, "screamer 2: the race did not start\n"); return; }
    g_s2_on = n;
    if (getenv("OS_S2MIRROR")) g_s2_mirror_on = atoi(getenv("OS_S2MIRROR")) != 0;
    if (s2_two_players()) g_s2_mirror_on = 0;            /* (two players: the key still turns the game's word, and nothing is drawn -- 0x2b873) */
    s2_mirror_set(g_s2_mirror_on);
    g_s2_mirror_frame_ok = -1;
    g_s2_mir_was_ok = g_s2_mir_is_ok = 0;
    s2_hud_load();
    s2_race_read(); s2_race_read();
}

/*
 * HOW OFTEN THE GAME'S RACE FRAME IS RUN.  The game runs it once a picture, with the time the
 * last pictures took as its step (0x4ae9a: eased, never under 0.02 s nor over 0.2 s).  Its
 * arithmetic is tied to that: a car's place is whole numbers with the fraction CUT OFF every
 * frame (0x1c7f8), the corners are rebuilt from it (0x1d9fc) and the speed is measured from
 * them (0x1e529), while a wheel keeps 1 - grip x step of its sideways speed (0x19c61).  So
 * what is cut off -- up to a unit a frame, always towards the map's origin -- comes back as
 * speed, and the shorter the step the more of it: on level ground, facing 45 degrees, 528
 * units a second sideways at 50 frames a second, 124 at 25; facing away from the origin on
 * both axes the car does not leave the grid at all at 50.  The port therefore runs the frame
 * at the pace measured of the original (s2_hz below; it was 25 times a second first) and draws between the last
 * two (the game does the same for its replays: 0x16878's second argument).  The port's own.
 */
/* The original, as measured running in DOSBox at the speed of a Pentium of its day (NOTES2
   S2-5w): a picture every 0.0565 s, the step its routines get 0.062 -- the time the last
   pictures took, eased, times 1.1 (0x4ae9a) -- so its race goes a tenth faster than the clock
   on the wall.  The port: a frame of 0.062 every 0.0565 s (OS_S2HZ = frames a second, 17.7). */
static float s2_hz(void)
{
    static float hz;
    if (hz == 0.0f) {
        hz = getenv("OS_S2HZ") ? (float)atof(getenv("OS_S2HZ")) : 17.7f;
        if (hz < 5.0f) hz = 5.0f;
        if (hz > 50.0f) hz = 50.0f;
    }
    return hz;
}
float s2_step(void) { return 1.1f / s2_hz(); }          /* the step of the game's routines */
float s2_every(void) { return 1.0f / s2_hz(); }         /* seconds between two frames */

s2_car_state    g_s2_was[S2_CARS], g_s2_is[S2_CARS];
s2_camera_state g_s2_cam_was, g_s2_cam_is;
s2_camera_state g_s2_cam2_was, g_s2_cam2_is;          /* two players: the second's camera */
int g_s2_cam_car[2];                                  /* ... and the car each of the two follows */
static float g_s2_anim_was_t, g_s2_anim_is_t;         /* the animations' clock */

void s2_race_read(void)
{
    for (int i = 0; i < g_s2_on; i++) { g_s2_was[i] = g_s2_is[i]; s2_car(i, &g_s2_is[i]); }
    g_s2_anim_was_t = g_s2_anim_is_t; g_s2_anim_is_t = s2_anim_phase();
    {   /* the sparks and the obstacles, by the game's own record numbers */
        s2_spark sp[S2_SPARKS]; s2_obstacle ob[S2_OBST];
        const int ns = s2_sparks(sp, S2_SPARKS), no = s2_obstacles(ob, S2_OBST);
        memcpy(g_s2_spark_was, g_s2_spark_is, sizeof g_s2_spark_was);
        memcpy(g_s2_obst_was, g_s2_obst_is, sizeof g_s2_obst_was);
        memset(g_s2_spark_is, 0, sizeof g_s2_spark_is); memset(g_s2_obst_is, 0, sizeof g_s2_obst_is);
        for (int i = 0; i < ns; i++) if (sp[i].id >= 0 && sp[i].id < S2_SPARKS) { g_s2_spark_is[sp[i].id].on = 1; g_s2_spark_is[sp[i].id].s = sp[i]; }
        for (int i = 0; i < no; i++) if (ob[i].id >= 0 && ob[i].id < S2_OBST) { g_s2_obst_is[ob[i].id].on = 1; g_s2_obst_is[ob[i].id].s = ob[i]; }
        s2_anim an[40];
        const int na = s2_anims(an, 40);
        memcpy(g_s2_anim_was, g_s2_anim_is, sizeof g_s2_anim_was);
        memset(g_s2_anim_is, 0, sizeof g_s2_anim_is);
        for (int i = 0; i < na; i++) if (an[i].id >= 0 && an[i].id < 40) { g_s2_anim_is[an[i].id].on = 1; g_s2_anim_is[an[i].id].s = an[i]; }
    }
    g_s2_cam_was = g_s2_cam_is; s2_camera(&g_s2_cam_is);
    if (s2_two_players()) {
        s2_camera_state first;
        g_s2_cam_car[0] = s2_camera_of(0, &first);
        g_s2_cam2_was = g_s2_cam2_is; g_s2_cam_car[1] = s2_camera_of(1, &g_s2_cam2_is);
    }
    g_s2_mir_was = g_s2_mir_is; g_s2_mir_was_ok = g_s2_mir_is_ok;
    g_s2_mir_is_ok = s2_mirror(&g_s2_mir_is);
}

static void s2_rumble_step(float dt);

/* one frame of the game's race */
void s2_race_step(void)
{
    if (s2_mode & 0x80) s2_attract_step();               /* (the attract race: the game drives every car) */
    if (getenv("OS_S2ROBOT")) {                          /* a test: the game's driver has the player's car for so many frames */
        s2_robot(g_s2_robot_f < atoi(getenv("OS_S2ROBOT")));
        s2_robot_second(g_s2_robot_f++ < atoi(getenv("OS_S2ROBOT")));
        if (!g_s2_robot_said && s2_laps_done(0) > 0) { g_s2_robot_said = 1; printf("s2: the player's car has done a lap at frame %d\n", g_s2_robot_f); }
    }
    if (s2_race_linked()) { s2_frame_times(s2_link_lead()->raw); s2_frame(s2_link_lead()->every); }      /* (the first one's, for all) */
    else {
    s2_frame_times(s2_every());                          /* (the race's clock goes by the time itself, the routines by the eased step) */
    s2_frame(s2_step());
    }
    s2_race_read();
    s2_rumble_step(s2_every());
    snd_render(s2_every());                              /* (only for OS_SNDWAV: the mix written to a file) */
    if (getenv("OS_S2LOG")) {                            /* a test: every frame, every car's place and speed */
        static int f;
        printf("f %d touch %d view %d shot %d cam %d %d %d", f++, s2_touched(), g_s2_cam_is.view, g_s2_cam_is.shot, g_s2_cam_is.x, g_s2_cam_is.y, g_s2_cam_is.height);
        for (int k = 0; k < g_s2_on; k++) printf(" | %d %d %.1f", g_s2_is[k].x, g_s2_is[k].y, (double)g_s2_is[k].speed);
        printf("\n");
    }
}
int g_s2_feel_finished;                   /* (Screamer 2: the player's car has finished -- s2_rumble_step) */
/*
 * RUMBLE IN SCREAMER 2 (the port's own, as Screamer's above: rumble_kick, rumble_show): the game had
 * none.  After every frame of the race, from the player's car (s2_feel_read):
 *   a knock  (walls, other cars: the game's one knock routine 0x19aaa, its force -- 2000 is what the
 *            game counts as a hard one) a thump by its force, as Screamer's wall
 *   grass    the heavy motor, by the wheels on it and the speed, shuddering with the place
 *   a skid   the light motor, while the game's slip is under 0.93 (when its tyres smoke): more the
 *            further under -- wheelspin off the line is one too
 * Nothing in a replay, the attract race, the pause, or once the car has finished.
 */
static void s2_rumble_step(float dt)
{
    s2_feel f;
    s2_feel_read(&f);
    float low = 0.0f, high = 0.0f;
    rumble_fade(dt);
    if (f.knock > 50.0f) {
        const float k = f.knock / 3000.0f > 1.0f ? 1.0f : f.knock / 3000.0f;
        rumble_kick(0.2f + 0.8f * k, 0.2f + 0.5f * k, 0.05f + 0.15f * k);
    }
    float v = f.speed / 120.0f;
    if (v > 1.0f) v = 1.0f;
    if (f.grass && v > 0.02f) {
        const float jolt = (float)(((f.x + f.y) >> 6) & 15) / 15.0f;
        low += (float)f.grass * 0.25f * v * (0.3f + 0.5f * jolt);
        high += (float)f.grass * 0.25f * v * 0.15f;
    }
    if (f.down && f.slip < 0.93f) {
        const float s = (0.93f - f.slip) * 4.0f;
        high += 0.25f + 0.3f * (s > 1.0f ? 1.0f : s);
    }
    rumble_give(low, high);
    g_s2_feel_finished = f.finished;
    if (getenv("OS_S2FEELLOG")) printf("feel knock %.0f slip %.3f speed %.1f down %d grass %d\n", (double)f.knock, (double)f.slip, (double)f.speed, f.down, f.grass);   /* a test */
}

float g_s2_end_t;            /* seconds since the player's car finished (0x133050) */
int   g_s2_end_sel;          /* the end's choice, from the left (0x13306c) */
float g_s2_end_blink;        /* hundredths of a second: the choice is lit while 0x20 is set, and at once as it moves (0x4cd5e) */
int   g_s2_track;
char  g_s2_team[4][16] = { "CONDOR", "ANGELS", "WASP", "ZEUS" };     /* (STRINGS.TXT's, 0x127edc) */

/* RACE AGAIN: this part once more, with its own two arguments (the track's directory and
   number) */
void s2_race_again(void)
{
    char dir[64], num[16];
    snprintf(dir, sizeof dir, "build/dec/MAP%d", g_s2_track);
    snprintf(num, sizeof num, "%d", g_s2_track);
    s2_race_again_mark();
    os_go(3, dir, num);
}

/*
 * THE RACE'S FLOW.  A track on the command line (s2_engine.c) is made ready (s2_race_setup.c)
 * and then shown a picture after another: the keys, the game's steps for the time that went
 * by, the picture and the screens over it.  Without the cars (OS_NOCARS, or no scene) it is
 * the look round the track (common/viewer.c), which is also what the developer's switch adds
 * to a race.
 */

/* what the flow keeps from one picture to the next */
static struct {
    int running;
    int first;                  /* the race's first frame is still due */
    int shown;                  /* a picture was handed over: the wait for the screen comes first */
    int begun;                  /* a network game: every machine has its race ready */
    int met;                    /* ... and the next frame's words are all in */
    int leaving;                /* ... and this player goes: the others are told first */
    float late;                 /* ... and the time that went by while the others were waited for */
    sky sk;
    viewer v;
} run;

static float owed;              /* time the race's steps have not had yet */

/* --shot: one picture into a file, no window */
static int s2_race_shot(const char *shot, const path *r, const sky *sk, float t0, float cam_height, float base_pitch)
{
    camera cam = { 0 };
    viewer_shot_camera(&cam, r, t0, cam_height, base_pitch);
    if (g_s2_on && getenv("OS_S2RUN")) s2_test_run(&cam);
    viewer_shot_turn(&cam);
    s2_render(&cam, sk);
    if (g_s2_on && getenv("OS_S2RUN") && !getenv("OS_NOHUD") && !getenv("OS_S2ORBIT")) {
        if (getenv("OS_S2SPRITES")) s2_test_sprites();
        else s2_flat_rows(s2_hud_draw, 10.0f);                  /* (long enough for the dial to have settled) */
    }
    if (getenv("OS_INSPECT")) describe_under_crosshair();
    write_ppm(shot);
    return 0;
}

/* a key; 1: the race is left */
static int s2_race_key(viewer *v, int k)
{
    if (g_s2_pz.on) {                            /* the race's pause screen (0x49f8e) takes the keys */
        if (k != OS_KEY_F12 && k != OS_KEY_F11 && k != OS_KEY_F5) return s2_pause_key(k) != 0;
    }
    if (g_s2_on && (s2_mode & 0x80)) {           /* the attract race: ENTER or ESC ends it (0x37ea9), nothing else is taken */
        if (k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE || k == OS_KEY_ESCAPE) { if (!g_s2_att.end) g_s2_att.end = 1; return 0; }
        if (k != OS_KEY_F12 && k != OS_KEY_F11 && k != OS_KEY_F5) return 0;      /* (the port's own: a picture, full screen, FPS) */
    }
    if (g_s2_on && s2_race_linked()) {           /* a network game: ESC is out at once, unless the car is in (0x2d7c0); no pause; one way out at the end */
        if (k == OS_KEY_ESCAPE && !s2_player_done()) run.leaving = 1;
        if ((k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) && g_s2_end_t >= 4.0f && s2_race_board_open()) run.leaving = 1;
        if (k == OS_KEY_ESCAPE || k == OS_KEY_PAUSE || k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) return 0;
    }
    if (g_s2_on && g_s2_end_t >= 4.0f && !s2_two_players() && !s2_race_linked()) {        /* the race over: the choices */
        const int replay = s2_replay_offered(), last = (s2_mode == 2 ? 0 : 1) + replay;
        if (k == OS_KEY_LEFT && g_s2_end_sel > 0) { g_s2_end_sel--; g_s2_end_blink = 32.0f; return 0; }
        if (k == OS_KEY_RIGHT && g_s2_end_sel < last) { g_s2_end_sel++; g_s2_end_blink = 32.0f; return 0; }
        if (k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) {
            const int pick = g_s2_end_sel + !replay;        /* 0 REPLAY, 1 RACE AGAIN or CONTINUE, 2 EXIT */
            if (s2_mode == 2 && !s2_replaying() && s2_champ() && s2_champ()->on) {    /* (0x47e75: a league race's places taken as ENTER is, not from its replay) */
                s2_champ()->nres = s2_results(s2_champ()->res);
                s2_champ()->report = 1;
            }
            if (!s2_replaying() && s2_race_order_now()->own_menu) s2_race_results_keep();   /* (the game's menu: the race's result as ENTER is, 0x47e75) */
            s2_replay_take(pick == 0);
            if (pick == 0 || (pick == 1 && s2_mode != 2)) s2_race_again();     /* (a league's race: CONTINUE, to the report) */
            return 1;
        }
    }
    /* TWO PLAYERS, both cars home (0x4707c): RACE AGAIN on the left, EXIT on the right -- the
       same race once more, or back to the menu (its teams' page for two: 0x38540's case 3) */
    if (g_s2_on && s2_two_players() && g_s2_end_t > 0.0f) {
        if (k == OS_KEY_LEFT && g_s2_end_sel > 0) { g_s2_end_sel--; g_s2_end_blink = 32.0f; return 0; }
        if (k == OS_KEY_RIGHT && g_s2_end_sel < 1) { g_s2_end_sel++; g_s2_end_blink = 32.0f; return 0; }
        if (k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) {
            if (g_s2_end_sel == 0) s2_race_again();
            return 1;
        }
    }
    /* ... and their view keys (0x132b4): the first player's F1, F3 and F4 -- his camera in the
       car, close behind and far behind -- the second's F5, F7 and F8; F2 and F6, the dashboard's,
       do nothing in a half view.  (F5 is the pictures a second's key in every other race.) */
    if (g_s2_on && s2_two_players() && !g_s2_pz.on) {
        static const struct { int key, player, view; } keys[6] = {
            { OS_KEY_F1, 0, 2 }, { OS_KEY_F3, 0, 4 }, { OS_KEY_F4, 0, 3 }, { OS_KEY_F5, 1, 2 }, { OS_KEY_F7, 1, 4 }, { OS_KEY_F8, 1, 3 } };
        for (int i = 0; i < 6; i++) if (k == keys[i].key) { s2_view_of(keys[i].player, keys[i].view); return 0; }
        if (k == OS_KEY_VIEW_1 || k == OS_KEY_VIEW_2) {     /* a controller's view button: the next of his three */
            s2_camera_state is;
            s2_camera_of(k - OS_KEY_VIEW_1, &is);
            s2_view_of(k - OS_KEY_VIEW_1, is.view == 2 ? 4 : is.view == 4 ? 3 : 2);
            return 0;
        }
        if (k == OS_KEY_F2 || k == OS_KEY_F6 || k == 'c') return 0;
    }
    if (viewer_key_hidden(k)) return 0;
    switch (k) {
    case OS_KEY_ESCAPE:
        if (viewer_mouse_free(v)) { }
        else if (g_s2_on && s2_replaying()) { if (!g_s2_end_t) s2_replay_stop(); }     /* (0x2d7c0, the rest not run) */
        else if (g_s2_on) { if (!s2_player_done() && !g_s2_end_t) s2_pause_open(); }  /* (0x2d7c0: the pause screen; nothing once the car has finished) */
        else return 1;
        break;
    /* (the mirror: M, the game's 0x2d7c0 -- R as well, the port's first key for it) */
    case 'r':
    case 'm':   if (g_s2_on && !s2_replaying()) { g_s2_mirror_on = !g_s2_mirror_on; s2_mirror_set(g_s2_mirror_on); } break;
    case OS_KEY_F9:  if (g_s2_on && s2_replaying()) s2_view(1); break;          /* 0x132b4: a replay's trackside cameras */
    case 'p':   if (!g_s2_on) v->paused = !v->paused; break;                    /* (a race takes no P: 0x2d7c0) */
    case OS_KEY_PAUSE:                     /* (START, and the keyboard's Pause: the game's pause screen) */
        if (g_s2_on) { if (!(s2_mode & 0x80) && !s2_replaying() && !s2_player_done() && !g_s2_end_t) s2_pause_open(); }
        break;
    case OS_KEY_VIEW_1:
    case 'c':   if (g_s2_on) s2_view_next(); break;
    case OS_KEY_F5:  fps_toggle(); break;
    case OS_KEY_F1: case OS_KEY_F2: case OS_KEY_F3: case OS_KEY_F4:
        if (g_s2_on) s2_view(g_s2_views[k - OS_KEY_F1]);
        break;
    case OS_KEY_F11:
        if (g_s2_on && s2_replaying()) { s2_replay_next_car(); break; }     /* (in a replay the game's: the next car, 0x2d7c0) */
        host_full_screen();
        break;
    case OS_KEY_F12: viewer_shot(v, s2_shot_report); break;
    default: viewer_key(v, k); break;
    }
    return 0;
}

/* a network game, a test: OS_S2LINKROBOT=<throttle>[,<frame to leave at>]: driven by itself, and ENTER at the end;
   OS_S2LINKSPEED=<times> the race that much faster */
static void s2_race_robot(controls_state *ct)
{
    const char *gas = getenv("OS_S2LINKROBOT"), *leave = gas ? strchr(gas, ',') : NULL;
    static int f;
    if (!gas) return;
    if (leave && ++f == atoi(leave + 1)) run.leaving = 1;
    if (g_s2_end_t >= 6.0f && s2_race_board_open()) run.leaving = 1;
    s2_link_robot((float)atof(gas), &ct->throttle, &ct->brake, &ct->steer);
}

/* ... the exchange before a frame (s2_race_meet), and the race left when the others know it.
   1: the frame can be run; 0: the others are waited for; -1: the race is left */
static int s2_race_line(controls_state *ct)
{
    const s2_link *l = s2_link_now();
    if (!run.begun) {
        if (!l->busy) s2_link_race_begin(s2_race_linked());
        if (!s2_race_meet(S2_LINK_RACE_BEGIN, 0x50, s2_every())) return 0;
        run.begun = 1; run.late = 0.0f; owed = s2_every();
    }
    if (!l->busy) {
        s2_race_robot(ct);
        s2_controls_pad(ct->throttle, ct->brake, g_s2_turns & 0x10 ? -ct->steer : ct->steer, ct->up_held, ct->down_held);
    }
    /* (a slow line: the frame stands for all the time that went by; a test's fast race has none) */
    const float raw = owed < 1.5f * s2_every() || getenv("OS_S2LINKSPEED") ? s2_every() : owed;
    if (!s2_race_meet(run.leaving ? S2_LINK_RACE_END : S2_LINK_RACE_FRAME, 8, raw)) return 0;
    return l->now[l->me].tag == S2_LINK_RACE_END ? -1 : 1;
}

/* a picture of the race; 0: the race ends without one; 2: a network game waits, the last one stays */
static int s2_race_turn(void)
{
    viewer *v = &run.v;
    float dt = frame_time() + run.late;
    run.late = 0.0f;

    viewer_picture(v);
    dt = frame_bench(dt, NULL);
    dt = viewer_walk_test(v, dt);
    /* the controller's buttons are the car's while it is being driven, the menus' otherwise:
       a race is driven while it runs -- not the attract race, the pause screen, a replay or
       once it is over.  (It was the menus' all along: X and Y did nothing, Menu Back paused
       -- on Circle, the accelerate button too; Danik, 2026-10-17.) */
    {
        const int s2_driving = g_s2_on && !(s2_mode & 0x80) && !g_s2_pz.on && !s2_replaying() && !g_s2_end_t;
        controls_menu_mode(!s2_driving);
        host_f5_game(s2_driving && s2_two_players());        /* (0x132b4: the second player's run.first view) */
        /* START pauses a race and resumes it (Danik, 2026-10-17): the game's pause screen, and
           out of it again wherever its cursor is.  SELECT does not pause: it does nothing */
        if (g_s2_on && (s2_driving || g_s2_pz.on)) controls_start_back(OS_KEY_PAUSE, s2_driving && !s2_race_linked() ? 0 : OS_KEY_ESCAPE);
        else controls_start_back(OS_KEY_RETURN, OS_KEY_ESCAPE);
    }
    os_event ev;
    while (host_poll(&ev)) {
        if (ev.type == OS_EVENT_QUIT) { run.running = 0; g_window_closed = 1; }
        viewer_event(v, &ev);
        held_key_event(&g_s2_pz.held, &ev);
        if (ev.type != OS_EVENT_KEY_DOWN || ev.repeat) continue;      /* (the CD player repeats by itself) */
        if (s2_race_key(v, ev.key)) run.running = 0;
    }
    viewer_keys(v, dt);

    if (v->mode == VIEWER_RIDE && g_s2_on) {
        /* the game's own race, 50 steps a second; the keys are the port's
           six controls; the view is the game's (F1-F4, C) */
        controls_state ct, ct2;
        const int two = s2_two_players();
        controls_read(0, &g_player[0], &ct);
        if (two) controls_read(1, &g_player[1], &ct2);
        const float before = owed;
        int stepped = 0;
        if (getenv("OS_S2LINKSPEED") && s2_race_linked()) dt *= (float)atof(getenv("OS_S2LINKSPEED"));       /* (a test: so many times as fast) */
        owed += v->paused || g_s2_pz.on ? 0.0f : dt;
        if (owed > 0.25f) owed = 0.25f;
        /* (a network game's frame is asked for a picture before it is due, so that the others' words
           are there in time; who waits all the same goes a little later from then on, till the
           machines' pictures fall together -- not on a slow line, where the time is the race's.  With two
           players on a local network it changes nothing; with four, one or two machines sometimes stayed at
           17 pictures a second without it.  With the fixes off it is asked for when it is due, as the original does) */
        const float ahead = s2_race_linked() && s2_link_now()->fixes && run.begun && dt < 0.025f ? dt : 0.0f;
        while (owed >= s2_every() - ahead) {
            if (s2_race_linked()) {
                const int line = run.met ? 1 : s2_race_line(&ct);
                if (line < 0) return 0;
                if (owed < s2_every()) { run.met = line; break; }
                if (!line) {
                    if (stepped) break;                  /* (what has been driven is shown) */
                    if (before >= s2_every() || !run.begun) {        /* (the last place is shown already) */
                        owed = before; run.late = dt < 0.25f ? dt : 0.25f;
                        return 2;
                    }
                    if (owed < 1.5f * s2_every()) owed -= 0.002f;
                    break;
                }
                run.met = 0;
                s2_race_step();
                stepped = 1;
                if (s2_race_rules()) run.leaving = 1;
                if (run.first) { run.first = 0; s2_race_read(); }
                owed -= s2_link_lead()->raw;
                if (owed < 0.0f) owed = 0.0f;
                continue;
            }
            if (getenv("OS_S2REPLAYTEST") && !s2_replaying()) {    /* a test: a pattern of controls, then the race kept and its replay started */
                static int f;
                const int part = f / 23 % 4;
                ct.throttle = 1.0f; ct.brake = (f / 61 % 5 == 4) ? 1.0f : 0.0f; ct.steer = part == 1 ? 1.0f : part == 3 ? -1.0f : 0.0f; ct.shift = 0; ct.up_held = ct.down_held = 0;
                if (++f == atoi(getenv("OS_S2REPLAYTEST"))) { s2_replay_keep(); s2_replay_take(1); if (getenv("OS_S2REPLAYFILE")) s2_replay_from_file(); printf("s2: replay\n"); fflush(stdout); s2_race_again(); }
            }
            /* (the gear controls as HELD: the game changes one gear a press itself -- 0x1f756 reads
               the key's word and waits for it to be let go, car +0x140 -- and a press handed on
               for one picture only was lost whenever that picture ran no race step) */
            /* (a mirrored picture: the wheel reversed, here where the player's controls go in, so
               that the race and what a replay keeps of it are as with any other driving) */
            s2_controls_pad(ct.throttle, ct.brake, g_s2_turns & 0x10 ? -ct.steer : ct.steer, ct.up_held, ct.down_held);
            if (two) s2_controls_player(1, ct2.throttle, ct2.brake, g_s2_turns & 0x10 ? -ct2.steer : ct2.steer, ct2.up_held, ct2.down_held);
            s2_race_step();
            if (run.first) { run.first = 0; s2_race_read(); }        /* (nothing to draw between) */
            owed -= s2_every();
        }
        if (getenv("OS_S2AGAINTEST")) {              /* a test: RACE AGAIN taken by itself after so many pictures */
            static int n;
            if (++n == atoi(getenv("OS_S2AGAINTEST"))) { unsetenv("OS_S2AGAINTEST"); printf("s2: race again\n"); fflush(stdout); s2_race_again(); }
        }
        const float on = owed < s2_every() ? owed / s2_every() : 1.0f;       /* (over 1: a network game's next frame is waited for) */
        s2_race_show(on);
        s2_camera_show(&v->cam, on);
    } else viewer_move(v, dt);

    camera view;
    viewer_view(v, &view);

    if (frame_title_turn()) {
        char title[160];
        if (g_s2_on && !g_dev)
            snprintf(title, sizeof title, "OpenScreamer - Screamer 2%s%s",
                os_renderer() ? " (3DFX)" : os_highcolor() ? " (65K)" : "",
                (s2_mode & 0x80) ? " - DEMO" : "");
        else viewer_title(v, title, sizeof title);
        host_title(title);
    }

    /* the animations' clock is the race's own (0x4aed1): it goes with the race's frames and
       their step, so it stands still in the pause; without a race, 0.3 a second */
    if (g_s2_on) {
        float on = g_s2_anim_is_t - g_s2_anim_was_t;
        if (on < 0.0f) on += 1.0f;
        g_anim_time = g_s2_anim_was_t + on * (v->mode == VIEWER_RIDE && owed < s2_every() ? owed / s2_every() : 1.0f);
    } else g_anim_time += dt * 0.3f;
    if (g_anim_time >= 1.0f) g_anim_time -= 1.0f;
    g_anim_clock = (int)(g_anim_time * 65535.0f);
    mesh_animate_all(g_anim_clock);
    s2_render(&view, &run.sk);
    /* (the picture's turns, s2_race.h: the bends' arrow is drawn between the two, so that it
       is mirrored with the scene and stays at the top and upright) */
    if (g_s2_turns) {
        if (!s2_two_players()) picture_turn(0, g_s2_turns & 0x20);      /* (two views: s2_render_two has done it) */
        if ((g_s2_turns & 0x10) && v->mode == VIEWER_RIDE && g_s2_on && !v->overhead && !getenv("OS_NOHUD"))
            s2_flat_rows(s2_hud_bend_draw, 0.0f);
        picture_turn(g_s2_turns & 0x10, 0);
    }
    if (v->mode == VIEWER_RIDE && g_s2_on && (s2_mode & 0x80))
        { s2_flat_rows(s2_attract_draw, v->paused ? 0.0f : dt); if (g_s2_att.end == 2) run.running = 0; }   /* (the attract race: its own screen, 0x37ea9) */
    else if (v->mode == VIEWER_RIDE && g_s2_on && !v->overhead && !getenv("OS_NOHUD"))
        s2_flat_rows(s2_hud_draw, v->paused || g_s2_pz.on ? 0.0f : dt);
    if (g_s2_pz.on) s2_flat_rows(s2_pause_draw, dt);
    if (g_s2_on) rumble_show(!s2_replaying() && !(s2_mode & 0x80) && !g_s2_feel_finished && !g_s2_pz.on);   /* (s2_rumble_step) */
    else rumble_show(1);
    fps_draw();
    if (viewer_walk_test_done(v)) return 0;
    if (frame_shots()) run.running = 0;
    frame_picture();
    return 1;
}

/* the race is over: what it leaves for the menu */
static void s2_race_close(void)
{
    host_f5_game(0);
    if (g_s2_on) { s2_race_leave(); s2_view_keep(); }       /* (0x2b2a8: time attack's ghost; 0x2b64e: the view) */
    if (g_s2_on && s2_race_order_now()->own_menu && !(s2_mode & 0x80)) s2_race_results_keep();   /* (for the game's menu: S2-5zq) */
    if (g_s2_on && s2_mode == 2 && s2_champ() && s2_champ()->on && !s2_replaying() && !s2_race_linked()) {      /* a league's race: how it ended, for the report (a replay's is the race's) */
        s2_champ_t *c = s2_champ();
        c->nres = s2_results(c->res);
        c->report = 1;
    }
    /* (the race is cut to and cut from: the program sets the palette once, at 0x2ead0, and has no fade of picture or sound here) */
    host_mouse_capture(0);
    /* (the window stays for the next part) */
    snd_close();
    /* started from the menu and left (not by closing the window): back to it */
    if (s2_race_order_now()->from_menu && !g_window_closed && !getenv("OS_DEMO")) {
        s2_race_order_done();
        res_started();           /* handing over is not dying: the mark must not outlive this part */
        os_next(1, NULL, NULL);                  /* the menu next */
    }
}

/* THE STEP the flow calls for every picture (engine/flow.h): after the picture that was shown
   the wait for the screen, then the race's turn up to its next picture */
static os_step_next s2_race_flow(void *state, int *code)
{
    (void)state;
    if (run.shown) { frame_shown(); run.shown = 0; }
    const int turn = run.running ? s2_race_turn() : 0;
    if (turn) { run.shown = turn == 1; return OS_STEP_PICTURE; }
    s2_race_close();
    *code = 0;
    return OS_STEP_OVER;
}

/* a race begins: made ready here, on the flow's turn, then on by steps */
int s2_race(int argc, char **argv)
{
    const char *data  = (argc > 1) ? argv[1] : "build/dec/MAP1";
    int track         = (argc > 2) ? atoi(argv[2]) : 1;
    const char *shot  = (argc > 4 && strcmp(argv[3], "--shot") == 0)
                        ? argv[4] : NULL;
    float t0          = (argc > 5) ? (float)atof(argv[5]) : 0.0f;
    float cam_height  = (argc > 6) ? (float)atof(argv[6]) : 600.0f;
    if (argc > 7) g_layer = atoi(argv[7]);

    path *r = NULL;
    if (!s2_race_setup(data, track, &r, &run.sk)) return 1;
    if (g_scene && getenv("OS_S2PHYS")) return s2_test_phys(track);

    lens_set(1, getenv("OS_FOCAL") ? (float)atof(getenv("OS_FOCAL")) : GAME_FOCAL);
    g_focal_y = g_focal_x / (float)g_yd * video_y_scale();
    float base_pitch = -0.10f;

    fb  = malloc(sizeof *fb       * FB_MAXW * (FB_MAXH + TALL_ROWS));     /* (the biggest: the size can change as it runs) */
    zb  = malloc(sizeof(float)    * FB_MAXW * (FB_MAXH + TALL_ROWS));
    idb = malloc(sizeof(int16_t)  * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (g_s == 2 && (!fb || !zb || !idb)) res_fail("no memory for the bigger picture");

    track_tests(r);

    if (shot) return s2_race_shot(shot, r, &run.sk, t0, cam_height, base_pitch);

    if (!host_window()) os_fail(NULL);
    if (!host_window_there()) return 1;
    host_picture(FB_W, FB_H);

    viewer_help_drive();
    if (os_once(5))
        printf("SCREAMER 2\n"
               "  M (or R)        the mirror\n"
               "  in a replay:    F9 the trackside cameras, F11 the next car, ESC its end\n\n");
    viewer_help_dev();
    fflush(stdout);

    viewer_start(&run.v, r, t0, cam_height, base_pitch, 0);
    run.running = 1;
    /* the program draws only what a frame of the race has left (0x2b4c5), never the state
       before the first, whose camera stands elsewhere: that frame is due at once */
    run.first = g_s2_on > 0;
    owed = run.first ? s2_every() : 0.0f;

    frame_clock();
    os_flow_steps(s2_race_flow, &run);       /* a picture a call from here on */
    return 0;
}

/* THE RACE'S STATE (engine/state.h): the game's last two frames as they were read, the time its
   steps are owed, the end's screen, and what the flow keeps from one picture to the next. */
void s2_race_state_list(os_state *io)
{
    os_state_var(io, g_s2_turns); os_state_var(io, g_s2_track);
    os_state_var(io, g_s2_was); os_state_var(io, g_s2_is);
    os_state_var(io, g_s2_cam_was); os_state_var(io, g_s2_cam_is);
    os_state_var(io, g_s2_cam2_was); os_state_var(io, g_s2_cam2_is); os_state_var(io, g_s2_cam_car);
    os_state_var(io, g_s2_anim_was_t); os_state_var(io, g_s2_anim_is_t);
    os_state_var(io, g_s2_feel_finished);
    os_state_var(io, g_s2_end_t); os_state_var(io, g_s2_end_sel); os_state_var(io, g_s2_end_blink);
    os_state_var(io, run.running); os_state_var(io, run.first); os_state_var(io, run.shown);
    os_state_var(io, run.begun); os_state_var(io, run.met); os_state_var(io, run.leaving); os_state_var(io, run.late);
    os_state_bytes(io, &run.v.cam, sizeof run.v - offsetof(viewer, cam));
    os_state_var(io, owed);
    os_state_var(io, g_s2_robot_f); os_state_var(io, g_s2_robot_said);
}
