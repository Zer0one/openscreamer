/*
 * s1_sim_player.c - the player's car around its physics (s1_sim_drive.c).  Controls, body,
 * wheels, walls, crashes, and what the controller feels of them.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/sound.h"
#include "common/track.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_draw_smoke.h"
#include "screamer/s1_hud_cockpit.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_collision.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sound.h"
#include "engine/state.h"

s1_car_state     g_pc;
/* the chase camera's own eased heading / pitch / lean / height (see s1_chase_step) */
struct chase g_chase;
s1_car_spec      g_spec[S1_CAR_SPECS_MAX];
int           g_nspec, g_spec_now;
scene_object *g_pobj;                 /* the player's car as a drawn object */
int           g_pat;                  /* path sample the car is at */
int           g_wall_hits;
/* the body's four corners in the car's own frame: x to the right, z forward.
   0 front-left, 1 rear-left, 2 front-right, 3 rear-right -- the game's order,
   which the wall response depends on */
static float         g_corner[4][2];

/* the G overlay: the game's wall segments as dots in the world */
void s1_guides_build(const path *r)
{
    static float guide[SCENE_MAX_WALL * 4][3];
    int n = 0;
    for (int i = 0; g_scene && i < g_scene->nwall; i++) {
        const scene_wall *w = &g_scene->wall[i];
        float z = r->p[path_nearest(r, w->x, w->y)][2] + 80.0f;
        for (int k = 0; k < 4; k++) {
            float t = (float)k / 4.0f;
            guide[n][0] = w->x1 + (w->x2 - w->x1) * t;
            guide[n][1] = w->y1 + (w->y2 - w->y1) * t;
            guide[n][2] = z;
            n++;
        }
    }
    g_guide = guide;
    g_guide_n = n;
}

/* which sample is the car at?  look near the last answer first */
static int s1_path_track(const path *r, float x, float y, int from)
{
    int bi = from;
    float best = 1e30f;
    for (int k = -40; k <= 40; k++) {
        int i = ((from + k) % r->count + r->count) % r->count;
        float dx = r->p[i][0] - x, dy = r->p[i][1] - y;
        float d = dx * dx + dy * dy;
        if (d < best) { best = d; bi = i; }
    }
    if (best > 6000.0f * 6000.0f) bi = path_nearest(r, x, y);
    return bi;
}

/*
 * WHEELS AND SHADOW (0x15c0c, once a frame for the player's car).
 *
 * Each of the car's blocks has a record of three angles and a position, and
 * the game turns the wheel blocks there: about the axle by speed / 15 of the
 * engine's 2048-a-turn units per FRAME -- at the game's frame rate that is the
 * wheel rolling without slipping, which is what the port does -- and the two
 * front wheels about the vertical by  steer / (steer limit x 1.5)  radians:
 * always 38 degrees at full lock, however little the car really steers at
 * speed.  (The same routine leans the body blocks on the suspension, +0x4e0
 * and +0x4e8: s1_suspension_step.)
 *
 * The shadow is SHADOW.3DX, one see-through rectangle (material routine 224:
 * it darkens what is under it through MAPn.SMG), a separate object that is
 * given the car's place, heading and tilt and the height of the ground.  The
 * game draws back to front and so puts it 2 units under the road; the port
 * has a depth buffer, so it lies on the road and wins ties instead.
 */
car_pose      g_ppose;
scene_object *g_pshadow;

/*
 * THE BODY ON ITS SUSPENSION (0x168a4, drawn by 0x15c0c).  Each wheel has a
 * deflection, at most 18 units either way, that is kicked by the car's
 * change of speed (front one way, rear three times as much the other) and by
 * how hard it is cornering (left against right), swings at 2 Hz and dies
 * away.  The four body blocks are then dropped by the average, pitched by
 * twice atan((front right - rear right) / wheelbase) and rolled by four
 * times atan((front left - front right) / track): the nose dips under
 * braking, lifts under power, and the body leans in the bends.
 */
