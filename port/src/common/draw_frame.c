/*
 * draw_frame.c - one picture of the world.  The backdrop, then the scene as the running game
 * walks it.
 */

#include <SDL.h>
#include <stdlib.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer2/s2_draw.h"
#include "screamerrally/sr_draw_world.h"

const scene *g_scene;

static void render_scene(const camera *cam, const sky *s)
{
    {   /* the camera's height over the road (for the smoke: over_ground) */
        float h;
        g_eye_h = track_under(cam->x, cam->y, 1, &h) ? cam->z - h : 400.0f;
        if (g_eye_h < 60.0f) g_eye_h = 60.0f;
    }
    g_wheel_bias = !getenv("OS_NOWHEELBIAS");
    g_tie_rule = !getenv("OS_NOTIE");
    if (getenv("OS_ANIMCLOCK"))            /* 0..1: fix the animation clock (for --shot) */
    {
        g_anim_clock = (int)(atof(getenv("OS_ANIMCLOCK")) * 65535.0);
        mesh_animate_all(g_anim_clock);
    }
    {
        const int want = getenv("OS_LANES") ? atoi(getenv("OS_LANES")) : 4;
        g_lanes = (want == 2 || want == 3 || want == 8) ? want : 4;
        tri_helper *h = tri_helper_get();
        if (h && !SDL_AtomicGet(&h->busy)) {
            sky_ready(s);
            h->yaw = cam->yaw; h->pitch = cam->pitch; h->roll = cam->roll;
            h->focal_x = g_focal_x; h->focal_y = g_focal_y; h->backdrop = s;
            h->list = g_tri;
            SDL_AtomicSet(&h->listed, 0);
            SDL_AtomicSet(&h->closed, 0);
            for (int k = 0; k < LANES; k++) SDL_AtomicSet(&h->at[k], 0);
            SDL_AtomicSet(&h->before, 1);
            SDL_AtomicSet(&h->busy, 1);
            SDL_SemPost(h->wake);
        } else
            frame_clear(cam->yaw, cam->pitch, cam->roll, s, g_focal_x, g_focal_y);
    }
    view_setup(cam);
    if (!g_scene) { raster_flush(); return; }
    g_tri_listing = 1;

    g_rally_paint_world = os_game()==OS_GAME_RALLY && g_rally_race_projection!=RALLY_PROJECT_OFF;
    if (g_rally_paint_world) rally_draw_world(cam);
    else draw_legacy_scene(cam);
    raster_flush();
    g_tri_listing = 0;
    /* The last column stays black in the STRT3FX pictures, seen in DOSBox-X. */
    if (g_rally_paint_world && !g_mirror_pass && g_rally_race_projection == RALLY_PROJECT_GLIDE)
        for (int y = 0; y < g_vh; y++) fb[y * FB_W + FB_W - 1] = os_pixel565(0);
    g_rally_paint_world = 0;
    if (g_show_edges) draw_guides();
}
void render_frame(const camera *cam, const sky *s)
{
    g_tiemark = getenv("OS_TIEMARK") != NULL;           /* a test: pixels won on a tie of depth in magenta */
    if (os_game() == 2) { s2_dark_make(); s2_env_slide(cam); }
    render_scene(cam, s);
}
