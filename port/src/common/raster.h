/* raster.h - the triangle filler: see raster.c */
#ifndef OPENSCREAMER_RASTER_H
#define OPENSCREAMER_RASTER_H

#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include "host/port.h"
#include "common/backdrop.h"
#include "common/glide/render_3dfx.h"
#include "common/materials.h"
#include "screamerrally/sr_draw_clip.h"
#include "screamerrally/sr_draw_column.h"

#define MAX_SAMPLES 8192
#define MAX_OBJS 256                 /* the pool of cars, props, puffs, sparks ... (g_car) */
enum { RALLY_PROJECT_OFF, RALLY_PROJECT_GLIDE, RALLY_PROJECT_SOFTWARE_MIRROR, RALLY_PROJECT_SOFTWARE };

/* --------------------------------------------------------------- rasteriser */

/* a vertex in VIEW space: x right, y up, z forward; u, v in texels */
typedef struct { float x, y, z, u, v; } vtx;


/*
 * A TRIANGLE TO FILL, with everything the filling needs to know about the
 * object it came from.  While a scene is drawn (render_frame) the triangles
 * are only listed, in order, and filled by TWO threads, each with rows of
 * its own (see the list, below) -- a picture's time is mostly
 * filling, and even a small ARM has two processors.  A row is filled by one thread only, in
 * the list's order, so the picture is the same as from one thread.
 */
typedef struct {
    int count, min_x, max_x;
    rally_column_vertex vertex[RALLY_CLIP_CAPACITY];
    double inv_z, inv_z_x, inv_z_y;     /* the face's 1/z over the screen */
} rally_soft_face;

typedef struct {
    float ax, ay, bx, by, cx, cy;       /* the corners on the screen */
    float ia, ib, ic;                   /* 1 / depth at each */
    float au, av, bu, bv, cu, cv;       /* texture coordinates at each */
    const material *m;
    int   id, flat, sprite, tex_phase, env_phase;
    const rally_soft_face *soft_face;
    const uint8_t *fade;
    float zbias;
    float ground_vy, eye_h;             /* sprite: g_obj_ground_vy, g_obj_eye_h */
} tri_job;

/*
 * A polygon in world space: to view space, clipped against the near plane
 * (NOT thrown away when one corner is behind the camera -- the tile under the
 * car always has corners behind it), then fanned into triangles.
 */
/*
 * The list.  g_tri_listing is on from the start of a scene to its end
 * (render_frame); a triangle from anywhere else is filled at once.  The
 * helper thread and what it waits on outlive the parts of the program
 * (os_slot 3): everything else here is put back with the rest.
 */
#define TRI_LIST 12288
/*
 * LANES: four, every fourth row of the picture each.  A lane is the whole
 * list filled in order for its rows, by whichever thread has taken it for the
 * next eight triangles (lane_work).  The helper starts on a triangle as
 * soon as it is listed, while this thread still works the scene out; when
 * this thread has listed them all it takes lanes too.  So the work is shared
 * out by itself, however busy the helper's processor is with other things
 * (the audio, say).
 */
#define LANES    8
typedef struct {
    SDL_sem *wake, *done;
    const tri_job *list;
    SDL_atomic_t listed, closed, busy, at[LANES];
    SDL_SpinLock lane[LANES];
    SDL_Thread *thread;
    /* before any filling, the helper paints the backdrop and clears the
       depths (it has nothing else to do while the first triangles are being
       worked out): 1 = asked for, 2 = done */
    SDL_atomic_t before;
    float yaw, pitch, roll, focal_x, focal_y;
    const sky *backdrop;
} tri_helper;

extern int g_tie_rule;
extern unsigned char g_obj_ground[4096 + MAX_OBJS + 8];
extern int g_ground_now, g_obj_sprite;
extern unsigned char g_obj_carpet[4096 + MAX_OBJS + 8];
extern int g_tiemark;
extern float g_obj_d2[4096 + MAX_OBJS + 8];
extern struct obj_painter { float distance2; int group, shadow, layered, vehicle, ordered, weight; } g_obj_painter[4096 + MAX_OBJS + 8];
extern uint8_t g_smg[112 * 256];
extern int g_smg_rows;
extern int g_dbg_quad;
extern int g_have_smg;
extern os_3dfx *g_glide,*g_rally_dial_gpu;
extern int g_rally_dial_cached[2];
extern int g_rally_paint_world, g_rally_menu_depth, g_rally_track_far;
extern int g_s2m_objects;
extern int g_rally_memory_profile;
extern int g_rally_race_projection;
extern int g_rally_projection_rows, g_rally_projection_centre;
extern int g_rally_backdrop_rows;
extern const uint8_t *g_rally_backdrop_pixels;
extern int g_rally_backdrop_pending;
extern os_3dfx_backdrop g_rally_backdrop_view;
extern int g_s2_cond;
extern int g_fade_on;
extern float g_fade_near, g_fade_far;
extern uint8_t g_dpt[196608];
extern const uint8_t *g_fade_row;
extern float g_fog;
extern int g_cull;
extern tri_job g_tri[TRI_LIST];
extern int g_tri_n, g_tri_listing;
extern int g_lanes;

void glide_close(void);
void raster_tri(const vtx *a, const vtx *b, const vtx *c, const material *m, int id);
void frame_clear(float yaw, float pitch, float roll, const sky *s, float focal_x, float focal_y);
tri_helper *tri_helper_get(void);
void glide_fail(const char *why);
void glide_prepare_target(void);
void raster_flush(void);
void raster_list(const tri_job *j);
void draw_poly(float w[][3], float uv[][2], int n, const material *m, int id);

/*
 * One textured triangle, perspective-correct, depth-tested.
 *
 * A depth buffer rather than a painter's sort: the track is made of large
 * tiles with walls, paint and kerbs standing on and beside them, and no
 * ordering of whole polygons gets all of those right from every angle (the
 * old port's "the marking clips through the road" and "pieces switch sides in
 * the bend" were all sort errors).  At 320x200 a depth buffer costs nothing.
 */
/* floor and ceiling of a number known to be within a whole number's range,
   without a call into the maths library (the ARM has no instruction for them,
   and raster_tri wanted them twice a row) */
static inline int ifloor(float x) { int i = (int)x; return i - (x < (float)i); }
static inline int iceil(float x)  { int i = (int)x; return i + (x > (float)i); }

/* the same from corners that are in view space already */
/* Screamer 2: the face's row of the distance table, from the depths of its first three
   corners as they are, behind the eye or not (0xbcf1a, 0xbd5e9; see g_s2_cond) */
static inline void fade_for(const vtx *in, int n)
{
    g_fade_row = NULL;
    if (!g_fade_on || os_renderer() || n < 3) return;
    const float range = g_fade_far - g_fade_near;
    float d = fabsf(((in[0].z + in[1].z) * 0.5f + in[2].z) * 0.5f - g_fade_near);
    if (d > range - 1.0f) d = range - 1.0f;
    if (range > 0.0f) g_fade_row = g_dpt + (((int)(d * 16384.0f / range) & 0x3f80) >> 6) * 256;
}

#endif