static struct { float phase, lat, lng; int defl; } g_susp[4];
static float g_susp_prev_speed;

void s1_suspension_step(car_pose *w, const s1_car_state *c, const mesh *mm, float dt)
{
    /* the change of speed over one GAME frame (1/30 s), not one 1/50 s step */
    float a = (c->speed - g_susp_prev_speed) * 0.00175f * (50.0f / 30.0f);
    float b = (c->turn / dt) * c->speed * c->speed * 1.5e-9f;
    g_susp_prev_speed = c->speed;
    for (int n = 0; n < 4; n++) {                 /* front-left, rear-left, front-right, rear-right */
        /* the game divides these by the FRAME time, so its cars leaned more
           on a faster PC; the port takes a 30 frames/s machine (as for the
           props), not its own 50 steps a second */
        const float frame = 1.0f / 30.0f;
        float lng = ((n & 1) ? a * 3.0f : -a) / frame, lat = ((n & 2) ? b : -b) / frame;
        if (fabsf(g_susp[n].lat) < fabsf(lat)) { g_susp[n].phase = 0.0f; g_susp[n].lat = lat; }
        if (fabsf(g_susp[n].lng) < fabsf(lng)) {
            g_susp[n].phase = 0.0f;
            g_susp[n].lng = (g_susp[n].lng - lng) * s1_drive_damp(0x3d) + lng;
        }
        int d = (int)(cosf(g_susp[n].phase * 12.566371f + 3.1415927f) * (g_susp[n].lat + g_susp[n].lng));
        g_susp[n].defl = d > 18 ? 18 : d < -18 ? -18 : d;
        g_susp[n].lat *= s1_drive_damp(61);
        if (fabsf(g_susp[n].lat) < 2.0f) g_susp[n].lat = 0.0f;
        g_susp[n].lng *= s1_drive_damp(71);
        if (fabsf(g_susp[n].lng) < 2.0f) g_susp[n].lng = 0.0f;
        g_susp[n].phase += dt;
    }
    float track = 2.0f * (mm->track_half > 0.0f ? mm->track_half : 226.0f);
    float wb = mm->wheelbase > 0.0f ? mm->wheelbase : 935.0f;
    w->body_drop  = (float)((g_susp[0].defl + g_susp[1].defl + g_susp[2].defl + g_susp[3].defl) / 4);
    /* the game's track width (+0x2e4) is  -(front-left x - front-right x),
       and the model's +X is the car's left, so it is NEGATIVE: the two minus
       signs cancel.  (First port had one of them, and the car leaned into
       the bend like a motorbike -- Danik.) */
    w->body_roll  = atanf((float)(g_susp[0].defl - g_susp[2].defl) / track) * 4.0f;
    w->body_pitch = atanf((float)(g_susp[2].defl - g_susp[3].defl) / wb) * 2.0f;
}

void s1_wheels_step(car_pose *w, float speed, float steer_part, float dt)
{
    w->env_scroll = fmodf(w->env_scroll + speed * dt * (w->env ? 0.03f : 0.002f), 256.0f);
    w->spin -= speed * dt / 108.6f;                 /* = speed x 3 units a second */
    w->spin = fmodf(w->spin, 6.2831853f);
    w->steer = steer_part / 1.5f;
}

/*
 * THE CRASH (0x16c90 decides, 0x18518 states 2 and 1 play it).
 *
 * Hitting a wall is a crash when   speed x (angle off the road / 90 degrees)
 * is more than the car's maxspd x 0.3 -- flat out, that is anything over 27
 * degrees.  Then (state 2, once): the car keeps 0.6 of its speed, is pointed
 * straight down the road, and is thrown up at 3000 units/s turning over at
 * 12 rad/s nose-over-tail and 12 rad/s sideways, and the game cuts to its low
 * chase view.  After that (state 1, every frame): gravity is 6000 units/s per
 * second, both turning rates die away (damp[97]); each time it comes down it
 * puffs smoke, bounces with 0.4 of its speed, is set level again and given a
 * small wobble (+-0.6 and -1 rad/s); the fourth landing ends it and the view
 * goes back.  All the while the throttle, the skid model and the wall
 * response are off (each tests the state), and the shadow stays flat.
 */
