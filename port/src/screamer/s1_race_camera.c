/*
 * s1_race_camera.c - Screamer's cameras.  The player's views, the flight from one to the next,
 * and the trackside cameras.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/port.h"
#include "host/settings.h"
#include "common/draw.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/splines.h"
#include "common/view.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

/*
 * The views the player can choose, in the order of the game's own table at
 * 0x1da0 (seven rows of: key, camera routine, HEIGHT OF THE 3D VIEW, overlay).
 * Row 1 is the cockpit: the bumper cam's camera, but the 3D view is
 * only 132 rows tall and the car's dashboard picture covers the rest.
 *
 * THE PLAYER HAS FOUR VIEWS (Danik, from the original): rows 0, 1, 2 and 6.
 * Rows 3 (trackside: the end of a race and replays), 4 (the intro) and 5 -- a
 * chase from 1400 back and only 100 up, which looks straight at the bumper:
 * the crash -- are in the table but are not offered while driving.  The port
 * offered row 5 for a day; do not put it back.
 */
const s1_cam_view g_views[] = {
    { "bumper cam",       0.0f,   0.0f, 0.0f,    1, 200, 0 },   /* table row 0 */
    { "cockpit",          0.0f,   0.0f, 0.0f,    1, 132, 1 },   /* row 1 */
    { "near chase",    1300.0f, 300.0f, 0.1885f, 0, 200, 0 },   /* row 2 */
    { "far chase",     1700.0f, 300.0f, 0.1257f, 0, 200, 0 },   /* row 6 */
    /* row 5 is not the player's to choose: it is the view the game cuts to
       while the car is CRASHING (0x18584 raises its request flag at 0x1e14) */
    { "crash",         1400.0f, 100.0f, 0.1257f, 0, 200, 0 },   /* row 5 */
};
#define NVIEWS ((int)(sizeof g_views / sizeof g_views[0]))
int   g_view = 2;               /* (table row 2, the near chase, is where the first race starts: 0x1bbb8) */
static int view_named;          /* this race started in the view Default View names: the player's own stays as it was */
float g_camera_hi = 300.0f;

/*
 * CHANGING VIEW (0x19ad8 / 0x19ef0 / 0x1a134).  The game does not cut: it
 * notes how far the old camera was from the new one -- position and the three
 * angles -- and draws from  new camera + that difference  while the
 * difference dies away: position x damp[90] each frame, angles eased to zero
 * with stiffness 0x19.  It is over when every angle's cosine is above 0.99995
 * and every distance under 200 x the frame time; only then does the 3D view
 * take its new height and the overlay appear.
 */
struct swoop g_swoop;

/* one 1/50 s step of the chase camera's easing */
void s1_chase_step(void)
{
    const s1_cam_view *v = &g_views[g_view];
    const s1_car_state *c = &g_pc;
    /* 0x1a53d: it eases to the car's heading (without its skid angle), and to
       the lean and nose-up of the heading-only, jolt-free wheel set */
    const float car_pitch = g_contact.ready ? g_contact.cam_pitch : c->pitch;
    const float car_roll  = g_contact.ready ? g_contact.cam_roll  : c->roll;
    float want_pitch = car_pitch - v->down;
    if (!g_chase.init) {
        g_chase.yaw = c->yaw; g_chase.roll = car_roll; g_chase.pitch = want_pitch;
        g_chase.height = c->z + v->above - v->behind * sinf(g_chase.pitch);
        g_chase.init = 1;
        return;
    }
    float k = s1_drive_damp(0x51);
    g_chase.yaw   = c->yaw     + wrap_pi(g_chase.yaw   - c->yaw)     * k;
    g_chase.roll  = car_roll   + wrap_pi(g_chase.roll  - car_roll)   * k;
    g_chase.pitch = want_pitch + wrap_pi(g_chase.pitch - want_pitch) * k;
    float want_h = c->z + v->above - v->behind * sinf(g_chase.pitch);
    g_chase.height = want_h + (g_chase.height - want_h) * s1_drive_damp(0);
}

/* the camera to draw from: the view's own, plus what is left of a change */
void s1_chase_camera(camera *cam)
{
    s1_view_pose(cam);
    if (g_swoop.on) {
        cam->x += g_swoop.x; cam->y += g_swoop.y; cam->z += g_swoop.z;
        cam->yaw += g_swoop.yaw; cam->pitch += g_swoop.pitch; cam->roll += g_swoop.roll;
        /* during the change the view stays full height; the car is already
           hidden if the view being flown to is one from inside it, as in the
           game (0x1a2ac takes it off the draw list every frame) */
        g_vh = FB_H;
    } else {
        g_vh = g_views[g_view].height * SY + g_tall;      /* (what covers the rest sits at the bottom) */
    }
    g_cy = EYE_LINE * (float)g_vh;
}

