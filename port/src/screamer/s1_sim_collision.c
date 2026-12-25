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
#include "screamer/s1_sim_player.h"

/*
 * CAR AGAINST CAR, from the game (0x12378 / 0x173f8 / 0x17818 for the player,
 * 0x126e4 / 0x1cffc / 0x1d1f0 between opponents, 0x1e404 for overtaking).
 *
 * Every car is TWO CIRCLES on its centre line, a quarter of the wheelbase in
 * from each axle, each a quarter of the wheelbase in radius (0x136c8 builds
 * them).  Two cars touch when a circle of one overlaps a circle of the other.
 */
void s1_car_circles(const mesh *mm, float x, float y, float yaw,
                        float cx[2], float cy[2], float *radius)
{
    /*
     * 0x136c8 (player) and 0x142e8 (opponents) build them from the BODY's
     * corners, not from the axles: the nose is 250 units ahead of the front
     * wheels and the tail 150 behind the rear ones (the same corners the wall
     * test uses).  With L that whole length, the two circles sit a quarter of
     * L in from each end and are a quarter of L in radius -- 334 units on
     * AUTO00, against a half-width of 364.
     *
     * The port first took a quarter of the WHEELBASE in from each axle (234
     * units): circles a third too small and 250 short of the nose, so a car
     * could put its nose or its flank well inside another before anything
     * happened (Danik).
     */
    float nose = mm->axle_front + 250.0f, tail = mm->axle_rear + 150.0f;
    float quarter = (nose + tail) * 0.25f;
    float fx = sinf(yaw), fy = -cosf(yaw);
    float zf = nose - quarter, zr = -(tail - quarter);       /* distances ahead of the car's origin */
    cx[0] = x + fx * zf; cy[0] = y + fy * zf;
    cx[1] = x + fx * zr; cy[1] = y + fy * zr;
    *radius = quarter;
}

/*
 * The player touches an opponent (0x17818).  `nx, ny` points from the
 * opponent's circle to the player's, `pen` is how far they overlap.
 *
 *  - It is the OPPONENT that is moved out of the way -- unless that would put
 *    it off the track, in which case the player is moved instead.
 *  - Opponent in front (the player ran into it): it is shoved on at half the
 *    player's speed and knocked round by speed/10000 radians; the player
 *    loses 5% of its speed for every frame of contact, is shoved back at
 *    0.21 of its speed and has its nose pushed away from the other car.
 *  - Opponent behind (it ran into the player): it drops to 70% of its speed.
 */
static void s1_player_hits(s1_opponent *o, float nx, float ny, float pen)
{
    s1_car_state *c = &g_pc;
    float px = nx * pen, py = ny * pen;
    g_car_contact = 1;
    /* 0x17818 opens with the CRASH sample, started afresh on every frame of
       contact; the port steps 50 times a second, so at the game's 30 */
    {
        static float last = -1.0f;
        if (g_race_clock < last || g_race_clock - last >= 1.0f / 30.0f) {
            snd_play(SND_CRASH);
            rumble_kick(0.55f, 0.35f, 0.1f);
            last = g_race_clock;
        }
    }
    if (!on_track(o->x - px, o->y - py)) {
        c->x = (float)(int)(c->x + px); c->y = (float)(int)(c->y + py);      /* 0x17adc: whole units */
        return;
    }
    float fx = sinf(c->yaw), fy = -cosf(c->yaw);
    float ahead = (o->x - c->x) * fx + (o->y - c->y) * fy;
    if (ahead >= 0.0f) {
        float ofx = sinf(o->yaw), ofy = -cosf(o->yaw);
        float orx = -cosf(o->yaw), ory = -sinf(o->yaw);          /* its right */
        float rel_x = c->x - o->x, rel_y = c->y - o->y;
        int player_left   = (rel_x * orx + rel_y * ory) < 0.0f;
        int player_behind = (rel_x * ofx + rel_y * ofy) < 0.0f;
        o->shove = c->speed * 0.5f;
        float turn = c->speed * 0.0001f;
        if (turn > 1.5707964f) turn = 1.5707964f;
        o->spin = (player_behind ? 1.0f : -1.0f) * (player_left ? 1.0f : -1.0f) * turn;
        c->shove = c->speed * 0.21f;
        c->shove_x = nx; c->shove_y = ny;
        c->yaw_rate = c->speed * (player_left ? 0.0002f : -0.0002f);
        c->speed *= s1_drive_damp(90);
        g_wall_hits++;
    } else {
        o->speed *= 0.7f;
    }
    o->shove_x = -nx; o->shove_y = -ny;
    o->offx -= px; o->offy -= py;
    o->off_age = 0.0f;
}