struct crash g_crash;

/* one 1/50 s step of the race */
void s1_rumble_step(float dt)
{
    const s1_car_state *c = &g_pc;
    float low = 0.0f, high = 0.0f;
    if (g_kick.hold > 0.0f) g_kick.hold -= dt;
    else {                                           /* a knock dies away in about a fifth of a second */
        g_kick.low -= dt * 5.0f;  if (g_kick.low < 0.0f) g_kick.low = 0.0f;
        g_kick.high -= dt * 5.0f; if (g_kick.high < 0.0f) g_kick.high = 0.0f;
    }
    if (!g_crash.on) {
        float v = c->speed / 8000.0f;
        if (v > 1.0f) v = 1.0f;
        int on_grass = c->grass[0] + c->grass[1] + c->grass[2] + c->grass[3];
        if (on_grass && v > 0.02f) {
            float jolt = (float)(((int)c->x + (int)c->y) & 15) / 15.0f;
            low += (float)on_grass * 0.25f * v * (0.3f + 0.5f * jolt);
            high += (float)on_grass * 0.25f * v * 0.15f;
        }
        if (g_skidding && !c->launch) {
            float s = c->slide / 3000.0f;
            high += 0.25f + 0.3f * (s > 1.0f ? 1.0f : s);
        }
        if (c->lock != 0.0f) { high += 0.2f; low += 0.15f; }
        if (c->launch) { high += 0.4f; low += 0.15f; }
        if (c->spin) low += 0.3f;
    }
    low += g_kick.low; high += g_kick.high;
    g_rumble_low = low > 1.0f ? 1.0f : low;
    g_rumble_high = high > 1.0f ? 1.0f : high;
}

/*
 * THE CRASH (0x18518, states 2 and 1).  The wall routine only says that one is due
 * (0x19468: nothing while the car is in another state): the car keeps its knock and drives one
 * more frame, without the pedal but with the wheel, and the crash begins where that frame's
 * states are looked at, after the skid.  Its first step is taken there and then.
 */
void s1_crash_hit(void)
{
    if (g_crash.on || g_pc.launch || getenv("OS_NOCRASH")) return;
    memset(&g_crash, 0, sizeof g_crash);
    g_crash.on = S1_CRASH_DUE;
}

static void s1_crash_begin(void)
{
    g_crash.on = S1_CRASH_ON;
    g_crash.view = g_view;
    g_crash.vy = 3000.0f;
    g_crash.pitch_rate = g_crash.roll_rate = 12.0f;
    rumble_kick(1.0f, 1.0f, 0.4f);
    g_pc.speed = (float)(g_pc.speed * 0.6);
    const scene_dir *d = nearest_dir(g_pc.x, g_pc.y);
    if (d) g_pc.yaw = d->angle;
    g_pc.drift = 0.0f; g_pc.spin = 0;
    s1_view_change(S1_CRASH_VIEW);
    snd_play(SND_DENT);                             /* 0x18540 */
    s1_comment(9, 3, 0.5f);
    printf("crash at %.0f km/h, total time %.2f\n", s1_drive_kmh(&g_pc) / 0.6f, g_total_time);
}