static void s1_swoop_done(void)
{
    float lim = S1_DRIVE_DT * 200.0f;
    if (cosf(g_swoop.yaw) > 0.99995f && cosf(g_swoop.pitch) > 0.99995f &&
        cosf(g_swoop.roll) > 0.99995f && fabsf(g_swoop.x) < lim &&
        fabsf(g_swoop.y) < lim && fabsf(g_swoop.z) < lim)
        g_swoop.on = 0;
}

/* the change starts: what is left between the two cameras */
void s1_swoop_start(const camera *from, const camera *now)
{
    g_swoop.x = from->x - now->x; g_swoop.y = from->y - now->y; g_swoop.z = from->z - now->z;
    g_swoop.yaw   = wrap_pi(from->yaw - now->yaw);
    g_swoop.pitch = wrap_pi(from->pitch - now->pitch);
    g_swoop.roll  = wrap_pi(from->roll - now->roll);
    g_swoop.on = 1;
    s1_swoop_done();                      /* nothing to fly across?  then it is over */
}

/* Upside down (UPDOW) the program has no cockpit: whatever asks for it, a key, a race's start or the
   end of a crash, gets the bumper cam, and that is the view it remembers (0x19b96..0x19bb8). */
static int s1_view_had(int view)
{
    return view == 1 && (g_cheat & 0x20) ? 0 : view;
}

int s1_view_next(int view)
{
    do view = (view + 1) % S1_PLAYER_VIEWS; while (s1_view_had(view) != view);
    return view;
}

/* choose a view: remember where the camera was so it can fly across */
void s1_view_change(int to)
{
    /*
     * Where the camera is NOW, in the view being left -- worked out afresh
     * from the car's present position, as the game does (0x19ad8 calls the old
     * view's routine once more before it saves the camera).  Using the camera
     * the last frame was drawn from instead leaves a car's-length of travel in
     * the difference, and that takes two seconds to die away: going from the
     * bumper cam to the cockpit, which are the SAME camera, the dashboard then
     * turned up seconds late (Danik).  Done this way the difference is zero
     * and the change is immediate.
     */
    camera old, now;
    s1_view_pose(&old);
    const camera *from = &old;
    g_view = s1_view_had(((to % NVIEWS) + NVIEWS) % NVIEWS);
    g_chase.init = 0;
    s1_chase_step();                      /* the new view's camera, settled */
    s1_view_pose(&now);
    s1_swoop_start(from, &now);
    if (getenv("OS_SWOOPDBG"))
        printf("swoop: from (%.0f %.0f %.0f) yaw %.2f  to (%.0f %.0f %.0f) yaw %.2f  car (%.0f %.0f %.0f)\n",
               from->x, from->y, from->z, from->yaw, now.x, now.y, now.z, now.yaw,
               g_pc.x, g_pc.y, g_pc.z);
    printf("camera: %s\n", g_views[g_view].name);
    fflush(stdout);
}

/* A race starts in the view the player used last (0x12b31: 0x1d2a4, from one day to the next), or in
   the one Default View names. */
void s1_view_start(void)
{
    const int named = default_view();
    view_named = named != 0;
    g_view = s1_view_had(named ? named - 1 : g_cfg.view);
    g_crash.view = g_view;                       /* (the race left in the middle of a crash: it lands in this one) */
}

/*
 * The player's choice of a view.  The game takes no other until this one is
 * reached (0x19b5f); here a new press goes on at once to the next one (the
 * maintainer, 27 December 2026), from where the camera is: what is left of the
 * flight is added to the new one's way.  Not on the flight to the crash's view.
 */
void s1_view_choose(int to)
{
    const struct swoop left = g_swoop;
    if (left.on && g_crash.on) return;
    s1_view_change(to);
    if (!view_named) g_cfg.view = g_view;        /* (0x19d4e) */
    if (!left.on) return;
    g_swoop.x += left.x; g_swoop.y += left.y; g_swoop.z += left.z;
    g_swoop.yaw = wrap_pi(g_swoop.yaw + left.yaw);
    g_swoop.pitch = wrap_pi(g_swoop.pitch + left.pitch);
    g_swoop.roll = wrap_pi(g_swoop.roll + left.roll);
    g_swoop.on = 1;
    s1_swoop_done();
}

