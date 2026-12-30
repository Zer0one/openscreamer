/*
 * s1_sim_collision.c - cars against cars, and the four wheels on the ground.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>

#include "host/port.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/track.h"
#include "screamer/s1_race.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_collision.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

/*
 * CAR AGAINST CAR, from the game (0x12378 / 0x173f8 / 0x17818 for the player,
 * 0x126e4 / 0x1cffc / 0x1d1f0 between opponents, 0x1e404 for overtaking).
 *
 * Every car is TWO CIRCLES on its centre line, built (0x136c8, 0x142e8) from the BODY's
 * corners, not from the axles: the nose is 250 units ahead of the front
 * wheels and the tail 150 behind the rear ones (the same corners the wall
 * test uses).  With L that whole length, the two circles sit a quarter of
 * L in from each end and are a quarter of L in radius -- 334 units on
 * AUTO00, against a half-width of 364.  Two cars touch when a circle of one overlaps a circle of the other.
 *
 * Whole numbers all of it: the circles' places, the distances, how far a car is moved.
 */
#define S1_WHOLE(v) ((float)(int)(v))          /* cut, as the program cuts (0x4d7b4) */
#define S1_TOUCHING 1500                        /* cars further apart than this, along either axis, are not looked at */

static void s1_circle_places(const mesh *mm, int *front, int *rear)
{
    const int nose = -(int)(mm->axle_front + 250.0f), tail = (int)(mm->axle_rear + 150.0f);
    *front = nose + (tail - nose) / 4;
    *rear  = tail + (nose - tail) / 4;
}

int s1_car_radius(const mesh *mm)
{
    int front, rear;
    s1_circle_places(mm, &front, &rear);
    return abs((front - rear) / 2);
}

/* 0x17c5c, 0x1ce28 */
void s1_car_circles(const mesh *mm, float x, float y, float yaw, float circle[2][2])
{
    int along[2];
    s1_circle_places(mm, &along[0], &along[1]);
    for (int k = 0; k < 2; k++) {
        s1_drive_turn(circle[k], 0.0f, (float)along[k], -yaw);
        circle[k][0] += x; circle[k][1] += y;
    }
}

/* how one circle lies from another: from b to a, and how far */
typedef struct { int x, y, far; } s1_apart;

static s1_apart s1_circles_apart(const float a[2], const float b[2])
{
    s1_apart d = { (int)a[0] - (int)b[0], (int)a[1] - (int)b[1], 0 };
    d.far = (int)sqrt((double)d.x * d.x + (double)d.y * d.y);
    return d;
}

static int s1_near(float ax, float ay, float bx, float by)
{
    return abs((int)ax - (int)bx) < S1_TOUCHING && abs((int)ay - (int)by) < S1_TOUCHING;
}

/* 0x224bc: on which side of a car something is.  Bit 0: to its left; bit 1: behind it */
static int s1_side(float x, float y, float yaw, float to_x, float to_y)
{
    float at[2];
    s1_drive_turn(at, to_x - x, to_y - y, yaw);
    return (at[0] > 0.0f ? 1 : 0) | (at[1] > 0.0f ? 2 : 0);
}

static float   g_player_circle[2][2];              /* +0x52c, +0x538 */
static int     g_player_radius;                    /* +0x544 */
static float   g_crash_last = -1.0f;               /* when the CRASH sample was last started */

/* 0x17818 opens with the CRASH sample, started afresh on every frame of
   contact; the port steps 50 times a second, so at the game's 30 */
static void s1_knock(void)
{
    if (g_race_clock < g_crash_last || g_race_clock - g_crash_last >= 1.0f / 30.0f) {
        snd_play(SND_CRASH);
        rumble_kick(0, 0.55f, 0.35f, 0.1f);
        g_crash_last = g_race_clock;
    }
}

/*
 * The player touches an opponent (0x17818).  `d` lies from the
 * opponent's circle to the player's, `reach` is the two radii.
 *
 *  - It is the OPPONENT that is moved out of the way -- unless that would put
 *    it off the track, in which case the player is moved instead, and that is all.
 *  - Opponent in front (the player ran into it): it is shoved on at half the
 *    player's speed and knocked round by speed/10000 radians; the player
 *    loses 5% of its speed for every frame of contact, is shoved back at
 *    0.21 of its speed and has its nose pushed away from the other car.
 *  - Opponent behind (it ran into the player): it drops to 70% of its speed.
 */