/* the height is in whole units, like the car's place */
void s1_crash_step(float dt)
{
    if (!g_crash.on) return;
    if (g_crash.on == S1_CRASH_DUE) s1_crash_begin();
    g_crash.height = (float)(int)((double)g_crash.vy * dt + g_crash.height);
    g_crash.vy = (float)(g_crash.vy - (double)dt * 6000.0);
    g_crash.pitch_rate *= s1_drive_damp(97);
    g_crash.pitch = (float)((double)g_crash.pitch_rate * dt + g_crash.pitch);
    g_crash.roll_rate *= s1_drive_damp(97);
    g_crash.roll = (float)((double)g_crash.roll_rate * dt + g_crash.roll);
    if (g_crash.height > 0.0f) return;
    g_crash.bounces++;
    rumble_kick(1.0f / (float)g_crash.bounces, 0.6f / (float)g_crash.bounces, 0.15f);
    g_crash.height = 0.0f;
    g_crash.vy = (float)-(g_crash.vy * 0.4);
    g_crash.pitch = g_crash.roll = 0.0f;
    g_crash.roll_rate = (g_crash.bounces & 1) ? -0.6f : 0.6f;
    g_crash.pitch_rate = -1.0f;
    if (g_crash.bounces > 3) {
        g_crash.on = 0;
        s1_view_change(g_crash.view);
    }
}

void s1_player_sync(void)
{
    if (!g_pobj) return;
    g_pobj->x = g_pc.x; g_pobj->y = g_pc.y; g_pobj->z = g_pc.z;
    /*
     * THE MODEL'S NOSE IS LOCAL -Z.  The wide, tall wheels (radius 109) sit at
     * z = +490 and the smaller ones (94) at z = -445, and on these mid-engined
     * cars the big wheels are the REAR ones.  (First reading had it the other
     * way round and Danik found himself looking at the headlights.)
     * place() sends local +Z to yaw + 90 degrees, so local -Z points along
     * yaw - 90, which is exactly the car's heading (sin yaw, -cos yaw).
     * With the nose at -Z the model's +X is the car's LEFT, hence the signs.
     */
    g_pobj->yaw = g_pc.yaw + g_pc.drift;
    g_pobj->pitch = -g_pc.pitch;
    g_pobj->roll = -g_pc.roll;
    /*
     * 0x173a9: WHICH OF A CAR TEXTURE'S 8 FRAMES.  Record +0x20 is
     *     paint job (0 / 0x8000)  |  0x4000 when NOT braking  |  0x2000 at or under 4000 units/s
     * and the frame is that >> 13: +4 = second paint job, +2 = brake lights
     * off, +1 = slow (the wheel's still picture; the other is its blur).
     */
    g_pobj->phase = g_spec[g_spec_now].livery | (g_pc.brake == 0.0f ? 0x4000 : 0)
                  | (g_pc.speed <= 4000.0f ? 0x2000 : 0);
    g_pobj->pose = &g_ppose;
    /* 0x1813c: the reflection picture goes by the kind of the lap marker the
       car is in -- 0 the sky, 1 (a tunnel) the lights, 2 the third picture */
    {
        int kind = g_nmark ? g_mark[g_mark_at].kind : 0;
        g_ppose.env = kind == 0 ? 0 : kind == 1 ? 0x8000 : 0xff00;
    }
    const float pitch = g_pshadow ? g_pshadow->pitch : 0.0f, roll = g_pshadow ? g_pshadow->roll : 0.0f;
    shadow_follow(g_pshadow, g_pobj);
    if (g_crash.on) {                   /* 0x15c0c: thrown up and tumbling, nose up first; the shadow keeps the tilt it had */
        g_pobj->z += g_crash.height;
        g_pobj->pitch -= g_crash.pitch;
        g_pobj->roll += g_crash.roll;
        if (g_pshadow) { g_pshadow->pitch = pitch; g_pshadow->roll = roll; }
    }
}

/* a car just put down: on its four wheels (0x15aa8).  A wheel over nothing drivable gets the height given */
void s1_player_stand(float height)
{
    g_contact.ready = 0;
    g_pc.z = (float)(int)height;
    s1_player_wheels();
    s1_player_height();
}

