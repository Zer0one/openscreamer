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
#include "common/draw_frame.h"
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
    { "bumper cam",       0.0f,   0.0f, 0.0,               1, 200, 0 },   /* table row 0 */
    { "cockpit",          0.0f,   0.0f, 0.0,               1, 132, 1 },   /* row 1 */
    { "near chase",    1300.0f, 300.0f, 6.094689917564392, 0, 200, 0 },   /* row 2 */
    { "far chase",     1700.0f, 300.0f, 6.157521772384643, 0, 200, 0 },   /* row 6 */
    /* row 5 is not the player's to choose: it is the view the game cuts to
       while the car is CRASHING (0x18584 raises its request flag at 0x1e14) */
    { "crash",         1400.0f, 100.0f, 6.157521772384643, 0, 200, 0 },   /* row 5 */
};
#define NVIEWS ((int)(sizeof g_views / sizeof g_views[0]))
int   g_view = 2;               /* (table row 2, the near chase, is where the first race starts: 0x1bbb8) */
static int g_view_next;         /* the view chosen, + 1, until the step that takes it */
static int g_view_onward;       /* chosen by the player in mid-flight: it goes on from where the camera is */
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

/*
 * THE CAMERA'S RECORD (0x110a1c).  One record for all the views: the routine of the view in use
 * writes it at every step, and a chase view eases from what is in it.  So a chase camera comes out
 * of the view before it, whichever that was; only a race's start puts it where it belongs at once.
 */
static float s1_whole_turn(double a)               /* 0x16f24: from 0 to a whole turn */
{
    const float v = (float)a;
    return v < 0.0f ? (float)(v + (double)6.2831855f) : v >= 6.2831855f ? (float)(v - (double)6.2831855f) : v;
}

/*
 * 0x1a2ac: from inside the car, the picture rides on the SUSPENSION too -- it dips under braking and
 * leans in the bends with the body: pitch + the body's (+0x4e0), lean + 3 x the body's (+0x4e8),
 * height + its drop (+0x4c0), and moved aside by the shake of a start with spinning wheels
 * (+0x4bc).  (The pose holds the body angles x2 and x4, as the body blocks use
 * them.)  The angles are left as the sums come out, under 0 as well.
 */
static void s1_view_inside(void)
{
    const s1_car_state *c = &g_pc;
    g_chase.x = (int)c->x + c->shake; g_chase.y = (int)c->y;
    g_chase.height = (int)c->z + (int)g_ppose.body_drop + (int)g_camera_hi;
    g_chase.pitch = (float)(c->pitch + g_ppose.body_pitch * 0.5);
    g_chase.yaw = (float)((double)c->yaw + c->drift);
    g_chase.lean = (float)(g_ppose.body_roll * 0.75 - c->roll);
    g_chase.init = 1;
}

/* 0x1a3a8: from behind it, one 1/50 s step */
static void s1_view_behind(const s1_cam_view *v)
{
    const s1_car_state *c = &g_pc;
    /* it eases to the car's heading (without its skid angle), and to the lean and nose-up of the
       heading-only, jolt-free wheel set */
    const float heading = s1_whole_turn(c->yaw), nose = g_contact.ready ? g_contact.cam_pitch : c->pitch,
                lean = -(g_contact.ready ? g_contact.cam_roll : c->roll),
                pitch = (float)(nose + v->look);
    if (!g_chase.init) {
        g_chase.yaw = heading; g_chase.lean = lean; g_chase.pitch = pitch;
        g_chase.height = (int)((double)((int)c->z + (int)v->above) - sin(g_chase.pitch) * v->behind);
        g_chase.init = 1;
    } else {
        /* the height goes first, by the pitch of the step before: on a slope the camera is that
           much behind the road, and half of what is missing is made good at each step */
        const int height = (int)((double)((int)c->z + (int)v->above) - sin(g_chase.pitch) * v->behind);
        s1_drive_approach_whole(&g_chase.height, height, 0);
        s1_drive_approach_turn(&g_chase.yaw, heading, 0x51);
        s1_drive_approach_turn(&g_chase.lean, lean, 0x51);
        s1_drive_approach_turn(&g_chase.pitch, pitch, 0x51);
    }
    g_chase.x = (int)(c->x - sin(g_chase.yaw) * v->behind * cos(g_chase.pitch));
    g_chase.y = (int)(cos(g_chase.yaw) * v->behind * cos(g_chase.pitch) + c->y);
}

