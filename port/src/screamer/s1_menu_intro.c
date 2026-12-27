/*
 * s1_menu_intro.c - Screamer's introduction race with its credits.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "host/settings.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/splines.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer/s1_menu_intro.h"
#include "screamer/s1_race.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sound.h"
#include "engine/state.h"

/*
 * THE INTRO (0x276a0; build/decomp/menu_scene.c, demo_camera.c).
 *
 * The game opens with a real race that has no player in it (mode 0x100,
 * difficulty NORMAL, started at once: flags 0x2001), filmed from the track's
 * camera posts, with the logos and the credits over it:
 *  - camera (routine 8, 0x1aeb4 / 0x1a920): the post of MAPnCAM.SPL nearest
 *    the car being followed, turned to the car.  The last digit of the post's
 *    height says whether it closes in to 1500 units as the trackside camera
 *    does: bit 1 always, bit 2 while the car is going away, bit 4 while it is
 *    coming -- and when that changes at the same post the camera flies
 *    across instead of cutting (see s1_intro_cam_car).  Every 1000 ticks of
 *    1/100 s (0x27e64) another car is lined up, one at a different post
 *    (0x19da3), and it takes over at the followed car's next change of post;
 *  - logos (0x279fc): LOGOL.SPR sprite 0 with the first block of credits,
 *    sprite 1 with the second (24 rows lower), sprite 2 from the third on;
 *    each slides in from 320 to the left and out again;
 *  - credits (0x27b64): the '#'-separated blocks of ATTR.TXT, font 0 colour
 *    2, 20 rows a line; the lines slide in from 350 to the right, stay until
 *    4 s are up, slide out to the left, and the next block follows;
 *  - a key (ESC, ENTER, SPACE: 0x211d0), or the end of the credits, fades
 *    picture and sound out in a second (0x27d28) and the menu follows.
 * The cars' engines and the scenery are heard from the camera.
 */
static char g_attr[200][40];
static int  g_nattr;
struct in g_in;

void s1_intro_init(const char *data, int track)
{
    char file[600];
    memset(&g_in, 0, sizeof g_in);
    g_in.logo_x = -320.0f;
    /* the picture fades in, and the cars go the moment it is fully there
       (Danik, from the original; the one second is the fade-out's, 0x27d28) */
    g_in.fade = 0.0f;
    g_race_clock = S1_RACE_HOLD - 0.5f;
    for (int i = 0; i < 20; i++) g_in.xo[i] = 350;
    g_nattr = text_lines("build/dec/LOCAL/ATTR.TXT", g_attr, 200);
    snprintf(file, sizeof file, "%s/MAP%dCAM.SPL", data, track);
    g_in.have_cam = splines_load(file, g_in.cam, 1);
    /* nobody is driving: the player's car is taken right out of the world */
    g_pc.x += 1.0e7f;
    if (g_pshadow) g_pshadow->x += 1.0e7f;
    g_snd_engine = snd_stop(g_snd_engine);
}

static int s1_intro_camera_step(camera *cam);

void s1_intro_step(float dt)
{
    if (g_in.st != 3 && g_in.st != 4 && g_in.line < g_nattr) {
        /* the logo's slide */
        if (g_in.block < 2) g_in.logo_x = (g_in.logo_x - (float)(g_in.out * -320)) * s1_drive_damp(0x50) + (float)(g_in.out * -320);
        else if (g_in.block == 0x12 && g_in.out) g_in.logo_x = (g_in.logo_x + 340.0f) * s1_drive_damp(0x50) - 340.0f;
        else g_in.logo_x = g_in.logo_x * s1_drive_damp(0x5a);
        /* the block's lines */
        int i = 0, idx = g_in.line;
        float target = (float)(g_in.out * -400);
        do {
            if (i < 20) {
                if (g_in.xo[i] > -360) g_in.xo[i] = (int)(((float)g_in.xo[i] - target) * s1_drive_damp(0x5a) + target);
                else g_in.t = 4.0f;
            }
            i++; idx++;
        } while (idx < g_nattr && g_attr[idx][0] != '#');
        g_in.t += dt;
        if (g_in.t >= 4.0f) {
            g_in.t = 0.0f;
            g_in.out = !g_in.out;
            if (!g_in.out) {
                g_in.line = idx + 1; g_in.block++;
                for (int k = 0; k < 20; k++) g_in.xo[k] = 350;
            }
            if (g_in.line >= g_nattr) g_in.st = 3;       /* the end of the credits: 3 has the "leave" bit */
        }
    }
    g_in.clock += dt;
    if (g_in.st & 2) {                                    /* 0x27d28 */
        g_in.fade -= dt;
        if (g_in.fade <= 0.0f) { g_in.fade = 0.0f; g_in.st = 4; }
    } else if (g_in.fade < 1.0f) {
        g_in.fade += dt * 2.0f;                           /* 0x21e50 */
        if (g_in.fade > 1.0f) g_in.fade = 1.0f;
    }
    volumes_apply(g_in.fade);                             /* the sound goes with the picture, both ways */
    /* the camera is worked out here, once a step of the race -- as the game
       does it once a frame.  Worked out once a PICTURE it saw the same
       distance twice whenever two pictures fell in one step, which reads as
       "coming" and "going" at once and flicked the close-in on and off */
    g_in.cam_ok = s1_intro_camera_step(&g_in.view);
    if (g_in.cam_ok) { g_ear_yaw = g_in.view.yaw; s1_sound_world(g_in.view.x, g_in.view.y, 0); }
    snd_render(dt);
    g_in.change += dt;
    if (g_in.change > 10.0f) { g_in.change = 0.0f; g_in.next_car = 1; }      /* 0x27e64: every 1000 ticks of 1/100 s, another car */
}