/*
 * Put the car on the road near a path sample, standing still: on the road's
 * centre line and facing along it, both taken from the track file's own
 * road-direction points -- which is what the game does at the start (0x136c8).
 */
void s1_player_reset(const path *r, int sample)
{
    int i = (sample % r->count + r->count) % r->count, j = (i + 1) % r->count;
    s1_car_spec keep = g_pc.spec;
    float wb = g_pc.wheelbase, rear = g_pc.axle_rear;
    s1_drive_init(&g_pc, &keep, wb, rear);
    g_pc.x = (float)(int)r->p[i][0];                 /* (whole units: s1_sim_drive.c) */
    g_pc.y = (float)(int)r->p[i][1];
    g_pc.yaw = atan2f(r->p[j][0] - r->p[i][0], -(r->p[j][1] - r->p[i][1]));
    const scene_dir *d = nearest_dir(g_pc.x, g_pc.y);
    if (d) {
        g_pc.x = (float)(int)d->x; g_pc.y = (float)(int)d->y;
        /* face the way the lap goes, whichever way the point was authored */
        float fx = sinf(d->angle), fy = -cosf(d->angle);
        float along = fx * sinf(g_pc.yaw) + fy * -cosf(g_pc.yaw);
        g_pc.yaw = d->angle + (along < 0.0f ? (float)M_PI : 0.0f);
    }
    g_pat = i;
    g_chase.init = 0;
    g_pc.surface = 0.0f;
    if (g_pobj) s1_player_stand(r->p[i][2]);
    s1_player_sync();
}
static int g_art_model = -1, g_art_livery;
/* choose which car is driven: the row of CARS.DTR, and its model */
void s1_player_car(const path *r, int which)
{
    if (g_nspec == 0) return;
    g_spec_now = (which % g_nspec + g_nspec) % g_nspec;
    const s1_car_spec *sp = &g_spec[g_spec_now];
    int model = atoi(sp->name + 4);                 /* "AUTO03" -> 3 */
    if (model < 0 || model > 6 || !s1_car_mesh_ok[model]) model = 0;
    const mesh *mm = &s1_car_mesh[model];
    float px = g_pc.x, py = g_pc.y, pz = g_pc.z, pyaw = g_pc.yaw;
    int had = (g_pobj != NULL);
    s1_drive_init(&g_pc, sp, mm->wheelbase > 0 ? mm->wheelbase : 935.0f, mm->wheelbase > 0 ? mm->axle_rear : 490.0f);
    if (!g_pobj) {
        g_pobj = &g_car[g_ncar++];
        memset(g_pobj, 0, sizeof *g_pobj);
        g_pshadow = shadow_new(g_pobj);
    }
    g_pobj->m = mm;
    g_pobj->v = model;
    g_pobj->phase = sp->livery;                     /* the second paint job: frame 4 of 8 */
    s1_cockpit_load(model, sp->livery != 0);
    s1_dash_load(model);
    g_art_model = model; g_art_livery = sp->livery != 0;
    g_pobj->radius = 1200.0f;

    /*
     * The body's corners, as the game builds them (0x136c8): each WHEEL's
     * position, moved outward along the car -- 250 units ahead of the front
     * wheels, 150 behind the rear ones.  Sideways they are at the wheels,
     * 226 units out, which is narrower than the bodywork: a car can lean its
     * flank on a wall.
     *
     * Do not measure the width off the model.  On track 4 the nose block
     * carries the headlight beam, a see-through fan 1600 units to each side
     * and 4000 ahead; taking the model's extent made the BEAM solid, and the
     * car stopped against walls it was nowhere near (Danik: "the headlight
     * effect is part of the collision system").
     */
    float half = mm->track_half > 0.0f ? mm->track_half : 226.0f;
    float zf = mm->axle_front + 250.0f;     /* forward of the car's origin */
    float zr = mm->axle_rear + 150.0f;      /* behind it */
    g_corner[0][0] = -half; g_corner[0][1] =  zf;
    g_corner[1][0] = -half; g_corner[1][1] = -zr;
    g_corner[2][0] =  half; g_corner[2][1] =  zf;
    g_corner[3][0] =  half; g_corner[3][1] = -zr;

    s1_opp_assign_cars();
    if (had) { g_pc.x = px; g_pc.y = py; g_pc.z = pz; g_pc.yaw = pyaw; s1_player_sync(); }
    else s1_player_reset(r, 2);
    printf("car %d: %s  top speed %.0f km/h, %d gears, %s, grip %.2f\n",
           g_spec_now, sp->name, sp->maxspd * 340.0f / 21000.0f, sp->nshift,
           sp->automatic ? "automatic" : "manual (A / Z)", sp->grip);
    fflush(stdout);
}

