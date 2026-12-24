/*
 * viewer.c - the look round a track.  The port began as a track viewer and this is what is left
 * of it, the same under Screamer and Screamer 2: a ride along the lap, and with the developer's
 * switch (-d) a walk on the ground or a flight over it, the view from above, the keys that tell
 * what is on the screen.  Also where the camera of a single picture (--shot) stands.  The port's
 * own; nothing here is the games'.
 */

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "host/sdl/controls.h"
#include "host/settings.h"
#include "common/draw.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/track.h"
#include "common/view.h"
#include "common/viewer.h"

/*
 * Scale: a car is 1476 units for 4.5 m, so 1 m is about 328 units.
 */
#define M          328.0f
#define EYE        (1.7f * M)       /* eye height on foot */
#define WALK_SPEED (6.0f * M)       /* a brisk jog; a real 1.4 m/s walk
                                       takes ten minutes a lap */
#define FLY_SPEED  (30.0f * M)
#define GRAVITY    (9.8f * M * 2.0f)    /* a little heavy: feels better */
#define STEP_UP    (0.6f * M)       /* kerbs and steps climbed freely */
#define JUMP       (5.5f * M)

static const char *mode_name[] = { "RIDE", "WALK", "FLY", "DRIVE" };

void viewer_help_drive(void)
{
    if (os_once(3))
        printf("\nCONTROLS\n"
               "  %s / %s   accelerate / brake      %s / %s  steer\n"
               "  %s / %s   gear up / down (manual cars); A / Z too\n"
               "  game controller: stick or d-pad steer, triggers or A / B accelerate / brake,\n"
               "                   shoulders change gear, Y next view, START enter, BACK escape\n"
               "  C               next view;  F1 bumper cam, F2 cockpit, F3 near chase, F4 far chase\n"
               "  M               radar zoom              P   the CD player\n"
               "  BACKSPACE       back onto the road      ESC leave (asks first)\n"
               "  F5              FPS counter             F11 full screen    F12 screenshot\n\n",
               controls_key_name(0), controls_key_name(1), controls_key_name(2), controls_key_name(3),
               controls_key_name(4), controls_key_name(5));
}

void viewer_help_dev(void)
{
    if (g_dev && os_once(4))
        printf("DEVELOPER KEYS (-d)\n"
               "  TAB           change mode:  DRIVE -> RIDE -> WALK -> FLY   (4 / 1 / 2 / 3)\n"
               "  RIDE   UP / DOWN faster / slower, P pause     WALK / FLY   W A S D, SHIFT, CTRL, SPACE, E / Q\n"
               "  mouse click   look around (ESC gives the mouse back)\n"
               "  [  /  ]       back / forward along the lap    HOME  the start\n"
               "  V  from above     I  what is in the middle of the screen     G  wall segments\n"
               "  K  back faces     L  record run 0 / 1 / both                 N  next car\n\n");
}

/* a single picture's camera: on the lap at t0, cam_height over the road */
void viewer_shot_camera(camera *cam, const path *r, float t0, float cam_height, float base_pitch)
{
    path_at(r, t0, cam_height, cam);
    cam->pitch = base_pitch;
    /* OS_OVERHEAD=<h>: the same spot from h units up, looking down */
    if (getenv("OS_OVERHEAD")) {
        cam->z += (float)atof(getenv("OS_OVERHEAD")) - cam_height;
        cam->pitch = -1.45f;
    }
    /* OS_POS=x,y,z puts the shot camera at an exact spot (the numbers the
       `I` key prints), instead of on the lap */
    if (getenv("OS_POS"))
        sscanf(getenv("OS_POS"), "%f,%f,%f", &cam->x, &cam->y, &cam->z);
}

void viewer_shot_turn(camera *cam)
{
    if (getenv("OS_HEADING"))
        cam->yaw = (float)atof(getenv("OS_HEADING")) * (float)M_PI / 180.0f;
    if (getenv("OS_YAW"))   cam->yaw   += (float)atof(getenv("OS_YAW")) * (float)M_PI / 180.0f;
    if (getenv("OS_PITCH")) cam->pitch  = (float)atof(getenv("OS_PITCH")) * (float)M_PI / 180.0f;
}