static void s1_player_hits(s1_opponent *o, s1_apart d, int reach)
{
    s1_car_state *c = &g_pc;
    g_car_contact = 1;
    s1_knock();
    if (!d.far) d.far = 1;
    const float nx = (float)((double)d.x / d.far), ny = (float)((double)d.y / d.far);
    const double by_x = (double)reach * nx - d.x, by_y = (double)reach * ny - d.y;
    if (!on_track(S1_WHOLE(o->x - by_x), S1_WHOLE(o->y - by_y))) {
        c->x = S1_WHOLE(c->x + by_x);
        c->y = S1_WHOLE(c->y + by_y);
        return;
    }
    if (s1_side(c->x, c->y, c->yaw, o->x, o->y) & 2)
        o->speed = (float)(o->speed * 0.7);
    else {
        const int side = s1_side(o->x, o->y, o->yaw, c->x, c->y);
        float turn = (float)(c->speed * 0.0001);
        if (turn > 1.5707964f) turn = 1.5707964f;
        o->shove = (float)(c->speed * 0.5);
        o->spin = (side & 2 ? 1.0f : -1.0f) * (side & 1 ? 1.0f : -1.0f) * turn;
        c->shove = (float)(c->speed * 0.21);
        c->shove_x = nx; c->shove_y = ny;
        c->yaw_rate = (float)(c->speed * (side & 1 ? 0.0002 : -0.0002));
        c->speed = (float)((double)s1_drive_damp(90) * c->speed);
        g_wall_hits++;
    }
    o->shove_x = -nx; o->shove_y = -ny;
    o->offx = S1_WHOLE(o->offx - by_x);
    o->offy = S1_WHOLE(o->offy - by_y);
}

/*
 * IN THE NETWORK GAME (0x12424, 0x175cc, 0x17b44) each machine looks after its own car alone, once a
 * picture's exchange.  Whoever says he touches this car shoves it, the way he was not pushed himself.
 * Of the others who are near and not in a crash each pair of circles that meet puts this car back to
 * where they do not, and shoves it.  No speed is lost, and nothing of the other car is changed: it is told.
 */
static void s1_player_meets(void)
{
    const float strength = 5000.0f;
    s1_car_state *c = &g_pc;
    int near_by[S1_OPP_MAX];
    unsigned who = 0;
    float push[2] = { 0.0f, 0.0f };
    const int me = s1_race_link_place();
    for (int k = 0; k < g_nopp; k++) near_by[k] = s1_near(c->x, c->y, g_opp[k].x, g_opp[k].y);
    for (int k = 0; k < g_nopp; k++) {
        const s1_link_car *o = s1_race_link_other(k);
        if (!o || !g_opp[k].obj) continue;
        if (o->flags >> me & 1) {
            s1_knock();
            c->shove = strength;
            c->shove_x = -o->push_x; c->shove_y = -o->push_y;
            continue;
        }
        if (!near_by[k] || (o->flags & S1_LINK_CRASHED)) continue;
        const int reach = g_player_radius + s1_car_radius(g_opp[k].obj->m);
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                s1_apart d = s1_circles_apart(g_player_circle[a], g_opp[k].circle[b]);
                if (d.far >= reach) continue;
                if (!d.far) d.far = 1;
                s1_knock();
                c->shove = strength;
                c->shove_x = push[0] = (float)((double)d.x / d.far);
                c->shove_y = push[1] = (float)((double)d.y / d.far);
                c->x = S1_WHOLE((double)reach * c->shove_x - d.x + c->x);
                c->y = S1_WHOLE((double)reach * c->shove_y - d.y + c->y);
                who |= 1u << (k < me ? k : k + 1);
                break;
            }
    }
    g_car_contact = who != 0;
    s1_race_link_touched(who, push[0], push[1]);
}