/*
 * WALLS -- the game's own collision, 0x11e74 / 0x11f98 / 0x16b88 / 0x16c90.
 *
 *  1. each of the body's four corners is tested: is it still on the track?
 *  2. for a corner that is not, the nearest wall segment is looked up and the
 *     corner is moved along that wall's normal to 30 units inside the wall's
 *     line -- straight back onto the track (one departure from the game
 *     here, explained at the push);
 *  3. the car is moved by the largest push in x and the largest in y;
 *  4. the wall response (s1_drive_hit_wall): speed lost by how squarely the car
 *     is heading into the wall, the nose swung away from it by which FRONT
 *     corner is out, and a shove along the push.
 *
 * So you can drive anywhere the track pieces go -- verges included -- and
 * what stops you is the wall, at the angle the wall really has.
 */
static struct { int hit, side; float x, y, angle; } g_push;       /* +0x40..+0x50: this frame's push off a wall */

/* 0x11e74, 0x11f98, 0x16b88: the corners, and the car put back on the track */
static void s1_player_walls(void)
{
    s1_car_state *c = &g_pc;
    int out[4], any = 0;
    float px[4], py[4], wall_angle = 0.0f;
    g_push.hit = 0;
    for (int k = 0; k < 4; k++) {
        float at[2];
        s1_drive_corner(c, -g_corner[k][0], -g_corner[k][1], c->yaw, at);
        px[k] = at[0]; py[k] = at[1];
        out[k] = !on_track(px[k], py[k]);
        any |= out[k];
    }
    c->corner_out[0] = out[0]; c->corner_out[1] = out[2];       /* (the steering's, next step) */
    if (!any) return;

    float mx = 0.0f, my = 0.0f;
    for (int k = 0; k < 4; k++) {
        if (!out[k]) continue;
        const scene_wall *w = nearest_wall(px[k], py[k]);
        if (!w) continue;
        float nx = cosf(w->angle), ny = -sinf(w->angle);        /* the wall's normal */
        float across = (px[k] - w->x) * nx + (py[k] - w->y) * ny;
        /*
         * WHERE THE CORNER IS PUT BACK TO: 30 units inside the wall's line,
         * the whole way in one go.
         *
         * The game (0x11f98) puts it 30 units on the OTHER side of the line
         * from where it is.  That is the same thing for a corner that has gone
         * through the wall -- but not on the inside of a bend, where the wall
         * segments are straight chords and the track's surface ends up to 130
         * units short of them.  A corner in that sliver is off the track but
         * still inside the line; "the other side" then throws it OUT through
         * the wall, and the next frame back in, for ever.  That was the car
         * "stuck inside the wall" and the "invisible wall" in track 4's bend
         * (Danik).  So this is a deliberate departure: `side` says which way
         * is in (measured once per wall, see walls_prepare), a corner is only
         * ever moved inwards, and one that is already inside the line by 30
         * is left alone.
         */
        float in = g_wall_in[w - g_scene->wall];
        float depth = across * in;            /* >0 = inside the line */
        if (depth >= 30.0f) continue;
        float push[2];
        s1_drive_wall_push(px[k] - w->x, py[k] - w->y, w->angle, 30.0f * in, push);
        float qx = push[0], qy = push[1];
        if (fabsf(qx) > fabsf(mx)) { mx = qx; wall_angle = w->angle; }
        if (fabsf(qy) > fabsf(my)) { my = qy; wall_angle = w->angle; }
    }
    if (mx == 0.0f && my == 0.0f) return;        /* off the surface but not at a wall */
    c->x += mx;
    c->y += my;
    /* front-right out swings the nose left (+), front-left out swings it right */
    if (getenv("OS_HITDUMP"))
        printf("hit t=%d at (%.0f, %.0f) corners out %d%d%d%d  push (%.0f, %.0f)  %.0f km/h\n",
               g_pat, c->x, c->y, out[0], out[1], out[2], out[3], mx, my, s1_drive_kmh(c));
    g_wall_hits++;
    g_push.hit = 1; g_push.x = mx; g_push.y = my; g_push.angle = wall_angle;
    g_push.side = out[2] - out[0];
}