void viewer_start(viewer *v, const path *r, float t0, float cam_height, float base_pitch, int can_drive)
{
    memset(v, 0, sizeof *v);
    v->r = r;
    v->cam_height = cam_height; v->base_pitch = base_pitch;
    v->can_drive = can_drive;
    v->mode = can_drive ? VIEWER_DRIVE : VIEWER_RIDE;
    v->cam.pitch = base_pitch;
    v->t = t0;
    v->ride_speed = 60.0f;
    v->on_ground = 1;
    v->overhead_height = 12000.0f;
    path_at(r, v->t, cam_height, &v->cam);
}

/* a picture begins: nothing asked for yet */
void viewer_picture(viewer *v)
{
    v->new_mode = -1; v->jump = 0; v->hop = 0;
}

/*
 * OS_DEMO=<frames>: a headless self-test of WALK.  Walks forward from
 * the start for that many 1/60 s frames (jumping once), prints how far
 * the eyes are above the ground, saves demo.ppm and exits.  Run it
 * with SDL_VIDEODRIVER=dummy; it is how the walking code gets checked
 * without a screen.
 */
static int demo_frame = 0;

float viewer_walk_test(viewer *v, float dt)
{
    v->demo = getenv("OS_DEMO") ? atoi(getenv("OS_DEMO")) : 0;
    if (v->demo) {
        dt = 1.0f / 60.0f;
        if (demo_frame == 0) v->new_mode = VIEWER_WALK;
        if (demo_frame == v->demo / 2) v->jump = 1;
    }
    return dt;
}

int viewer_walk_test_done(viewer *v)
{
    if (v->demo) {
        float g = 0.0f;
        int hit = surface_pick(v->cam.x, v->cam.y, v->feet + STEP_UP, 1, &g);
        if (demo_frame % 20 == 0 || demo_frame == v->demo)
            printf("demo frame %3d  t=%4d  feet %7.0f  ground %7.0f%s  eyes %+5.0f"
                   " above feet\n", demo_frame,
                   path_nearest(v->r, v->cam.x, v->cam.y), v->feet, g, hit ? "" : " (none)",
                   v->cam.z - v->feet);
        if (demo_frame++ >= v->demo) { write_ppm("demo.ppm"); return 1; }
    }
    return 0;
}

/* the mouse looks round, with the developer's switch */
void viewer_event(viewer *v, const SDL_Event *ev)
{
    if (ev->type == SDL_MOUSEBUTTONDOWN && !v->mouse && g_dev) {
        v->mouse = 1;
        SDL_SetRelativeMouseMode(SDL_TRUE);
        if (v->mode == VIEWER_RIDE) v->new_mode = VIEWER_WALK;
    }
    if (ev->type == SDL_MOUSEMOTION && v->mouse) {
        const float sens = 0.003f;
        v->cam.yaw   -= (float)ev->motion.xrel * sens;
        v->cam.pitch -= (float)ev->motion.yrel * sens;
    }
}

/* the developer's keys are only there with -d */
int viewer_key_hidden(SDL_Keycode k)
{
    if (!g_dev)
        switch (k) {
        case SDLK_TAB: case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_n:
        case SDLK_SPACE: case SDLK_LEFTBRACKET: case SDLK_RIGHTBRACKET: case SDLK_HOME:
        case SDLK_v: case SDLK_i: case SDLK_g: case SDLK_k: case SDLK_l:
            return 1;
        default: break;
        }
    return 0;
}

/* ESC gives the mouse back first; 1 if it did */
int viewer_mouse_free(viewer *v)
{
    if (!v->mouse) return 0;
    v->mouse = 0; SDL_SetRelativeMouseMode(SDL_FALSE);
    return 1;
}