void s1_cars_collide(void)
{
    s1_car_state *c = &g_pc;
    if (!g_pobj) return;
    float pcx[2], pcy[2], pr;
    s1_car_circles(g_pobj->m, c->x, c->y, c->yaw, pcx, pcy, &pr);
    /* 0x175aa / 0x177f7: +0x7c4 eases to 1 while touching a car, to 0 when
       not (stiffness 0x32); the commentator speaks when it is over 0.8 */
    {
        float kk = s1_drive_damp(0x32);
        g_hitcar = (g_hitcar - (float)g_car_contact) * kk + (float)g_car_contact;
        g_car_contact = 0;
    }

    for (int k = 0; k < g_nopp; k++) {
        s1_opponent *o = &g_opp[k];
        if (!o->obj) continue;
        float ocx[2], ocy[2], orad;
        s1_car_circles(o->obj->m, o->x, o->y, o->yaw, ocx, ocy, &orad);

        /* the player and this opponent (0x12378: only within 1500 of each other; 0x1740d: and not
           while the player is in a crash or its wheels spin off the line) */
        if (!g_crash.on && !c->launch && fabsf(c->x - o->x) < 1500.0f && fabsf(c->y - o->y) < 1500.0f &&
            fabsf(c->z - o->z) < 600.0f) {
            for (int a = 0; a < 2; a++)
                for (int b = 0; b < 2; b++) {
                    float dx = pcx[a] - ocx[b], dy = pcy[a] - ocy[b];
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (dist < 1.0f) dist = 1.0f;
                    if (dist < pr + orad) {
                        s1_player_hits(o, dx / dist, dy / dist, pr + orad - dist);
                        s1_car_circles(o->obj->m, o->x + 0, o->y + 0, o->yaw, ocx, ocy, &orad);
                        break;
                    }
                }
        }

        /*
         * 0x1e404: OVERTAKING.  The opponent looks three radii ahead of
         * itself; if the player is there and going slower, it moves its line
         * over by just enough to clear -- that is all its steering is.
         */
        {
            float fx = sinf(o->yaw), fy = -cosf(o->yaw);
            float qx = o->x + fx * orad * 3.0f, qy = o->y + fy * orad * 3.0f;
            if (fabsf(qx - c->x) < 5000.0f && fabsf(qy - c->y) < 5000.0f &&
                c->speed < o->speed && fabsf(c->z - o->z) < 600.0f) {
                float thr = orad * 2.0f + pr;
                for (int a = 0; a < 2; a++) {
                    float dx = qx - pcx[a], dy = qy - pcy[a];
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (dist < thr) {
                        dist += 1.0f;
                        o->offx += thr * dx / dist - dx;
                        o->offy += thr * dy / dist - dy;
                        o->off_age = 0.0f;
                    }
                }
            }
        }

        /* this opponent and the ones after it (0x1cffc / 0x1d1f0): the faster
           of the two drops to their average speed, the other is moved over */
        for (int j = k + 1; j < g_nopp; j++) {
            s1_opponent *q = &g_opp[j];
            if (!q->obj) continue;
            if (fabsf(o->x - q->x) >= 1500.0f || fabsf(o->y - q->y) >= 1500.0f) continue;
            float qcx[2], qcy[2], qrad;
            s1_car_circles(q->obj->m, q->x, q->y, q->yaw, qcx, qcy, &qrad);
            for (int a = 0; a < 2; a++)
                for (int b = 0; b < 2; b++) {
                    float dx = ocx[a] - qcx[b], dy = ocy[a] - qcy[b];
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (dist < 1.0f) dist = 1.0f;
                    if (dist >= orad + qrad) continue;
                    float avg = (o->speed + q->speed) * 0.5f;
                    if (q->speed <= o->speed) o->speed = avg; else q->speed = avg;
                    float pen = orad + qrad - dist;
                    q->offx -= dx / dist * pen;
                    q->offy -= dy / dist * pen;
                    q->off_age = 0.0f;
                }
        }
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