/* 0x16c90: what the wall does to the car's motion */
static void s1_player_wall_hit(void)
{
    s1_car_state *c = &g_pc;
    if (!g_push.hit) return;
    if (g_crash.on || c->launch) return;                /* 0x16cdf: in the air, or its wheels spinning off the line: no response */
    int crash = 0;
    {
        /* 0x16c90: a crash, or only a knock? */
        const scene_dir *d = nearest_dir(c->x, c->y);
        /* never in a tunnel, or wherever the lap marker's kind is not 0 (0x16d7e) */
        const int kind = g_nmark ? g_mark[g_mark_at].kind : 0;
        if (d && kind == 0 && s1_drive_wall_crash(c, d->angle)) { s1_crash_hit(); crash = g_crash.on != 0; }
    }
    if (!crash) g_snd_wall = snd_play_once(SND_WALL, g_snd_wall);   /* unless it is still sounding */
    {
        const float before = c->speed;
        s1_drive_hit_wall(c, g_push.x, g_push.y, (float)g_push.side, g_push.angle);
        float lost = (before - c->speed) / 4000.0f;      /* a scrape costs next to nothing, a square hit most of the speed */
        if (lost < 0.0f) lost = 0.0f;
        if (lost > 1.0f) lost = 1.0f;
        rumble_kick(0.2f + 0.8f * lost, 0.2f + 0.5f * lost, 0.05f + 0.15f * lost);
    }
}

void s1_player_env(const path *r)
{
    s1_car_state *c = &g_pc;
    {
        g_pat = s1_path_track(r, c->x, c->y, g_pat);
    }
    /* 0x15aa8: the lap's markers, the walls, the four wheels on the ground; 0x15af8: the other
       cars, which move it once it stands */
    s1_markers_step(c);
    s1_player_walls();
    if (g_pobj) s1_player_wheels();
    s1_player_wall_hit();
    if (g_pobj) s1_player_height();
    s1_player_collide();
    s1_attack_step();
    s1_player_sync();
    if (g_pshadow && g_contact.ready && !g_crash.on) g_pshadow->z = g_contact.ground + 4.0f;
}

/* THE PLAYER'S CAR'S STATE (engine/state.h): the car's record, its wheels and suspension, the
   camera behind it, a crash in hand.  Which car it is and its drawn object are the set-up's. */
void s1_player_state_list(os_state *io)
{
    os_state_var(io, g_pc); os_state_var(io, g_chase);
    os_state_var(io, g_spec_now); os_state_var(io, g_pat); os_state_var(io, g_wall_hits);
    os_state_var(io, g_corner);
    car_pose_state_list(io, &g_ppose);
    os_state_var(io, g_susp); os_state_var(io, g_susp_prev_speed);
    os_state_var(io, g_crash); os_state_var(io, g_push);
    os_state_var(io, g_art_model); os_state_var(io, g_art_livery);
}