/* the keys that are the viewer's alone */
void viewer_key(viewer *v, SDL_Keycode k)
{
    switch (k) {
    case SDLK_TAB: v->new_mode = (v->mode + 1) % (v->can_drive ? 4 : 3); break;
    case SDLK_1:   v->new_mode = VIEWER_RIDE; break;
    case SDLK_2:   v->new_mode = VIEWER_WALK; break;
    case SDLK_3:   v->new_mode = VIEWER_FLY;  break;
    case SDLK_4:   if (v->can_drive) v->new_mode = VIEWER_DRIVE; break;
    case SDLK_SPACE: v->jump = 1; break;
    case SDLK_LEFTBRACKET:  v->hop = -25; break;
    case SDLK_RIGHTBRACKET: v->hop = +25; break;
    case SDLK_HOME: v->hop = -(int)v->t - 1000000; break;
    case SDLK_UP:
        if (v->mode == VIEWER_RIDE) { v->ride_speed *= 1.25f; if (v->ride_speed > 600) v->ride_speed = 600; }
        break;
    case SDLK_DOWN:
        if (v->mode == VIEWER_RIDE) { v->ride_speed *= 0.8f; if (v->ride_speed < 2) v->ride_speed = 2; }
        break;
    case SDLK_v:
        v->overhead = !v->overhead;
        if (!v->overhead) v->cam.pitch = v->base_pitch;
        break;
    case SDLK_i: describe_under_crosshair(); break;
    case SDLK_g: g_show_edges = !g_show_edges; break;
    case SDLK_k:
        g_cull = !g_cull;
        printf("back-face culling: %s\n", g_cull ? "on" : "off");
        fflush(stdout);
        break;
    case SDLK_l:
        g_layer = (g_layer == 3) ? 0 : (g_layer == 0) ? 1 : 3;
        printf("showing record run: %s\n",
               g_layer == 3 ? "both" : g_layer == 0 ? "0" : "1");
        fflush(stdout);
        break;
    default: break;
    }
}

/* F12: the picture as a file, and what is on it */
void viewer_shot(viewer *v, void (*report)(const char *ppm, const camera *cam))
{
    char name[64];
    snprintf(name, sizeof name, "shot_%03d.ppm", v->shots++);
    write_ppm(name);
    report(name, &v->cam);
    printf("saved %s  (t=%d)\n", name, path_nearest(v->r, v->cam.x, v->cam.y));
    fflush(stdout);
}

/* after the picture's events: what its keys asked for, and what is held */
void viewer_keys(viewer *v, float dt)
{
    const Uint8 *keys = SDL_GetKeyboardState(NULL);

    /* [ ] HOME: move along the lap, in whatever mode */
    if (v->hop) {
        int at = (v->mode == VIEWER_RIDE) ? (int)v->t : path_nearest(v->r, v->cam.x, v->cam.y);
        at = (v->hop < -100000) ? 0 : ((at + v->hop) % v->r->count + v->r->count) % v->r->count;
        v->t = (float)at;
        float keep_pitch = v->cam.pitch;
        path_at(v->r, v->t, 0.0f, &v->cam);
        v->feet = v->cam.z; v->vz = 0.0f;
        v->cam.z = v->feet + ((v->mode == VIEWER_WALK) ? EYE : v->cam_height);
        v->cam.pitch = keep_pitch;
    }

    v->changed = 0;
    if (v->new_mode >= 0 && v->new_mode != v->mode) {
        v->cam.roll = 0.0f;
        g_hide = NULL;
        g_vh = FB_H;
        g_cy = 0.65f * FB_H;
        if (v->new_mode == VIEWER_RIDE) {
            /* pick the lap up from wherever we are standing */
            v->t = (float)path_nearest(v->r, v->cam.x, v->cam.y);
            v->cam.pitch = v->base_pitch;
            v->overhead = 0;
        }
        if (v->new_mode == VIEWER_WALK) {
            /* stand on whatever is under the camera */
            v->feet = v->cam.z - EYE;
            float g;
            if (surface_pick(v->cam.x, v->cam.y, v->cam.z, 1, &g)) v->feet = g;
            v->vz = 0.0f;
        }
        v->mode = v->new_mode;
        v->changed = 1;
    }

    /* turning with the keyboard works everywhere except while riding */
    if (v->mode != VIEWER_RIDE && v->mode != VIEWER_DRIVE) {
        float turn = 1.8f * dt;
        if (keys[SDL_SCANCODE_LEFT])     v->cam.yaw   += turn;
        if (keys[SDL_SCANCODE_RIGHT])    v->cam.yaw   -= turn;
        if (keys[SDL_SCANCODE_PAGEUP])   v->cam.pitch += turn * 0.6f;
        if (keys[SDL_SCANCODE_PAGEDOWN]) v->cam.pitch -= turn * 0.6f;
    }
    if (v->cam.pitch >  1.50f) v->cam.pitch =  1.50f;
    if (v->cam.pitch < -1.50f) v->cam.pitch = -1.50f;

    v->fwd = (float)(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]);
    v->strafe = (float)(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]);
    v->lift = (float)(keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q]);
    v->gear = 1.0f;
    if (v->demo) { v->fwd = 1.0f; v->gear = 4.0f; }
    if (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) v->gear = 4.0f;
    if (keys[SDL_SCANCODE_LCTRL]  || keys[SDL_SCANCODE_RCTRL])  v->gear = 0.25f;

    if (v->overhead) {
        v->overhead_height += v->lift * 20000.0f * v->gear * dt;
        if (v->overhead_height < 1500.0f) v->overhead_height = 1500.0f;
    }
}