static int s1_intro_post(const s1_opponent *o, float *dist)
{
    int at = -1;
    float best = 1e30f, whole = 1e30f;
    for (int i = 0; i < g_in.cam[0].n; i++) {
        const int32_t *n = g_in.cam[0].node[i];
        float dx = (float)n[1] - o->x, dy = (float)n[2] - o->y;
        float d = sqrtf(dx * dx + dy * dy);                  /* 0x1a97a: on the plane, kept whole */
        if (d > 0.0f && d < whole) { best = d; whole = truncf(d); at = i; }
    }
    if (dist) *dist = best;
    return at;
}

/*
 * EVERY CAR HAS ITS OWN CAMERA in the intro (0x1a920, the car's record from
 * +0x4f8), worked out for all of them every frame; 0x1aeb4 then shows one.
 *
 *   - the camera stands at the post of MAPnCAM.SPL nearest the car and looks
 *     at it; with "close in" on it goes along that line until it is 1500
 *     units from the car;
 *   - close in = the post's code (the last digit of its height): bit 1
 *     always, bit 2 while the car is going away from the post, bit 4 while
 *     it is coming.  At a NEW post the comparison starts from the distance
 *     itself, which counts as both: the first picture from a post with bit 2
 *     or 4 is always the close one;
 *   - a new post is a CUT.  But when close-in changes at the same post the
 *     camera FLIES there (0x19ad8 with the view table's row 4 asked for as
 *     "2"): the difference between where it was and where it now belongs is
 *     kept and dies away exactly as when the player changes view (0x19ef0:
 *     place x damp[90] a frame, the angles eased with stiffness 0x19).  So a
 *     shot of a car going away from such a post opens close to the car and
 *     swings back out to the post.
 */
static struct intro_cam {
    int    last, first, zoom, fly;
    float  prev;
    camera at;                      /* where it belongs */
    float  dx, dy, dz, dyaw, dpitch, droll;      /* what is left of a flight */
} g_ic[S1_OPP_MAX];

static void s1_intro_cam_place(struct intro_cam *ic, const s1_opponent *o, int post, int zoom)
{
    const int32_t *n = g_in.cam[0].node[post];
    float x = (float)n[1], y = (float)n[2], z = (float)n[3];
    float dx = o->x - x, dy = o->y - y, dz = o->z - z;
    ic->at.yaw = atan2f(dy, dx);
    ic->at.pitch = atan2f(dz, sqrtf(dx * dx + dy * dy));
    ic->at.roll = 0.0f;
    const float d = sqrtf(dx * dx + dy * dy + dz * dz), move = d - 1500.0f;
    if (zoom && move > 0.0f) { x += dx / d * move; y += dy / d * move; z += dz / d * move; }
    ic->at.x = x; ic->at.y = y; ic->at.z = z;
}