/* one 1/50 s step of the change dying away */
void s1_swoop_step(void)
{
    if (!g_swoop.on) return;
    float kp = s1_drive_damp(90), ka = s1_drive_damp(0x19);
    /* the distance is kept in whole units, cut at every step (0x19f31, 0x19f52, 0x19f73); the angles are not */
    g_swoop.x = truncf(g_swoop.x * kp); g_swoop.y = truncf(g_swoop.y * kp); g_swoop.z = truncf(g_swoop.z * kp);
    g_swoop.yaw *= ka; g_swoop.pitch *= ka; g_swoop.roll *= ka;
    s1_swoop_done();
}

void s1_view_pose(camera *cam)
{
    const s1_cam_view *v = &g_views[g_view];
    const s1_car_state *c = &g_pc;
    g_hide = NULL;
    if (v->incar) {
        float heading = c->yaw + c->drift;
        cam->x = c->x; cam->y = c->y;
        /* 0x1a2ac: from inside, the picture rides on the SUSPENSION too --
           it dips under braking and leans in the bends with the body: pitch +
           the body's (+0x4e0), lean + 3 x the body's (+0x4e8), height + its
           drop (+0x4c0).  (The pose holds the body angles x2 and x4, as the
           body blocks use them.) */
        cam->z = c->z + g_camera_hi + g_ppose.body_drop;
        cam->yaw = heading - (float)M_PI / 2.0f;   /* port camera: forward = (cos, sin) */
        cam->pitch = c->pitch + g_ppose.body_pitch * 0.5f;
        cam->roll = c->roll - g_ppose.body_roll * 0.75f;
        g_hide = g_pobj;
        return;
    }
    float cp = cosf(g_chase.pitch);
    cam->x = c->x - cp * v->behind * sinf(g_chase.yaw);
    cam->y = c->y + cp * v->behind * cosf(g_chase.yaw);
    cam->z = g_chase.height;
    cam->yaw = g_chase.yaw - (float)M_PI / 2.0f;
    cam->pitch = g_chase.pitch;
    cam->roll = g_chase.roll;
}

/*
 * THE TRACKSIDE CAMERA (view-table row 3, routine 0x1a620).  The game cuts to
 * it when the race ends, and its replays use it.  The camera positions are the
 * nodes of MAPnRPL.SPL (not MAPnCAM.SPL, which the code loads next to it):
 * the node nearest the car is taken, the camera looks from there straight at
 * the car, and if the car is more than 1500 units away the camera is moved
 * along its own line of sight until it is 1500 from it.  So it is a camera
 * that always sits 1500 from the car (4.5 m), on the side of the nearest node
 * and at the angle that node's height gives.
 */
static gspline g_rpl_spl[1];
static int     g_have_rpl;

void s1_trackside_init(const char *data, int track)
{
    char file[600];
    snprintf(file, sizeof file, "%s/MAP%dRPL.SPL", data, track);
    g_have_rpl = splines_load(file, g_rpl_spl, 1);
}

int s1_trackside_camera(camera *cam, int *post)
{
    if (!g_have_rpl || !g_pobj) return 0;
    const s1_car_state *c = &g_pc;
    float best = 1e30f;
    const int32_t *at = NULL;
    for (int i = 0; i < g_rpl_spl[0].n; i++) {
        const int32_t *n = g_rpl_spl[0].node[i];
        float dx = (float)n[1] - c->x, dy = (float)n[2] - c->y;
        float d = sqrtf(dx * dx + dy * dy);                  /* 0x1a681: on the plane, kept whole */
        if (d > 0.0f && d < best) { best = truncf(d); at = n; *post = i; }
    }
    if (!at) return 0;
    float x = (float)at[1], y = (float)at[2], z = (float)at[3];
    float dx = c->x - x, dy = c->y - y, dz = c->z - z;
    float flat = sqrtf(dx * dx + dy * dy);
    best = sqrtf(flat * flat + dz * dz);
    cam->yaw = atan2f(dy, dx);
    cam->pitch = atan2f(dz, flat);
    cam->roll = 0.0f;
    float move = best - 1500.0f;
    if (move > 0.0f) { x += dx / best * move; y += dy / best * move; z += dz / best * move; }
    cam->x = x; cam->y = y; cam->z = z;
    return 1;
}

/* THE CAMERAS' STATE (engine/state.h): the view chosen and what is left of a flight to it */
void s1_camera_state_list(os_state *io)
{
    os_state_var(io, g_view); os_state_var(io, view_named); os_state_var(io, g_camera_hi); os_state_var(io, g_swoop);
}