/* the camera moved by the viewer itself: along the lap, on foot, flying */
void viewer_move(viewer *v, float dt)
{
    const path *r = v->r;
    if (v->mode == VIEWER_RIDE) {
        if (!v->paused) v->t += v->ride_speed * dt;
        while (v->t >= r->count) v->t -= r->count;
        float keep = v->cam.yaw;
        path_at(r, v->t, v->cam_height, &v->cam);
        /* ease the heading so the view does not snap at the joins */
        float d = v->cam.yaw - keep;
        while (d >  (float)M_PI) d -= 2 * (float)M_PI;
        while (d < -(float)M_PI) d += 2 * (float)M_PI;
        float ease = 8.0f * dt; if (ease > 1.0f) ease = 1.0f;
        v->cam.yaw = keep + d * ease;
        v->cam.pitch = v->base_pitch;
    } else if (v->mode == VIEWER_WALK) {
        float sp = WALK_SPEED * v->gear * dt;
        float cy = cosf(v->cam.yaw), sy = sinf(v->cam.yaw);
        /* forward is where you face on the ground; right = (sin, -cos) */
        v->cam.x += (cy * v->fwd + sy * v->strafe) * sp;
        v->cam.y += (sy * v->fwd - cy * v->strafe) * sp;

        /*
         * GRAVITY.  The ground is the highest surface that is not above
         * knee height -- so a kerb or a step is simply climbed, and a
         * bridge overhead is ignored.  Above the ground you fall; below it
         * (a slope coming up) you are lifted.  With nothing underneath at
         * all -- off the edge of the modelled world -- you keep your
         * height rather than falling for ever.
         */
        float ground;
        if (surface_pick(v->cam.x, v->cam.y, v->feet + STEP_UP, 1, &ground)) {
            if (v->jump && v->on_ground) { v->vz = JUMP; v->on_ground = 0; }
            /* walking down a slope or off a kerb: stay on the ground, do
               not float off it and drop back */
            if (v->on_ground && v->vz <= 0.0f && v->feet - ground < STEP_UP) v->feet = ground;
            if (v->feet > ground + 1.0f || v->vz > 0.0f) {
                v->vz -= GRAVITY * dt;
                v->feet += v->vz * dt;
                v->on_ground = 0;
            }
            if (v->feet <= ground) { v->feet = ground; v->vz = 0.0f; v->on_ground = 1; }
        } else {
            v->vz = 0.0f; v->on_ground = 1;
        }
        /* the eyes follow the feet smoothly, so slopes and kerbs do not jolt */
        float want = v->feet + EYE;
        float ease = 14.0f * dt; if (ease > 1.0f) ease = 1.0f;
        v->cam.z += (want - v->cam.z) * ease;
    } else {
        float sp = FLY_SPEED * v->gear * dt;
        float cy = cosf(v->cam.yaw), sy = sinf(v->cam.yaw);
        float cp = cosf(v->cam.pitch), spi = sinf(v->cam.pitch);
        v->cam.x += (cy * cp * v->fwd + sy * v->strafe) * sp;
        v->cam.y += (sy * cp * v->fwd - cy * v->strafe) * sp;
        v->cam.z += spi * v->fwd * sp;
        if (!v->overhead) v->cam.z += v->lift * sp;
    }
}

/* what the picture is drawn from */
void viewer_view(const viewer *v, camera *view)
{
    *view = v->cam;
    if (v->overhead) {
        /* straight down on wherever we are, "up" = the way we are facing */
        view->z = v->cam.z + v->overhead_height;
        view->pitch = -1.50f;
    }
}

/* the window's title while no race has it */
void viewer_title(const viewer *v, char *title, size_t size)
{
    int at = (v->mode == VIEWER_RIDE) ? (int)v->t : path_nearest(v->r, v->cam.x, v->cam.y);
    snprintf(title, size,
             "OpenScreamer   %s%s   t=%d of %d   lap %.0f%%"
             "      (TAB changes mode)",
             mode_name[v->mode], v->overhead ? " + from above" : "",
             at, v->r->count, 100.0f * (float)at / (float)v->r->count);
}
