/*
 * s2_race.c - a race of Screamer 2.  Its start, its steps, what a picture needs of the state,
 * its rumble.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "host/sdl/window.h"
#include "host/settings.h"
#include "common/draw.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/sound.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_attract.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_sim.h"

void s2_race_begin(int track, const char *gfxdir)
{
    if (getenv("OS_LAPS")) s2_laps = atoi(getenv("OS_LAPS")) > 0 ? atoi(getenv("OS_LAPS")) : 3;
    g_s2_track = track; g_s2_end_t = 0.0f; g_s2_end_sel = 0;
    s2_attract_start();
    /* the cars as the menu gives them (0x339e7): the player's team (0 until there is a menu)
       and its car -- every team's choice starts as car 1 (0x32d53) -- and the others the
       next teams and the next cars round, of four */
    int model[S2_CARS] = { 1, 2, 3, 0 };
    if (getenv("OS_CAR")) {
        model[0] = (atoi(getenv("OS_CAR")) % 5 + 5) % 5;
        for (int t = 1; t < S2_CARS; t++) model[t] = (model[0] + t) % 4;
    }
    int n = getenv("OS_S2CARS") ? atoi(getenv("OS_S2CARS")) : S2_CARS;
    if (n < 1 || n > S2_CARS) n = S2_CARS;
    /* the kind of game (0x339e7): time attack is the player and the ghost, by day; a free
       run the player alone */
    if (getenv("OS_S2GAME")) s2_mode = atoi(getenv("OS_S2GAME"));
    if (getenv("OS_S2GHOST")) s2_ghost_on = atoi(getenv("OS_S2GHOST")) != 0;
    if (s2_mode == 4) n = 2;
    if (s2_mode == 8) n = 1;
    /* the player's team, and the others the next teams round (0x339e7); in the championship's
       fourth league every other car is its team's fifth */
    int team[S2_CARS] = { 0, 1, 2, 3 };
    if (getenv("OS_TEAM")) for (int t = 0; t < S2_CARS; t++) team[t] = (atoi(getenv("OS_TEAM")) + t) & 3;
    if (s2_mode == 2) {
        n = S2_CARS;
        if (getenv("OS_S2LEAGUE") && atoi(getenv("OS_S2LEAGUE")) == 3) for (int t = 1; t < S2_CARS; t++) model[t] = 4;
    }
    if (getenv("OS_S2ENTRIES") && getenv("OS_FROM_MENU")) {     /* (the game's menu: the cars its record has, 0x339e7) */
        const char *p = getenv("OS_S2ENTRIES");
        int cnt = 0, used = 0;
        if (sscanf(p, "%d%n", &cnt, &used) == 1 && cnt >= 1 && cnt <= S2_CARS) {
            int ok = 1, tm[S2_CARS], md[S2_CARS];
            p += used;
            for (int t = 0; t < cnt && ok; t++) { ok = sscanf(p, "%d %d%n", &tm[t], &md[t], &used) == 2 && tm[t] >= 0 && tm[t] < 4 && md[t] >= 0 && md[t] < 5; p += used; }
            if (ok) { n = cnt; for (int t = 0; t < cnt; t++) { team[t] = tm[t]; model[t] = md[t]; } }
        }
    }
    s2_attack_plan(track, team, model);
    for (int t = 0; t < n && g_ncar < MAX_CARS; t++) {
        char file[600];
        snprintf(file, sizeof file, "build/dec/CARS%d%d1/AUTO%d.MLB", team[t] + 1, g_s2_cond & 1, model[t] + 1);
        const int base = mlb_add(file);
        snprintf(file, sizeof file, "build/dec/CARS%d%d1/AUTO%d.3DX", team[t] + 1, g_s2_cond & 1, model[t] + 1);
        if (base < 0 || mesh_load_race_vehicle(&g_s2_car[t], file) != 0) { fprintf(stderr, "note: no car at %s\n", file); return; }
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
        memset(g_s2_slide, 0, sizeof g_s2_slide);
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
    if (getenv("OS_DIFF")) s2_level = atoi(getenv("OS_DIFF")) < 0 ? 0 : atoi(getenv("OS_DIFF")) > 2 ? 2 : atoi(getenv("OS_DIFF"));   /* 0 pro, 1 normal, 2 rookie (the port starts in rookie) */
    /* the sound: the game's own calls are answered by the port's mixer (s2_sim.c) */
    s2_sound_start(track);
    volumes_apply(1.0f);
    if (os_once(2)) atexit(snd_close);
    if (!s2_race_start(track, g_s2_cond, n, team, model)) { fprintf(stderr, "screamer 2: the race did not start\n"); return; }
    g_s2_on = n;
    if (getenv("OS_S2MIRROR")) g_s2_mirror_on = atoi(getenv("OS_S2MIRROR")) != 0;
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

void s2_race_read(void)
{
    for (int i = 0; i < g_s2_on; i++) { g_s2_was[i] = g_s2_is[i]; s2_car(i, &g_s2_is[i]); }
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
    g_s2_mir_was = g_s2_mir_is; g_s2_mir_was_ok = g_s2_mir_is_ok;
    g_s2_mir_is_ok = s2_mirror(&g_s2_mir_is);
}

static void s2_rumble_step(float dt);

/* one frame of the game's race */
void s2_race_step(void)
{
    if (s2_mode & 0x80) s2_attract_step();               /* (the attract race: the game drives every car) */
    if (getenv("OS_S2ROBOT")) {                          /* a test: the game's driver has the player's car for so many frames */
        static int f, said;
        s2_robot(f++ < atoi(getenv("OS_S2ROBOT")));
        if (!said && s2_laps_done(0) > 0) { said = 1; printf("s2: the player's car has done a lap at frame %d\n", f); }
    }
    s2_frame_times(s2_every());                          /* (the race's clock goes by the time itself, the routines by the eased step) */
    s2_frame(s2_step());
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
    if (g_kick.hold > 0.0f) g_kick.hold -= dt;
    else {
        g_kick.low -= dt * 5.0f;  if (g_kick.low < 0.0f) g_kick.low = 0.0f;
        g_kick.high -= dt * 5.0f; if (g_kick.high < 0.0f) g_kick.high = 0.0f;
    }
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
    low += g_kick.low; high += g_kick.high;
    g_rumble_low = low > 1.0f ? 1.0f : low;
    g_rumble_high = high > 1.0f ? 1.0f : high;
    g_s2_feel_finished = f.finished;
    if (getenv("OS_S2FEELLOG")) printf("feel knock %.0f slip %.3f speed %.1f down %d grass %d\n", (double)f.knock, (double)f.slip, (double)f.speed, f.down, f.grass);   /* a test */
}

/* the first numbers of TRACK_DATA in MAPnDAT.DTR: the depth, the background's rgb and palette
   entry, asmoke's rgb, a2smoke's rgb */
int s2_track_data(const char *file, int v[11])
{
    FILE *f = fopen(file, "r");
    char line[256];
    int in = 0, n = 0;
    if (!f) return 0;
    while (n < 11 && fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, "TRACK_DATA", 10)) in = 1; continue; }
        if (*p == '*') continue;
        while (n < 11 && (p = strchr(p, 'd')) != NULL) { v[n++] = atoi(p + 1); p++; }
    }
    fclose(f);
    return n == 11;
}
float g_s2_end_t;            /* seconds since the player's car finished (0x133050) */
int   g_s2_end_sel;          /* the end's choice, from the left (0x13306c) */
int   g_s2_track;
char  g_s2_team[4][16] = { "CONDOR", "ANGELS", "WASP", "ZEUS" };     /* (STRINGS.TXT's, 0x127edc) */

/* RACE AGAIN: this part once more, with its own two arguments (the track's directory and
   number) */
void s2_race_again(void)
{
    char dir[64], num[16];
    snprintf(dir, sizeof dir, "build/dec/MAP%d", g_s2_track);
    snprintf(num, sizeof num, "%d", g_s2_track);
    os_go(3, dir, num);
}