/* 0x17c5c, 0x12378, 0x173f8: the player against every opponent, and not while it is in a crash or its wheels spin off the line */
void s1_player_collide(void)
{
    const s1_car_state *c = &g_pc;
    if (!g_pobj) return;
    s1_car_circles(g_pobj->m, c->x, c->y, c->yaw, g_player_circle);
    g_player_radius = s1_car_radius(g_pobj->m);
    if (g_crash.on || c->launch) return;
    if (s1_race_linked()) {
        if (s1_race_link_touching()) s1_player_meets();
        s1_drive_approach(&g_hitcar, (float)g_car_contact, 0x32);
        return;
    }
    int near_by[S1_OPP_MAX];                       /* (from where the player is before any of them moves it) */
    for (int k = 0; k < g_nopp; k++) near_by[k] = g_opp[k].obj && g_opp[k].full && s1_near(c->x, c->y, g_opp[k].x, g_opp[k].y);
    g_car_contact = 0;
    for (int k = 0; k < g_nopp; k++) {
        s1_opponent *o = &g_opp[k];
        if (!near_by[k] || o->crash) continue;
        const int reach = g_player_radius + s1_car_radius(o->obj->m);
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                const s1_apart d = s1_circles_apart(g_player_circle[a], o->circle[b]);
                if (d.far >= reach) continue;
                s1_player_hits(o, d, reach);
                break;
            }
    }
    /* +0x7c4 eases to 1 while touching a car, to 0 when not; the commentator speaks when it is over 0.8 */
    s1_drive_approach(&g_hitcar, (float)g_car_contact, 0x32);
}

/* 0x126e4, 0x1cffc, 0x1d1f0: opponent k and the ones after it: at every meeting of two circles the faster
   of the two drops to their average speed, and the other is moved over */
void s1_opponents_collide(int k)
{
    s1_opponent *o = &g_opp[k];
    if (!o->obj) return;
    for (int j = k + 1; j < g_nopp; j++) {
        s1_opponent *q = &g_opp[j];
        if (!q->obj || !q->full || !s1_near(o->x, o->y, q->x, q->y)) continue;
        const int reach = s1_car_radius(o->obj->m) + s1_car_radius(q->obj->m);
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                s1_apart d = s1_circles_apart(o->circle[a], q->circle[b]);
                if (d.far >= reach) continue;
                if (!d.far) d.far = 1;
                const float average = (float)(((double)o->speed + q->speed) * 0.5);
                if (q->speed <= o->speed) o->speed = average; else q->speed = average;
                const float nx = (float)((double)d.x / d.far), ny = (float)((double)d.y / d.far);
                q->offx = S1_WHOLE(q->offx - ((double)reach * nx - d.x));
                q->offy = S1_WHOLE(q->offy - ((double)reach * ny - d.y));
            }
    }
}

/*
 * 0x1e404: OVERTAKING.  The opponent looks three radii ahead of
 * itself; if the player is there and going slower, it moves its line
 * over by just enough to clear -- that is all its steering is.
 */
void s1_opponent_overtakes(s1_opponent *o)
{
    const s1_car_state *c = &g_pc;
    if (!g_pobj || !o->obj) return;
    const int radius = s1_car_radius(o->obj->m), reach = radius * 2 + g_player_radius;
    const float ahead[2] = { S1_WHOLE(sin(o->yaw) * (radius * 3) + o->x), S1_WHOLE(o->y - cos(o->yaw) * (radius * 3)) };
    if (abs((int)ahead[0] - (int)c->x) >= 5000 || abs((int)ahead[1] - (int)c->y) >= 5000) return;
    for (int a = 0; a < 2; a++) {
        s1_apart d = s1_circles_apart(ahead, g_player_circle[a]);
        if (d.far >= reach || c->speed >= o->speed) continue;
        d.far++;
        const float nx = (float)((double)d.x / d.far), ny = (float)((double)d.y / d.far);
        o->offx = S1_WHOLE(o->offx + ((double)reach * nx - d.x));
        o->offy = S1_WHOLE(o->offy + ((double)reach * ny - d.y));
    }
}

/*
 * THE FOUR WHEELS ON THE GROUND.  Wheels are front-left, rear-left,
 * front-right, rear-right; every place and height is a whole number.
 *
 * 0x11a30, once a frame when the walls have had their say and before what
 * they do to the car's motion:
 *  - where a wheel is: its place in the model, drawn in by |cos roll|
 *    sideways and |cos pitch| lengthways, turned by the car's heading plus
 *    the angle its body is skidding at (+0x128);
 *  - its height: that of the first DRIVABLE surface found under it (a
 *    record-run-0 piece; 0x11c00).  A wheel over nothing drivable keeps the
 *    height it had, and what it stood on;
 *  - a FRONT wheel on a GRASS piece (name's fourth letter 'e') raises the
 *    flag that makes hard braking spin the car and tugs at the steering
 *    (s1_sim_drive.c);
 *  - the same again turned by the heading alone.
 */