static void s1_view_step(void)                     /* 0x19e68 */
{
    if (g_views[g_view].incar) s1_view_inside();
    else s1_view_behind(&g_views[g_view]);
}

/* what is left of a change of view, on top of a camera */
void s1_swoop_add(camera *cam)
{
    if (!g_swoop.on) return;
    cam->x += g_swoop.x; cam->y += g_swoop.y; cam->z += g_swoop.z;
    cam->yaw += g_swoop.yaw; cam->pitch += g_swoop.pitch; cam->roll -= g_swoop.lean;
}

/* 0x1a134: the angles are cut to 2048ths of a turn, towards 0 (a picture not drawn by the program's own rules has them whole) */
static float s1_cut(double angle)
{
    return (float)(software_draws_as_dos() ? (int)(angle * 1024.0 / (double)3.1415927f) * (M_PI / 1024.0) : angle);
}

/* the camera to draw from: the view's own, plus what is left of a change */
void s1_chase_camera(camera *cam)
{
    s1_view_pose(cam);
    const struct swoop none = { 0 }, *left = g_swoop.on ? &g_swoop : &none;
    cam->x += left->x; cam->y += left->y; cam->z += left->z;
    cam->pitch = wrap_pi(s1_cut((double)g_chase.pitch + left->pitch));
    cam->yaw = s1_cut((double)g_chase.yaw + left->yaw) - (float)M_PI / 2.0f;      /* port camera: forward = (cos, sin) */
    cam->roll = -wrap_pi(s1_cut((double)g_chase.lean + left->lean));
    /* during the change the view stays full height; the car is already hidden if the view being
       flown to is one from inside it, as in the game (0x1a2ac takes it off the draw list every frame) */
    if (g_swoop.on) g_vh = FB_H;
    else g_vh = g_views[g_view].height * SY + g_tall;      /* (what covers the rest sits at the bottom) */
    g_cy = EYE_LINE * (float)g_vh;
}

static void s1_swoop_done(void)
{
    float lim = S1_DRIVE_DT * 200.0f;
    if (cosf(g_swoop.yaw) > 0.99995f && cosf(g_swoop.pitch) > 0.99995f &&
        cosf(g_swoop.lean) > 0.99995f && fabsf(g_swoop.x) < lim &&
        fabsf(g_swoop.y) < lim && fabsf(g_swoop.z) < lim)
        g_swoop.on = 0;
}