static void s1_intro_cam_car(int k)
{
    struct intro_cam *ic = &g_ic[k];
    const s1_opponent *o = &g_opp[k];
    float d;
    int post = s1_intro_post(o, &d);
    if (post < 0) return;
    if (post == ic->last) ic->first = 0;
    else { ic->prev = d; ic->last = post; ic->first = 1; }
    int code = abs(g_in.cam[0].node[post][3]) % 10;
    int zoom = (code & 1) || ((code & 2) && ic->prev - d <= 0.0f) || ((code & 4) && ic->prev - d >= 0.0f);
    if (zoom != ic->zoom && !ic->first) {
        /* close-in has changed at the same post: from where the camera is
           with the old setting, fly to where the new one puts it */
        s1_intro_cam_place(ic, o, post, ic->zoom);
        camera from = ic->at;
        s1_intro_cam_place(ic, o, post, zoom);
        ic->dx = from.x - ic->at.x; ic->dy = from.y - ic->at.y; ic->dz = from.z - ic->at.z;
        ic->dyaw = wrap_pi(from.yaw - ic->at.yaw);
        ic->dpitch = wrap_pi(from.pitch - ic->at.pitch);
        ic->droll = 0.0f;
        ic->fly = 1;
    } else
        s1_intro_cam_place(ic, o, post, zoom);
    ic->zoom = zoom;
    ic->prev = d;
    if (ic->first) ic->fly = 0;                           /* a new post: a cut */
    if (ic->fly) {                                        /* 0x19ef0 */
        float kp = s1_drive_damp(90), ka = s1_drive_damp(0x19), lim = S1_DRIVE_DT * 200.0f;
        ic->dx = truncf(ic->dx * kp); ic->dy = truncf(ic->dy * kp); ic->dz = truncf(ic->dz * kp);      /* (whole numbers, 0x19fd1) */
        ic->dyaw *= ka; ic->dpitch *= ka;
        if (cosf(ic->dyaw) > 0.99995f && cosf(ic->dpitch) > 0.99995f &&
            fabsf(ic->dx) < lim && fabsf(ic->dy) < lim && fabsf(ic->dz) < lim) ic->fly = 0;
    }
}

static int s1_intro_camera_step(camera *cam)
{
    if (!g_in.have_cam || g_nopp <= 0) return 0;
    if (g_in.car >= g_nopp) g_in.car = 0;
    if (!g_in.cams_ready) {
        for (int k = 0; k < S1_OPP_MAX; k++) { memset(&g_ic[k], 0, sizeof g_ic[k]); g_ic[k].last = -1; }
        g_in.pending = g_in.car;
        g_in.cams_ready = 1;
    }
    for (int k = 0; k < g_nopp && k < S1_OPP_MAX; k++) s1_intro_cam_car(k);
    if (g_in.next_car) {                                  /* 0x19da3: line up the next car that is at another post */
        g_in.next_car = 0;
        for (int tries = 0; tries < g_nopp; tries++) {
            g_in.pending = (g_in.pending + 1) % g_nopp;
            if (g_in.pending == g_in.car || g_ic[g_in.pending].last != g_ic[g_in.car].last) break;
        }
    }
    /* 0x1aef3: it takes over when the car being shown changes post */
    if (g_ic[g_in.car].first && g_in.pending != g_in.car) g_in.car = g_in.pending;
    const struct intro_cam *ic = &g_ic[g_in.car];
    if (ic->last < 0) return 0;
    if (getenv("OS_INTRO_LOG")) {
        static int was_post = -1, was_zoom = -1, was_car = -1, was_fly = -1;
        if (ic->last != was_post || ic->zoom != was_zoom || g_in.car != was_car || ic->fly != was_fly)
            printf("intro %6.2fs  car %d  post %2d (code %d)  close-in %d%s\n", g_in.clock, g_in.car, ic->last,
                   abs(g_in.cam[0].node[ic->last][3]) % 10, ic->zoom, ic->fly ? "  flying across" : "");
        was_post = ic->last; was_zoom = ic->zoom; was_car = g_in.car; was_fly = ic->fly;
    }
    *cam = ic->at;
    if (ic->fly) {                                        /* 0x1a134 */
        cam->x += ic->dx; cam->y += ic->dy; cam->z += ic->dz;
        cam->yaw += ic->dyaw; cam->pitch += ic->dpitch;
    }
    return 1;
}

/* which car's camera is on and at which post: another number, another shot */
int s1_intro_shot(void) { return g_in.car * 1000 + g_ic[g_in.car].last; }

void s1_intro_draw(void)
{
    if (g_in.st != 3 && g_in.st != 4 && g_in.line < g_nattr) {
        int spr = g_in.block < 2 ? g_in.block : 2;
        if (spr < g_nspr)
            hud_sprite_draw((320 - g_spr[spr].w / g_s) / 2 + (int)g_in.logo_x, g_in.block < 2 ? g_in.block * 24 + 4 : 4, spr);
        int i = 0, idx = g_in.line;
        do {
            if (i < 20) {
                int w = hud_text(0, 0, g_attr[idx], 0, 2, 0);
                hud_text(g_in.xo[i] + (320 - w) / 2, i * 20, g_attr[idx], 0, 2, 1);
            }
            i++; idx++;
        } while (idx < g_nattr && g_attr[idx][0] != '#');
    }
    if (g_in.fade < 1.0f) g_show_fade = g_in.fade;           /* (the palette's, as the picture is shown) */
}

/* THE INTRO'S STATE (engine/state.h): where the credits and the logos are, and the cameras */
void s1_intro_state_list(os_state *io)
{
    os_state_var(io, g_in); os_state_var(io, g_ic);
}
