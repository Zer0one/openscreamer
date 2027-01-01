/*
 * view.c - the camera and the lens.  From the world to the view, how far the view reaches, the
 * level of detail.
 */

#include "common/maths.h"

#include "common/picture.h"
#include "common/raster.h"
#include "common/view.h"
#include "engine/state.h"

/*
 * 320x200 is 1.6:1 but was always displayed at 4:3, so its pixels are 1.2x
 * taller than wide.  We render at 4:3 (window 960x720) and multiply the
 * horizontal focal by ASPECT, so a circle in world space looks round on screen.
 * The backdrop sampling uses the same corrected focal.
 */
#define ASPECT 1.2f
float g_cy = 130.0f;   /* the projection's centre row */
int   g_vh = 200;      /* rows of the screen the 3D view covers */
float g_drawdist = DRAWDIST_FAR;
float g_far_z;                 /* the far plane's depth; 0 = none */
int   g_detail = 2;            /* 0 LOW, 1 MID, 2 HI (the game's default), 3 the port's two (common/detail.h) */

float g_focal_x, g_focal_y;
/* The engine of Screamer and Screamer 2 divides by the depth + 128 and cuts at depth 0: PERSP01.TAB,
 * read from its entry 65536 (STARTL 0x4cdce), holds -2^23 / (128 + depth), and a cut corner is divided
 * by the -128 at 0x829ac (0xd7497; Screamer 2: S2_3DFX 0xcbce1 with the word at 0x7b8fc).
 * Rally has its own (draw_projection.h). */
float g_lens_back, g_near_z = 24.0f;
void lens_set(int behind, float focal)
{
    g_lens_back = behind ? 128.0f : 0.0f;
    g_near_z = behind ? 0.0f : 24.0f;
    g_focal_x = focal * (float)g_s;
}

float g_vc, g_vs, g_vcp, g_vsp;     /* camera yaw / pitch, cached */
float g_vcr = 1.0f, g_vsr = 0.0f;   /* camera roll */
static camera g_cam;

void view_setup(const camera *cam)
{
    g_cam = *cam;
    g_vc = cosf(cam->yaw);   g_vs = sinf(cam->yaw);
    g_vcp = cosf(cam->pitch); g_vsp = sinf(cam->pitch);
    g_vcr = cosf(cam->roll);  g_vsr = sinf(cam->roll);
}

/*
 * World (X east, Y north, Z up) -> view.  yaw is measured from +X, so forward
 * is (cos yaw, sin yaw) and RIGHT = forward x up = (sin yaw, -cos yaw).
 */
void view_direction(float dx, float dy, float dz, vtx *o)
{
    float fx = g_vc * dx + g_vs * dy;
    float x = g_vs * dx - g_vc * dy;
    float y = g_vcp * dz - g_vsp * fx;
    o->x = x * g_vcr + y * g_vsr;          /* lean with the camera */
    o->y = y * g_vcr - x * g_vsr;
    o->z = g_vsp * dz + g_vcp * fx;
}

void to_view(const float w[3], vtx *o)
{
    view_direction(w[0] - g_cam.x, w[1] - g_cam.y, w[2] - g_cam.z, o);
}

float wrap_pi(float a)
{
    while (a >  (float)M_PI) a -= 2.0f * (float)M_PI;
    while (a < -(float)M_PI) a += 2.0f * (float)M_PI;
    return a;
}

/* THE VIEW'S STATE (engine/state.h): the lens, how far is drawn, and the camera of the picture
   that was made last -- sounds and screens are placed by it until the next. */
void view_state_list(os_state *io)
{
    os_state_var(io, g_cy); os_state_var(io, g_vh); os_state_var(io, g_drawdist); os_state_var(io, g_far_z);
    os_state_var(io, g_detail); os_state_var(io, g_focal_x); os_state_var(io, g_focal_y);
    os_state_var(io, g_lens_back); os_state_var(io, g_near_z);
    os_state_var(io, g_vc); os_state_var(io, g_vs); os_state_var(io, g_vcp); os_state_var(io, g_vsp);
    os_state_var(io, g_vcr); os_state_var(io, g_vsr);
    os_state_var(io, g_cam);
}

/* A value, and an angle by its shorter way, between two steps of a game: for a picture drawn
   between them (the port's own; Screamer 2 and Screamer Rally). */
float half_turn(float a)
{
    while (a >  (float)M_PI) a -= 2 * (float)M_PI;
    while (a < -(float)M_PI) a += 2 * (float)M_PI;
    return a;
}
float value_between(float a, float b, float t) { return a + (b - a) * t; }
float angle_between(float a, float b, float t) { return a + half_turn(b - a) * t; }