/* the change starts: what is left between the two cameras */
void s1_swoop_start(const camera *from, const camera *now)
{
    g_swoop.x = from->x - now->x; g_swoop.y = from->y - now->y; g_swoop.z = from->z - now->z;
    g_swoop.yaw   = s1_whole_turn(wrap_pi(from->yaw - now->yaw));
    g_swoop.pitch = s1_whole_turn(wrap_pi(from->pitch - now->pitch));
    g_swoop.lean  = s1_whole_turn(wrap_pi(now->roll - from->roll));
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

/* choose a view: it is taken at the next step (0x19ad8), once the car has been moved */
void s1_view_change(int to)
{
    g_view_next = s1_view_had(((to % NVIEWS) + NVIEWS) % NVIEWS) + 1;
    g_view_onward = 0;
}

/* the view in use, or the one just chosen */
int s1_view_now(void) { return g_view_next ? g_view_next - 1 : g_view; }

/* 0x19ad8, 0x19ef0: the old view's routine once more, then the new one's: what is between the two is
   flown across.  (From the bumper cam to the cockpit, the SAME camera, that is nothing.)  What was
   left of a flight still on is dropped, as in the game, but for the player's own choice. */
static void s1_view_take(void)
{
    s1_view_step();
    const struct chase from = g_chase;
    const struct swoop left = g_swoop;
    g_view = g_view_next - 1; g_view_next = 0;
    s1_view_step();
    g_swoop.x = (float)(from.x - g_chase.x); g_swoop.y = (float)(from.y - g_chase.y); g_swoop.z = (float)(from.height - g_chase.height);
    g_swoop.yaw = from.yaw - g_chase.yaw; g_swoop.pitch = from.pitch - g_chase.pitch; g_swoop.lean = from.lean - g_chase.lean;
    g_swoop.on = 1;
    if (left.on && g_view_onward) {
        g_swoop.x += left.x; g_swoop.y += left.y; g_swoop.z += left.z;
        g_swoop.yaw = s1_whole_turn(wrap_pi(g_swoop.yaw + left.yaw));
        g_swoop.pitch = s1_whole_turn(wrap_pi(g_swoop.pitch + left.pitch));
        g_swoop.lean = s1_whole_turn(wrap_pi(g_swoop.lean + left.lean));
    }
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
    g_view_next = g_view_onward = 0;
    g_crash.view = g_view;                       /* (the race left in the middle of a crash: it lands in this one) */
}

/*
 * The player's choice of a view.  The game takes no other until this one is
 * reached (0x19b5f); here a new press goes on at once to the next one (the
 * maintainer, 27 December 2026), from where the camera is.  Not on the flight
 * to the crash's view.
 */
void s1_view_choose(int to)
{
    if (g_swoop.on && g_crash.on) return;
    s1_view_change(to);
    g_view_onward = g_swoop.on;
    if (!view_named) g_cfg.view = s1_view_now();        /* (0x19d4e) */
}

/* 0x19ef0: one 1/50 s step of the change dying away */
static void s1_swoop_step(void)
{
    if (!g_swoop.on) return;
    const double kp = s1_drive_damp(90);
    /* the distance is kept in whole units, cut at every step (0x19fd1, 0x19ff2, 0x1a013); the angles are not */
    g_swoop.x = (float)(int)(g_swoop.x * kp); g_swoop.y = (float)(int)(g_swoop.y * kp); g_swoop.z = (float)(int)(g_swoop.z * kp);
    s1_drive_approach_turn(&g_swoop.yaw, 0.0f, 0x19);
    s1_drive_approach_turn(&g_swoop.pitch, 0.0f, 0x19);
    s1_drive_approach_turn(&g_swoop.lean, 0.0f, 0x19);
    s1_swoop_done();
}

/* 0x19aa0: the camera's step, after everything it looks at */
void s1_camera_step(void)
{
    if (g_view_next) s1_view_take(); else s1_view_step();
    s1_swoop_step();
}

/* the view's own camera, as the record has it */
void s1_view_pose(camera *cam)
{
    const s1_cam_view *v = &g_views[g_view];
    if (v->incar) s1_view_inside();
    else if (!g_chase.init) s1_view_behind(v);     /* (a picture before the race's first step) */
    g_hide = v->incar ? g_pobj : NULL;
    cam->x = (float)g_chase.x; cam->y = (float)g_chase.y; cam->z = (float)g_chase.height;
    cam->yaw = g_chase.yaw - (float)M_PI / 2.0f;
    cam->pitch = wrap_pi(g_chase.pitch);
    cam->roll = -wrap_pi(g_chase.lean);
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
    os_state_var(io, g_view); os_state_var(io, g_view_next); os_state_var(io, g_view_onward); os_state_var(io, view_named); os_state_var(io, g_camera_hi); os_state_var(io, g_swoop);
}