void s1_player_wheels(void)
{
    s1_car_state *c = &g_pc;
    const mesh *mm = g_pobj->m;
    const float tr = mm->track_half > 0.0f ? mm->track_half : 226.0f, af = mm->axle_front, ar = mm->axle_rear;
    const float lx[4] = { tr, tr, -tr, -tr }, lz[4] = { -af, ar, -af, ar };
    c->rough = 0;
    for (int n = 0; n < 4; n++) {
        float at[2], h;
        s1_drive_corner(c, lx[n], lz[n], (float)((double)c->yaw + c->drift), at);
        g_contact.at[n][0] = (int)at[0]; g_contact.at[n][1] = (int)at[1];
        if (!g_contact.ready) g_contact.h[n] = g_contact.hc[n] = (int)c->z;
        if (track_under(at[0], at[1], 1, &h)) {
            g_contact.h[n] = (int)h;
            c->grass[n] = g_scene->obj[g_under_obj].m->surface == 'e';     /* the wheel's own flag (+0x2c) */
            if (c->grass[n] && !(n & 1)) c->rough = 1;
        }
        s1_drive_corner(c, lx[n], lz[n], c->yaw, at);
        if (track_under(at[0], at[1], 1, &h)) g_contact.hc[n] = (int)h;
    }
    g_contact.ready = 1;
}

/* the angle whose tangent is a difference of two heights over a length of the car */
static float s1_slope(int up, float along) { return (float)atan((double)(float)up / along); }

/*
 * 0x16698, after the walls: the car's height and tilt of its wheels.
 *  - a wheel on grass is jolted by up to 15 units, up or down, from its own
 *    x + z -- so the car shudders as it moves;
 *  - the car's height is the average of the four (jolts and all), cut to a
 *    whole number, with no smoothing; nose-up is atan((front right - rear
 *    right) / wheelbase) and lean atan((front left - front right) / track)
 *    -- one side and one axle only, as the game has it;
 *  - the shadow's height is the average without the jolts (+0x4ec);
 *  - the chase camera follows the heights without the skid and the jolts
 *    (+0x4d4, +0x4dc), so the picture neither swings with a skid nor shakes
 *    on the grass.
 */
void s1_player_height(void)
{
    s1_car_state *c = &g_pc;
    const mesh *mm = g_pobj->m;
    const float track = 2.0f * (mm->track_half > 0.0f ? mm->track_half : 226.0f), base = mm->axle_front + mm->axle_rear;
    const int *h = g_contact.h, *hc = g_contact.hc;
    int up[4];
    for (int n = 0; n < 4; n++) {
        const int spot = g_contact.at[n][0] + g_contact.at[n][1];
        up[n] = h[n] + (c->grass[n] ? spot & 2 ? -(spot & 15) : spot & 15 : 0);
    }
    g_contact.ground = (float)((h[0] + h[1] + h[2] + h[3]) / 4);
    c->z = (float)((up[0] + up[1] + up[2] + up[3]) / 4);
    c->pitch = s1_slope(up[2] - up[3], base);
    c->roll  = s1_slope(up[2] - up[0], track);                 /* the port's lean is + to the right */
    g_contact.cam_pitch = s1_slope(hc[2] - hc[3], base);
    g_contact.cam_roll  = s1_slope(hc[2] - hc[0], track);
    if (getenv("OS_GROUNDDUMP")) {
        static int n = 0;
        if (n++ % 5 == 0)
            printf("  ground at %.0f, %.0f  %3.0f km/h  wheels %6d %6d %6d %6d  car %6.0f  nose %+5.1f  lean %+5.1f deg%s\n",
                   c->x, c->y, s1_drive_kmh(c), h[0], h[1], h[2], h[3], c->z,
                   c->pitch * 57.3f, c->roll * 57.3f, c->rough ? "  GRASS under a front wheel" : "");
    }
}

/* THE COLLISIONS' STATE (engine/state.h) */
void s1_collision_state_list(os_state *io)
{
    os_state_var(io, g_player_circle); os_state_var(io, g_player_radius); os_state_var(io, g_crash_last);
}
