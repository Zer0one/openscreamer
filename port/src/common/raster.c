/*
 * raster.c - the triangle filler.  The list of a scene's triangles, the two threads that fill
 * it, the depth rules, the see-through table, and the hand-over to the 3Dfx interface.
 */

#include "common/maths.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/host.h"
#include "host/port.h"
#include "host/thread.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/glide/logo.h"
#include "common/glide/render_3dfx.h"
#include "common/materials.h"
#include "common/picture.h"
#include "common/raster.h"
#include "engine/state.h"
#include "common/view.h"
#include "common/draw_column.h"
#include "common/draw_indexed.h"

int g_tie_rule = 1;   /* OS_NOTIE=1 switches the same-depth rule off (for comparing) */
unsigned char g_obj_ground[4096 + MAX_OBJS + 8];   /* this picture: the object is a piece of the drivable track (record run 0) */
int g_ground_now, g_obj_sprite;               /* the object being drawn: is such a piece / faces the screen (smoke) */
unsigned char g_obj_carpet[4096 + MAX_OBJS + 8];   /* this picture: the object is a ground carpet (mesh.carpet) */
int   g_tiemark;                           /* OS_TIEMARK, a test (render_frame) */
float g_obj_d2[4096 + MAX_OBJS + 8];   /* this picture: camera to each object's own position, squared (by object id) */
struct obj_painter g_obj_painter[4096 + MAX_OBJS + 8];
uint8_t   g_smg[112 * 256];  /* MAPn.SMG, see raster_tri; Screamer 2 makes its own, of 112 rows (s2_blend_make) */
int       g_smg_rows = 64;
int       g_dbg_quad;        /* OS_S2PUFFQUAD: a test, the dust's square shown whole */
int       g_have_smg;

/* the palette's (g_pal's) colour nearest to rgb, remembered until the palette changes */
os_3dfx *g_glide,*g_rally_dial_gpu;
int g_rally_dial_cached[2];
int g_rally_paint_world, g_rally_menu_depth, g_rally_track_far;
int g_s2m_objects;                            /* (Screamer 2's menu draws its objects: s2_menu_draw) */
int g_rally_memory_profile;
int g_rally_race_projection;
int g_rally_projection_rows, g_rally_projection_centre = 260;
int g_rally_backdrop_rows=400;
const uint8_t *g_rally_backdrop_pixels;
int g_rally_backdrop_pending;
os_3dfx_backdrop g_rally_backdrop_view;
static unsigned g_glide_w, g_glide_h;
static struct glide_next { unsigned w, h; os_3dfx_fog fog; } g_glide_next;  /* no card is open: what the next one of this size begins with; w 0: nothing */
void glide_close(void)
{
    os_3dfx_close(g_glide);g_glide=NULL;g_glide_w=g_glide_h=0;
    g_glide_next=(struct glide_next){0};
    os_3dfx_close(g_rally_dial_gpu);g_rally_dial_gpu=NULL;
    memset(g_rally_dial_cached,0,sizeof g_rally_dial_cached);
    logo_card_close();
}
/*
 * SCREAMER 2: A TRACK'S CONDITION (0x130c50, the race record's third word) and what the
 * track loader (0x2ef4e) and the face routines make of it:
 *   0  textures and backdrop of look 0 (MAPnL0c), DEPTH1.DPT, no fade, the picture
 *      cleared to TRACK_DATA's "background 256" colour
 *   1  look 1 (MAPnL1c: the digit is condition & 1, 0x2e69a), DEPTH1.DPT, faces faded by
 *      distance (not on the fourth track), cleared to colour 0
 *   2  look 0, DEPTH2.DPT, faded, NO backdrop, cleared to colour 0x13
 * and the seventh track: no fade whatever the condition.
 * THE FADE (0xbd5e9, and the same in four more face routines) is per FACE, not per pixel:
 *     z = ((z0 + z1) / 2 + z2) / 2            the depths of its first three corners
 *     d = |z - near|, held below  range = far - near
 *     row = (d * 16384 / range & 0x3f80) >> 6          128 steps, the table's EVEN rows
 *     pixel = DEPTH[row * 256 + texel]
 * near / far (0x12d31, set when the view changes): condition 1 -- 0 / 27000 in view 1,
 * else 6000 / 35000; condition 2 -- 0 / 25000.
 */
int      g_s2_cond;
int      g_fade_on;
float    g_fade_near, g_fade_far;
uint8_t  g_dpt[196608];
const uint8_t *g_fade_row;       /* the face being drawn: its row of the table, or NULL */
float g_fog      = 0.0f;   /* OS_FOG=<units>: fade to haze, off by default */
int   g_cull     = 1;      /* back-face culling, as the engine does */

/*
 * A PUFF OVER THE ROAD IT STANDS IN (raster_tri, "smoke is not cut off by the
 * road").  The road may cover the puff's lower half only where it is the
 * ground between the camera and the puff's foot: a point `below` units under
 * the middle (the foot) of a puff at depth d is seen through flat road at
 * depth d * h / (h + below), h being the camera's height over the road (on an
 * even slope too, measured from the slope; the port takes the smaller of its
 * height over the road under it and over the puff's foot).  Road nearer than that -- a
 * crest, a bump -- hides it, as does any road over its upper half, and walls,
 * scenery and cars are tested as for anything else.  0.85: room for a road
 * that is not quite flat.  (It was: the road hid no puff less than 2.2 times
 * nearer, and Screamer 2's puffs were tested as twice as near as they are --
 * so an opponent's smoke showed through bumps and walls (Danik).)  The rule
 * starts 64 units over the middle, not at it: a puff's middle is the wheel's
 * foot, a little under the road as drawn, and the row just over the middle fell
 * to the plain test and lost to the road -- a one-pixel line through each puff,
 * long straight streaks when a sliding car's puffs stand side by side (Danik).
 * Screamer 1's puffs stand at the car's height, up to 136 under the road where
 * they are (measured: tracks 2, 4), and had the streaks still (Danik,
 * 2026-10-17): the rule starts 256 over the middle (a puff is 568 high), and
 * over the middle it allows the 0.85 alone.
 */
static inline int over_ground(float mine, float there, float py, float gvy, float h)
{
    const float below = gvy - (g_cy - py) / (g_focal_y * mine);
    return below > -256.0f && mine > there * 0.85f * h / (h + (below > 0.0f ? below : 0.0f));
}

/* what raster_tri's rules of depth (they are explained there) say about a
   pixel that is not clearly in front of what is there: 1 = draw it */
static inline int depth_keep(float mine, float there, int other, int id, int cm, int sprite, int tie, float py, float gvy, float eh)
{
    if (sprite && other >= 0 && g_obj_ground[other] && over_ground(mine, there, py, gvy, eh)) return 1;
    if (mine * 2.0f < there) return 0;
    const int co = other >= 0 ? g_obj_carpet[other] : 0;
    if (tie && other >= 0 && cm != co && there > 0.0f)
        return !(cm ? mine < there * 2.0f : mine * 2.0f < there);
    if (tie && other >= 0 && other != id && id >= 0 && there > 0.0f &&
        mine > there * 0.9999f && mine < there * 1.0001f && g_obj_d2[id] != g_obj_d2[other])
        return !(g_obj_d2[id] > g_obj_d2[other]);
    return !(mine < there);
}
typedef uint32_t __attribute__((may_alias)) depth_bits;       /* a depth read as a whole number: the order is the same */

void raster_tri(const vtx *a, const vtx *b, const vtx *c,
                       const material *m, int id)
{
    tri_job j;
    j.soft_face = NULL;
    j.ia = 1.0f / (a->z + g_lens_back); j.ib = 1.0f / (b->z + g_lens_back); j.ic = 1.0f / (c->z + g_lens_back);
    j.ax = FB_W * 0.5f + a->x * g_focal_x * j.ia;
    j.ay = g_cy - a->y * g_focal_y * j.ia;
    j.bx = FB_W * 0.5f + b->x * g_focal_x * j.ib;
    j.by = g_cy - b->y * g_focal_y * j.ib;
    j.cx = FB_W * 0.5f + c->x * g_focal_x * j.ic;
    j.cy = g_cy - c->y * g_focal_y * j.ic;
    {
        /* nothing of it in the picture: not worth listing */
        float lo = j.ax < j.bx ? j.ax : j.bx, hi = j.ax > j.bx ? j.ax : j.bx;
        if (j.cx < lo) lo = j.cx;
        if (j.cx > hi) hi = j.cx;
        if (!(hi >= 0 && lo <= FB_W)) return;
        lo = j.ay < j.by ? j.ay : j.by; hi = j.ay > j.by ? j.ay : j.by;
        if (j.cy < lo) lo = j.cy;
        if (j.cy > hi) hi = j.cy;
        if (!(hi >= 0 && lo <= FB_H)) return;
    }
    j.au = a->u; j.av = a->v; j.bu = b->u; j.bv = b->v; j.cu = c->u; j.cv = c->v;
    j.m = m; j.id = id;
    j.flat = g_flat_colour; j.sprite = g_obj_over; j.zbias = g_obj_zbias; j.fade = g_fade_row; j.ground_vy = g_obj_ground_vy; j.eye_h = g_obj_eye_h;
    j.tex_phase = g_tex_phase; j.env_phase = g_env_phase;
    raster_list(&j);
}

static void rally_raster_columns(const tri_job *j, int rows)
{
    const rally_soft_face *face = j->soft_face;
    const int shade = j->m->type == 224 || j->m->type == 288 || j->m->type == 208;   /* strengths, not colours */
    const int glass = j->m->type == 256 || shade, reflection = j->m->type == 160, cut_out = j->m->type == 64;
    /* Screamer has its own writers for what is cut out or seen through, and a reflection as wide as any picture */
    const int first = os_game() == OS_GAME_SCREAMER;
    const unsigned wrap = first ? 255 : 127;
    const int writer = first && (glass || cut_out) ? COLUMN_PLAIN : glass ? COLUMN_GLASS : reflection ? COLUMN_REFLECTION : COLUMN_TEXTURE;
    if (j->m->type == 128) {
        int inside = 0, top, bottom;
        for (int x = face->max_x < FB_W ? face->max_x : FB_W-1; x >= 0 && x >= face->min_x; --x) {
            if (!flat_column(face->vertex,face->count,x,face->max_x,&inside,&top,&bottom)) continue;
            for (int y = top < 0 ? 0 : top; y <= bottom && y < g_vh; ++y)
                if (rows & (1 << (y & 7))) fb[y*FB_W + x] = (os_pixel)j->flat;
        }
        return;
    }
    const material *map = reflection && g_env_mat >= 0 ? &g_mat[g_env_mat] : j->m;
    int frame = reflection ? map->levels * j->env_phase >> 16 : map->levels * (j->tex_phase & 0x3fff) >> 14;
    if (frame < 0 || frame >= map->levels) frame = 0;
    const int indexed = !map->highcolor;
    const uint8_t *page = map->frame[frame];
    if (!page) return;
    int start = face->min_x < 0 ? 0 : face->min_x;
    int end = face->max_x >= FB_W ? FB_W-1 : face->max_x;
    const int tail = shade ? 0 : column_tail(j->m->type,map->highcolor,FB_W == 640) +
                                 (first && j->m->type == 16 && FB_W == 640);     /* (its STARTH's second: 0xd5d8c) */
    const float zbias = (glass || cut_out ? 1.002f : reflection ? 0.998f : 1.0f) * j->zbias;
    for (int x = start; x <= end; ++x) {
        column_span span;
        if (!reflection_column(face->vertex,face->count,x,face->max_x,writer,&span)) continue;
        int top = span.top < 0 ? 0 : span.top;
        int bottom = span.bottom + tail;
        if (bottom > g_vh) bottom = g_vh;
        for (int y = top; y < bottom; ++y) {
            if (!(rows & (1 << (y & 7)))) continue;
            int k = (y < span.bottom ? y : span.bottom-1) - span.top;
            unsigned t = column_texel(&span,k,writer,wrap);
            int pixel = y*FB_W + x;
            if (t >= map->frame_avail[frame]) continue;
            unsigned index = page[t];
            if (cut_out && !index) continue;
            if (shade && !g_rally_paint_world && j->id >= 0 && idb[pixel] == g_obj_painter[j->id].group) continue;
            float depth = (float)(face->inv_z + x*face->inv_z_x + (span.top+k)*face->inv_z_y) * zbias;
            if (!g_rally_paint_world && !(j->id >= 0 && g_obj_painter[j->id].vehicle && idb[pixel] == j->id) &&
                !depth_keep(depth,zb[pixel],idb[pixel],j->id,j->id>=0 && g_obj_carpet[j->id],
                            j->sprite,g_tie_rule,y+0.5f,j->ground_vy,j->eye_h)) continue;
            if (shade) {
                if (j->m->type == 208)
                    /* (a strength is not darkened with the distance: Rally STARTL 0xbdb6b, Screamer 2's 0xbf23b) */
                    fb[pixel] = indexed_208((uint8_t)index,(uint8_t)fb[pixel],
                                                  indexed_208_key(j->tex_phase,j->fade != NULL),g_smg);
                else if (!indexed) fb[pixel] = high_blend565(fb[pixel],index,map->palette);
                else fb[pixel] = g_smg[(index >= (unsigned)g_smg_rows ? g_smg_rows-1 : (int)index)*256 + fb[pixel]];
                continue;
            }
            if (indexed) {
                fb[pixel] = j->fade ? j->fade[index] : index;
                zb[pixel] = depth;
                idb[pixel] = (int16_t)j->id;
                continue;
            }
            uint16_t colour = map->palette[index];
            if (glass) {
                if (!index) continue;
                if (index >= 240) {
                    uint16_t under = os_pack565(os_pixel_rgb(fb[pixel],g_pal));
                    fb[pixel] = high_fade(os_half565(under,colour),j->fade);
                    continue;
                }
            }
            fb[pixel] = high_fade(colour,j->fade);
            zb[pixel] = depth;
            idb[pixel] = (int16_t)j->id;
        }
    }
}

/* A float as a whole number, cut towards zero; the nearest there is when an int cannot hold it. Where a
   triangle passes the camera's own plane the texture's step has no bound, and C leaves such a conversion
   open: arm64 stops at the limit, x86 gives the lowest number for both ends. This is arm64's answer. */
static inline int whole(float x)
{
    if (fabsf(x) < 2147483648.0f) return (int)x;
    return x > 0.0f ? INT32_MAX : x < 0.0f ? INT32_MIN : 0;                  /* (0: not a number) */
}

static void raster_job(const tri_job *j, int rows)      /* rows: bit (y & 7) set = this caller fills row y */
{
    if (j->soft_face) { rally_raster_columns(j,rows); return; }
    const material *const m = j->m;
    const int id = j->id;
    const float ax = j->ax, ay = j->ay, bx = j->bx, by = j->by, cx = j->cx, cy = j->cy;

    float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
    if (fabsf(area) < 1e-6f) return;

    float fminx = ax < bx ? ax : bx, fmaxx = ax > bx ? ax : bx;
    float fminy = ay < by ? ay : by, fmaxy = ay > by ? ay : by;
    if (cx < fminx) fminx = cx;
    if (cx > fmaxx) fmaxx = cx;
    if (cy < fminy) fminy = cy;
    if (cy > fmaxy) fmaxy = cy;
    if (!(fmaxx >= 0 && fminx <= FB_W && fmaxy >= 0 && fminy <= FB_H)) return;
    int minx = fminx < 0 ? 0 : ifloor(fminx);
    int miny = fminy < 0 ? 0 : ifloor(fminy);
    int maxx = fmaxx > FB_W - 1 ? FB_W - 1 : iceil(fmaxx);
    int maxy = fmaxy > g_vh - 1 ? g_vh - 1 : iceil(fmaxy);

    /* no row of this thread's, or no column, has its centre in the triangle:
       most of what is far away is like that, and needs nothing more */
    {
        int r0 = fminy - 0.5f <= (float)miny ? miny : iceil(fminy - 0.5f);
        const int r1 = fmaxy - 0.5f >= (float)maxy ? maxy : ifloor(fmaxy - 0.5f);
        while (r0 <= r1 && !(rows >> (r0 & 7) & 1)) r0++;
        if (r0 > r1) return;
        const int c0 = fminx - 0.5f <= (float)minx ? minx : iceil(fminx - 0.5f);
        const int c1 = fmaxx - 0.5f >= (float)maxx ? maxx : ifloor(fmaxx - 0.5f);
        if (c0 > c1) return;
    }
    const float ia = j->ia, ib = j->ib, ic = j->ic;
    float inv = 1.0f / area;
    const int keyed = (m->type == 64 || m->type == 256);
    const int glass = (m->type == 208 || m->type == 224 || m->type == 288);
    const material *const pm = (m->type == 160 && g_env_mat >= 0) ? &g_mat[g_env_mat] : m;   /* (Screamer 2: the reflections' map) */
    int fr = (m->type == 160) ? (pm->levels * j->env_phase >> 16) : (m->levels * (j->tex_phase & 0x3fff) >> 14);
    if (fr < 0 || fr >= pm->levels) fr = 0;
    const uint8_t *page = pm->frame[fr];
    const long avail = pm->frame_avail[fr];
    /* a decal is coplanar with what it is stuck on; let it win the tie */
    /* a reflection (routine 160) is the glass UNDER the bodywork's cut-out
       texture: it must lose every tie with the faces lying on it */
    const float zbias = (keyed ? 1.002f : m->type == 160 ? 0.998f : 1.0f) * j->zbias;

    /*
     * The loop.  (2026-10-11, for a small ARM, where it took over half of
     * a picture's time: nothing is divided or tested per row any more.)
     *  - 1/z, u/z and v/z are straight-line functions of the screen's x and y:
     *    their two slopes are worked out once a triangle;
     *  - the corners are put in order of height, and a row's stretch runs
     *    between the long edge and whichever short edge is at that height.
     *    A pixel is drawn when its centre is in the triangle, edges included,
     *    as before;
     *  - what the loop reads from the program's globals is read once.
     */
    const float e1x = bx - ax, e1y = by - ay, e2x = cx - ax, e2y = cy - ay;
    const float ua = j->au * ia, ub = j->bu * ib, uc = j->cu * ic;
    const float va = j->av * ia, vb = j->bv * ib, vc = j->cv * ic;
#define PLANE_(qa_, qb_, qc_, dx_, dy_) \
    const float dx_ = (((qb_) - (qa_)) * e2y - ((qc_) - (qa_)) * e1y) * inv, \
                dy_ = (((qc_) - (qa_)) * e1x - ((qb_) - (qa_)) * e2x) * inv
    PLANE_(ia, ib, ic, diz, dizy);
    PLANE_(ua, ub, uc, duz, duzy);
    PLANE_(va, vb, vc, dvz, dvzy);
#undef PLANE_
    float x0 = ax, y0 = ay, x1 = bx, y1 = by, x2 = cx, y2 = cy, t_;
    if (y1 < y0) { t_ = x0; x0 = x1; x1 = t_; t_ = y0; y0 = y1; y1 = t_; }
    if (y2 < y0) { t_ = x0; x0 = x2; x2 = t_; t_ = y0; y0 = y2; y2 = t_; }
    if (y2 < y1) { t_ = x1; x1 = x2; x2 = t_; t_ = y1; y1 = y2; y2 = t_; }
    const float s_long = y2 > y0 ? (x2 - x0) / (y2 - y0) : 0.0f;
    const float s_up   = y1 > y0 ? (x1 - x0) / (y1 - y0) : 0.0f;
    const float s_low  = y2 > y1 ? (x2 - x1) / (y2 - y1) : 0.0f;
    int ys = y0 - 0.5f <= (float)miny ? miny : iceil(y0 - 0.5f);         /* (y0 is at most FB_H here) */
    int ye = y2 - 0.5f >= (float)maxy ? maxy : ifloor(y2 - 0.5f);         /* (and y2 at least 0) */
    const int   wraps = (m->type == 160), fbw = FB_W;
    const int   wrap_mask = pm != m ? 127 : 255;     /* (Screamer 2's reflections' map: 0x7f7f, 0xcd5a1) */
    const int   flat = j->flat, sprite = j->sprite, tie = g_tie_rule;
    const float gvy = j->ground_vy, eh = j->eye_h;
    const int   cm = id >= 0 ? g_obj_carpet[id] : 0;
    const float fog = g_fog;
    const int   fogged = fog > 0.0f;
    /* RGB565 routine 256 has half-transparent texels 240..255. They
     * must reach the blend branch, even on clear daytime tracks. */
    const int   ordered_vehicle = id >= 0 && (g_obj_painter[id].vehicle || (g_s2m_objects && g_obj_painter[id].ordered));
    /* smoke over a car: the program paints whole objects, the nearer by its own order last */
    const int   smoke_order = sprite && id >= 0 && os_game() == 2 && !os_renderer();
    const int   layered_glass = m->type == 256 && pm->highcolor && id >= 0 &&
                                g_obj_painter[id].layered;
    const int   plain = !glass && !(m->type == 256 && pm->highcolor) &&
                        !fogged && flat < 0 && !wraps;
    const uint8_t *const fade = j->fade;
    const int key_zero_208 = indexed_208_key(j->tex_phase, fade != NULL);
    for (int y = ys; y <= ye; y++) {
        if (!(rows >> (y & 7) & 1)) continue;               /* another lane's row */
        const float py = (float)y + 0.5f;
        float xa = x0 + (py - y0) * s_long;
        float xb = py < y1 ? x0 + (py - y0) * s_up : x1 + (py - y1) * s_low;
        if (xa > xb) { t_ = xa; xa = xb; xb = t_; }
        xa -= 0.5f; xb -= 0.5f;
        if (!(xa <= (float)maxx && xb >= (float)minx)) continue;
        const int xs = xa <= (float)minx ? minx : iceil(xa), xe = xb >= (float)maxx ? maxx : ifloor(xb);
        if (xs > xe) continue;
        const float fx = (float)xs + 0.5f - ax, fy = py - ay;
        float iz = ia + fx * diz + fy * dizy;
        float uz = ua + fx * duz + fy * duzy, vz = va + fx * dvz + fy * dvzy;
        /* the texture's place is worked out exactly every eighth pixel and
           run in a straight line between (one division for eight pixels) */
        float rz_ = 1.0f / iz;
        float u_at = uz * rz_, v_at = vz * rz_;
        for (int x = xs, pi = y * fbw + xs; x <= xe; ) {
          int n_ = xe - x + 1;
          if (n_ > 8) n_ = 8;
          static const float part[9] = { 0.0f, 65536.0f, 65536.0f / 2, 65536.0f / 3, 65536.0f / 4, 65536.0f / 5, 65536.0f / 6, 65536.0f / 7, 65536.0f / 8 };
          const float fn_ = (float)n_;
          uz += duz * fn_; vz += dvz * fn_;
          rz_ = 1.0f / (iz + diz * fn_);
          const float u_to = uz * rz_, v_to = vz * rz_;
          int ui = whole(u_at * 65536.0f), vi = whole(v_at * 65536.0f);
          /* (unsigned: a step that ran into whole()'s limit goes round when it is added, on every processor) */
          const uint32_t dui = (uint32_t)whole((u_to - u_at) * part[n_]), dvi = (uint32_t)whole((v_to - v_at) * part[n_]);
          u_at = u_to; v_at = v_to;
          if (plain) {
              /* The loop nearly every pixel goes through -- a texture, solid
                 or with holes, nothing else going on -- with as little in it
                 as can be: the depths are compared as whole numbers (twice a
                 depth is its bits + 0x00800000), and only a pixel within a
                 factor of two of what is there is put to the rules. */
              os_pixel *const cp = fb + pi;
              depth_bits *const zp = (depth_bits *)(zb + pi);
              int16_t *const ip = idb + pi;
              for (int k_ = 0; k_ < n_; k_++, iz += diz, ui += dui, vi += dvi) {
                  union { float f; uint32_t u; } mz, tz;
                  mz.f = iz * zbias;
                  tz.u = zp[k_];
                  /* (more than twice as far: depth_keep says no but for a sprite -- without reading
                     whose the pixel is, which most hidden pixels are, from memory) */
                  if (!g_rally_paint_world && (!ordered_vehicle || ip[k_] != id)) {
                      if (mz.u + 0x00800000u < tz.u && !sprite) continue;
                      if (mz.u <= tz.u + 0x00800000u && !depth_keep(mz.f, tz.f, ip[k_], id, cm, sprite, tie, py, gvy, eh)) continue;
                  }
                  int tu = ui >> 16, tv = vi >> 16;
                  if ((tu | tv) & ~255) {
                      tu = tu < 0 ? 0 : tu > 255 ? 255 : tu;
                      tv = tv < 0 ? 0 : tv > 255 ? 255 : tv;
                  }
                  const long o = (long)tv * 256 + tu;
                  if (o >= avail) continue;
                  unsigned idx = page[o];
                  if (keyed && idx == 0) continue;
                  if (m->highcolor) cp[k_] = high_fade(m->palette[idx], fade);
                  else { if (fade) idx = fade[idx]; cp[k_] = (uint8_t)idx; }
                  zp[k_] = mz.u;
                  ip[k_] = (int16_t)id;
              }
              x += n_; pi += n_;
              continue;
          }
          for (int k_ = 0; k_ < n_; k_++, x++, pi++, iz += diz, ui += dui, vi += dvi) {
            int tiewon = 0;
            if (!g_rally_paint_world) {
                /*
                 * TWO OBJECTS IN THE SAME PLACE.  The engine has no depth
                 * buffer: it lists the objects with the distance from the
                 * camera to each one's own position (0x83164) and paints them
                 * whole, in that order.  Where the track's makers let two
                 * objects share a wall -- Sandrock's hotel by the start is
                 * two pieces of the same outline, one 10591 units above the
                 * other and overlapping it for 4400 -- the nearer OBJECT is
                 * simply painted over the other.  A depth buffer makes the
                 * two walls fight pixel by pixel instead (Danik: flickering
                 * stripes).  So when a pixel's depth is the same as what is
                 * there to one part in ten thousand and it belongs to another
                 * object, the game's rule decides: the object whose own
                 * position is nearer the camera wins.
                 */
                /*
                 * THE LAWN UNDER THE ROAD.  Every track has flat ground tiles
                 * named akk..tap.. (tappeto, carpet): big squares of grass
                 * laid UNDER the road and its verges, here and there higher
                 * than a stretch of road that dips (Lake Valley's bend with
                 * the chevron board: tile at height 875 right across road
                 * piece V34).  Painted by the engine before the road on top
                 * of it, a carpet is never seen where there is road; with a
                 * depth buffer its high corner covers road and rail (Danik).
                 * So against anything that is not a carpet, a carpet counts
                 * as TWICE as far away as it is.  For a flat tile that means
                 * exactly: whatever lies less than the camera's own height
                 * above the tile BELOW it shows through -- the road, kerbs
                 * and rails laid on it -- and nothing further down does.
                 */
                /*
                 * SMOKE IS NOT CUT OFF BY THE ROAD.  A puff is a rectangle
                 * 568 units high whose MIDDLE is at the car's own height
                 * (0x19a0e: the car's place plus an offset with no height),
                 * so its lower half is under the road.  The engine paints
                 * the puff, a separate object, over the road it stands on and
                 * the whole rectangle shows; a depth buffer hid the lower
                 * half and left a straight edge along the ground (Danik).  So
                 * a puff's lower half is not hidden by the drivable track
                 * between it and the camera (over_ground: a crest further in
                 * front still hides it); walls, scenery and cars do.
                 */
                /* Most pixels are nowhere near what is there already -- more
                   than twice as near, or more than twice as far -- and for
                   those every rule above says the same as the plain test. */
                const float mine = iz * zbias, there = zb[pi];
                tiewon = 0;
                /* The original paints tinted glass over its own reflected
                 * surface. Intersecting planes must not leave untinted holes.
                 * Only translucent texels get this rule; opaque body texels
                 * and pixels belonging to other objects retain depth tests. */
                int own_glass = 0;
                if (!ordered_vehicle && layered_glass && idb[pi] == id) {
                    int u = ui >> 16, v = vi >> 16;
                    u = u < 0 ? 0 : u > 255 ? 255 : u;
                    v = v < 0 ? 0 : v > 255 ? 255 : v;
                    long offset = (long)v * 256 + u;
                    own_glass = offset < avail && page[offset] >= 240;
                }
                if ((ordered_vehicle && idb[pi] == id) || own_glass || mine > there * 2.0f) { }
                else if (smoke_order && idb[pi] >= 0 && g_obj_painter[idb[pi]].layered &&
                         g_obj_painter[id].weight >= g_obj_painter[idb[pi]].weight) { }
                else {
                    const int other = idb[pi];
                    const int co = other >= 0 ? g_obj_carpet[other] : 0;
                    if (sprite && other >= 0 && g_obj_ground[other] && over_ground(mine, there, py, gvy, eh)) { }
                    else if (mine * 2.0f < there) continue;
                    else if (tie && other >= 0 && cm != co && there > 0.0f) {
                        if (cm ? mine < there * 2.0f : mine * 2.0f < there) continue;
                    } else
                    if (tie && other >= 0 && other != id && id >= 0 && there > 0.0f &&
                        mine > there * 0.9999f && mine < there * 1.0001f &&
                        g_obj_d2[id] != g_obj_d2[other]) {
                        if (g_obj_d2[id] > g_obj_d2[other]) continue;
                        tiewon = g_tiemark;
                    } else if (mine < there) continue;
                }
            }
            int tu = ui >> 16, tv = vi >> 16;
            if (wraps) { tu &= wrap_mask; tv &= wrap_mask; }                           /* reflections wrap */
            else {
                if (tu < 0) tu = 0;
                if (tu > 255) tu = 255;
                if (tv < 0) tv = 0;
                if (tv > 255) tv = 255;
            }
            long o = (long)tv * 256 + tu;
            if (flat < 0 && o >= avail) continue;
            uint8_t idx = flat >= 0 ? (uint8_t)flat : page[o];
            if (keyed && idx == 0) continue;       /* routine 64: 0 = nothing */
            if (m->type == 256 && idx >= 240 && pm->highcolor) {
                /* START65H da74c..da7a5 applies the depth palette to the mixed pixel. */
                uint16_t under = os_pack565(os_pixel_rgb(fb[pi], g_pal));
                fb[pi] = high_fade(os_half565(under, pm->palette[idx]), fade);
                continue;
            }
            if (fade && !glass && !pm->highcolor) idx = fade[idx];
            if (m->type == 208) {
                fb[pi] = indexed_208(idx, (uint8_t)fb[pi], key_zero_208, g_smg);
                continue;
            }
            if (glass && pm->highcolor) {
                if (idx) fb[pi] = m->type == 288 ? high_blend565(fb[pi], idx, pm->palette) :
                    os_pixel565(os_half565(os_pack565(os_pixel_rgb(fb[pi], g_pal)), pm->palette[idx]));
                continue;
            }
            if (glass) {
                /*
                 * ROUTINE 224: the texel is not a colour, it is a STRENGTH,
                 * and what is drawn is looked up from what is already there:
                 *
                 *     pixel = SMG[strength * 256 + pixel]
                 *
                 * (0xcd9dd: `mov ah,[texture]; mov al,[screen]; mov al,fs:[eax]`.)
                 * MAPn.SMG is that table: 64 rows of 256, row 0 leaves the
                 * pixel alone and higher rows tint it more.  Track 4's
                 * headlight beams are this -- a fan of strengths laid on the
                 * road in front of each car, brightening whatever is under
                 * it -- and so are window glass and shadows.
                 *
                 * It works on palette numbers, which is what the picture is.
                 */
                if (!g_have_smg) { fb[pi] = pal_near(mix(g_pal[fb[pi]], g_pal[idx], 0.5f)); continue; }
                if (idx == 0) continue;
                const int under = fb[pi];
                int row = idx >= g_smg_rows ? g_smg_rows - 1 : idx;
                if (g_dbg_quad && sprite && row == 48) row = 64;      /* (a test: the dust's square shown whole) */
                fb[pi] = g_smg[row * 256 + under];
                continue;
            }
            if (fogged)                                /* (OS_FOG, a test: the haze's nearest colour) */
                idx = pal_near(mix(g_pal[idx], COL_FOG, 1.0f - expf(-1.0f / (iz * fog))));
            fb[pi] = pm->highcolor ? high_fade(flat >= 0 ? (uint16_t)flat : pm->palette[idx], fade) : tiewon ? pal_near(0xff00ff) : (uint8_t)idx;    /* (OS_TIEMARK: won on a tie of depth, by the nearer object) */
            /* the depth that is KEPT is the biased one too.  Keeping the raw
               depth let a later face that was really behind (a tyre's black
               outer wall after its hub disc, a window's reflection after the
               pillar painted over it) pass the test on a tie and overwrite. */
            zb[pi]  = iz * zbias;
            idb[pi] = (int16_t)id;
          }
        }
    }
}
tri_job g_tri[TRI_LIST];
int     g_tri_n, g_tri_listing;
int g_lanes = 4;                          /* how many are in use: OS_LANES (2, 3, 4 or 8) */
static const unsigned char g_lane_rows[9][8] = { {0}, {0xff}, {0x55, 0xaa}, {0x49, 0x92, 0x24}, {0x11, 0x22, 0x44, 0x88}, {0}, {0}, {0}, {1, 2, 4, 8, 16, 32, 64, 128} };
#define ROWS_ALL 0xff

/* a loop that waits for the other thread a few instructions long says so to the processor */
#if defined(__aarch64__) || defined(__arm__)
#define cpu_pause() __asm__ __volatile__("yield")
#elif defined(__i386__) || defined(__x86_64__)
#define cpu_pause() __builtin_ia32_pause()
#else
#define cpu_pause() ((void)0)
#endif

/* the thread that fills with this one (raster.h: LANES).  The thread and the two signals are the
   host's (host/thread.h); what the two threads read of each other are the language's own numbers */
typedef struct {
    host_signal *wake, *done;
    const tri_job *list;
    atomic_int listed, closed, busy, at[LANES];
    atomic_flag lane[LANES];
    atomic_int ending;                  /* raster_end: the thread is to return */
    host_thread *thread;
    /* before any filling, the helper paints the backdrop and clears the
       depths (it has nothing else to do while the first triangles are being
       worked out): 1 = asked for, 2 = done */
    atomic_int before;
    float yaw, pitch, roll, focal_x, focal_y;
    const sky *backdrop;
} tri_helper;

void frame_clear(float yaw, float pitch, float roll, const sky *s, float focal_x, float focal_y)
{
    sky_paint(yaw, pitch, roll, s, focal_x, focal_y);
    if(g_mirror_pass && g_rally_race_projection==RALLY_PROJECT_GLIDE && !g_rally_backdrop_pending){
        os_pixel row[320];
        for(int y=0;y<g_vh;y++){
            os_pixel *line=fb+y*FB_W;
            for(int x=0;x<320;x++)row[x]=line[638-2*x];
            memcpy(line,row,sizeof row);
        }
    }
    /* (whose a pixel is, idb, is only ever read where something is drawn already -- a depth is
       there -- so it is not cleared: half the clearing) */
    memset(zb, 0, sizeof(float) * (size_t)(FB_W * FB_H));
}

/*
 * Some of the lanes, if there is any to do: 1 = did some.  The lanes that are
 * furthest behind AND at the same place in the list are taken together, up to
 * `most` of them, and filled in one go (one set-up of a triangle for all of
 * their rows): the helper alone takes all four and fills whole triangles;
 * once both threads are at it each takes two, and one that runs out takes
 * what the other lets go of between its turns.
 */
static int lane_work(tri_helper *h, int most)
{
    const int n = atomic_load(&h->listed);
    int least = n;
    for (int k = 0; k < g_lanes; k++) {
        const int at = atomic_load(&h->at[k]);
        if (at < least) least = at;
    }
    if (least >= n) return 0;
    for (int pass = 0; pass < 2; pass++) {               /* first the ones furthest behind, then any */
        int got[LANES], ngot = 0, from = -1;
        unsigned rows = 0;
        for (int k = 0; k < g_lanes && ngot < most; k++) {
            const int at = atomic_load(&h->at[k]);
            if (at >= n || (pass == 0 ? at != least : (from >= 0 && at != from))) continue;
            if (atomic_flag_test_and_set(&h->lane[k])) continue;
            const int now = atomic_load(&h->at[k]);    /* (it may have moved before the lock was had) */
            if (now >= n || (from >= 0 ? now != from : (pass == 0 && now != least))) { atomic_flag_clear(&h->lane[k]); continue; }
            from = now;
            got[ngot++] = k;
            rows |= g_lane_rows[g_lanes][k];
        }
        if (!ngot) continue;
        const int some = 8;                              /* (short turns: when the other thread comes for lanes it does not wait long) */
        const int to = from + some < n ? from + some : n;
        for (int i = from; i < to; i++) raster_job(&h->list[i], (int)rows);
        for (int k = 0; k < ngot; k++) { atomic_store(&h->at[got[k]], to); atomic_flag_clear(&h->lane[got[k]]); }
        return 1;
    }
    return 0;
}

static int lanes_done(tri_helper *h)
{
    const int n = atomic_load(&h->listed);
    if (!atomic_load(&h->closed)) return 0;
    for (int k = 0; k < g_lanes; k++) if (atomic_load(&h->at[k]) < n) return 0;
    return 1;
}

static int tri_helper_run(void *arg)
{
    tri_helper *h = arg;
    for (;;) {
        host_signal_wait(h->wake);
        if (atomic_load(&h->ending)) return 0;
        if (!atomic_load(&h->busy)) continue;
        if (atomic_load(&h->before) == 1) {
            frame_clear(h->yaw, h->pitch, h->roll, h->backdrop, h->focal_x, h->focal_y);
            atomic_store(&h->before, 2);
        }
        for (;;) {
            if (lane_work(h, atomic_load(&h->closed) ? (g_lanes + 1) / 2 : g_lanes)) continue;
            if (lanes_done(h)) break;
            if (atomic_load(&h->closed)) cpu_pause();      /* the other thread is at the last of it */
            else host_signal_wait(h->wake);                                     /* more will be listed */
        }
        atomic_store(&h->busy, 0);
        host_signal_post(h->done);
    }
    return 0;
}

static tri_helper *g_helper;                             /* (put back with a part's statics; found again in the slot) */

static void tri_helper_free(tri_helper *h)
{
    if (h->wake) host_signal_free(h->wake);
    if (h->done) host_signal_free(h->done);
    os_keep_free(h);
}

static tri_helper *tri_helper_get(void)
{
    if (os_renderer()) return NULL;
    if (g_helper) return g_helper;
    tri_helper *h = g_helper = os_slot(3);
    if (!h && !getenv("OS_ONETHREAD")) {
        h = os_keep_calloc(1, sizeof *h);                /* (kept: not the port's memory, which a change of part frees) */
        if (h) {
            for (int k = 0; k < LANES; k++) atomic_flag_clear(&h->lane[k]);
            h->wake = host_signal_new();
            h->done = host_signal_new();
            if (h->wake && h->done) h->thread = host_thread_start(tri_helper_run, "filler", h);
        }
        if (!h || !h->thread) { if (h) tri_helper_free(h); h = NULL; setenv("OS_ONETHREAD", "1", 1); }
        os_slot_set(3, h);
        g_helper = h;
    }
    return h;
}

/* The program is ending, or a host lets the engines go: the second thread returns and is gone.
   Between two scenes only -- it is asleep then -- and a scene after it starts another. */
void raster_end(void)
{
    tri_helper *h = os_slot(3);
    if (!h) return;
    atomic_store(&h->ending, 1);
    host_signal_post(h->wake);
    host_thread_join(h->thread);
    tri_helper_free(h);
    os_slot_set(3, NULL);
    g_helper = NULL;
}

/* a scene begins: the backdrop and the cleared depths, by the helper if there is one while the
   first triangles are being worked out */
void raster_begin(float yaw, float pitch, float roll, const sky *s, float focal_x, float focal_y)
{
    tri_helper *h = tri_helper_get();
    if (h && !atomic_load(&h->busy)) {
        sky_ready(s);
        h->yaw = yaw; h->pitch = pitch; h->roll = roll;
        h->focal_x = focal_x; h->focal_y = focal_y; h->backdrop = s;
        h->list = g_tri;
        atomic_store(&h->listed, 0);
        atomic_store(&h->closed, 0);
        for (int k = 0; k < LANES; k++) atomic_store(&h->at[k], 0);
        atomic_store(&h->before, 1);
        atomic_store(&h->busy, 1);
        host_signal_post(h->wake);
    } else
        frame_clear(yaw, pitch, roll, s, focal_x, focal_y);
}

static int glide_order(const void *left, const void *right)
{
    unsigned a = *(const unsigned *)left, b = *(const unsigned *)right;
    int ia = g_tri[a].id, ib = g_tri[b].id;
    int ca = ia >= 0 && g_obj_carpet[ia], cb = ib >= 0 && g_obj_carpet[ib];
    if (ca != cb) return cb - ca;
    float da = ia >= 0 ? g_obj_painter[ia].distance2 : 0, db = ib >= 0 ? g_obj_painter[ib].distance2 : 0;
    if (da != db) return da > db ? -1 : 1;
    int ga = ia >= 0 ? g_obj_painter[ia].group : ia, gb = ib >= 0 ? g_obj_painter[ib].group : ib;
    if (ga != gb) return ga < gb ? -1 : 1;
    int sa = ia >= 0 && g_obj_painter[ia].shadow, sb = ib >= 0 && g_obj_painter[ib].shadow;
    if (sa != sb) return sb - sa;
    if (ia == ib && !(ia>=0 && (g_obj_painter[ia].vehicle || g_obj_painter[ia].ordered))) {
        int ta = g_tri[a].m->type, tb = g_tri[b].m->type;
        int pa = ta == 128 ? 0 : ta == 160 ? 1 : material_blends(ta) ? 3 : 2;
        int pb = tb == 128 ? 0 : tb == 160 ? 1 : material_blends(tb) ? 3 : 2;
        if (pa != pb) return pa - pb;
    }
    return a < b ? -1 : a != b;
}
void glide_fail(const char *why)
{
    char text[700];
    snprintf(text, sizeof text, "%s (3Dfx): %s\n", os_content_name(os_game()), why);
    os_fail(text);
}
void glide_prepare_target(void)
{
    if (g_glide && (g_glide_w != (unsigned)FB_W || g_glide_h != (unsigned)FB_H)) glide_close();
    if (!g_glide) {
        char err[512];
        g_glide = os_3dfx_open_backend(os_backend(), (unsigned)FB_W, (unsigned)FB_H, err, sizeof err);
        if (!g_glide) glide_fail(err);
        g_glide_w = (unsigned)FB_W; g_glide_h = (unsigned)FB_H;
        if (g_glide_next.w == g_glide_w && g_glide_next.h == g_glide_h) os_3dfx_fog_set(g_glide, &g_glide_next.fog);
        g_glide_next = (struct glide_next){0};
    }
}
/* the card's context is gone, and all that is in it (a frontend's: host/libretro/gl.c): the next picture opens
   another, which goes on from this one's fog */
void glide_context_lost(void)
{
    if (g_glide) {
        g_glide_next.w = g_glide_w; g_glide_next.h = g_glide_h;
        os_3dfx_fog_get(g_glide, &g_glide_next.fog);
    }
    const struct glide_next next = g_glide_next;
    glide_close();
    g_glide_next = next;
}
/*
 * THE CARD'S STATE (engine/state.h), in 3Dfx alone: its fog registers, which the next picture
 * begins with (the ground under a backdrop is fogged as the picture before left them), and the
 * size it was opened for -- a card of another size is opened anew, and has none.  Its textures
 * are read again.  A card that is not open is opened by the next picture: a state may come before
 * there is a context to open it in.
 */
void glide_state_list(os_state *io)
{
    if (!os_renderer()) return;
    unsigned size[2] = { g_glide ? g_glide_w : g_glide_next.w, g_glide ? g_glide_h : g_glide_next.h };
    os_3dfx_fog fog = g_glide_next.fog;
    if (g_glide) os_3dfx_fog_get(g_glide, &fog);
    os_state_var(io, size);
    os_state_var(io, fog);
    if (!os_state_reading(io)) return;
    if (g_glide && g_glide_w == size[0] && g_glide_h == size[1]) { os_3dfx_fog_set(g_glide, &fog); return; }
    glide_close();
    g_glide_next.w = size[0]; g_glide_next.h = size[1]; g_glide_next.fog = fog;
}
static void glide_flush(void)
{
    static uint32_t pixels[FB_MAXW * (FB_MAXH + TALL_ROWS)];
    static unsigned order[TRI_LIST];
    if (!g_tri_n && !g_rally_backdrop_pending) return;
    glide_prepare_target();
    for (int i = 0; i < FB_W * FB_H; ++i) pixels[i] = os_pixel_rgb(fb[i], g_pal);
    size_t bytes = (size_t)FB_W * FB_H * 4;
    if(os_3dfx_scene_depth(g_glide,g_rally_menu_depth))glide_fail("cannot set scene depth");
    if(os_3dfx_profile(g_glide,os_game()==OS_GAME_RALLY?OS_3DFX_PROFILE_RALLY:OS_3DFX_PROFILE_S2))glide_fail("cannot set renderer profile");
    /* S2_3DFX 0x37db8 and Rally STRT3FX 0x38056 set the same Glide
     * fog register independently of the RGB565 background clear. */
    const uint32_t fog=g_s2_cond==2?0xffb8b8b8u:0xff000000u;
    if(os_game()==OS_GAME_RALLY)
        os_3dfx_rally_fog_target(g_glide,fog);
    if (os_3dfx_begin(g_glide, pixels, bytes)) glide_fail("cannot begin frame");
    if(g_rally_backdrop_pending){
        if(os_3dfx_rally_backdrop(g_glide,&g_rally_backdrop_view,g_rally_backdrop_pixels,(uint16_t)g_ground_colour))
            glide_fail("cannot draw Rally backdrop");
        g_rally_backdrop_pending=0;
        g_rally_backdrop_pixels=NULL;
    }
    for (int i = 0; i < g_tri_n; ++i) order[i] = (unsigned)i;
    unsigned char owners[sizeof g_obj_painter / sizeof *g_obj_painter] = {0};
    if (g_rally_menu_depth) {
        unsigned next = 1;
        for (int i = 0; i < g_tri_n; ++i) {
            int id = g_tri[i].id;
            if (id < 0 || id >= (int)sizeof owners || owners[id]) continue;
            if (g_obj_painter[id].vehicle || (g_tri[i].m->type==160 && g_obj_painter[id].layered)) {
                if (next > 255) glide_fail("too many layered menu objects");
                owners[id] = (unsigned char)next++;
            }
        }
    }
    if (!g_rally_paint_world) qsort(order, (size_t)g_tri_n, sizeof *order, glide_order);
    for (int i = 0; i < g_tri_n; ++i) {
        const tri_job *j = &g_tri[order[i]];
        const material *m = j->m, *pm = m->type == 160 && g_env_mat >= 0 ? &g_mat[g_env_mat] : m;
        int fr = m->type == 160 ? pm->levels * j->env_phase >> 16 : pm->levels * (j->tex_phase & 0x3fff) >> 14;
        if (fr < 0 || fr >= pm->levels) fr = 0;
        os_3dfx_material mat = {0};
        mat.revision=g_rally_menu_bank_revision;
        mat.depth_bias=j->zbias;
        if (g_rally_menu_depth && j->id>=0 && j->id<(int)sizeof owners) mat.surface_owner=owners[j->id];
        mat.type = (unsigned)m->type; mat.width = mat.height = pm != m ? 128 : 256;
        mat.extent_u=pm->su;mat.extent_v=pm->sv;mat.bank_key=pm->bank_key;
        mat.texture_quality=pm->texture_quality;
        mat.flat_rgb = j->flat >= 0 ? (os_highcolor() ? os_rgb565((uint16_t)j->flat) : g_pal[j->flat & 255]) : 0xff000000;
        if (j->flat < 0 && pm->frame[fr]) {
            if (!pm->highcolor) glide_fail("material has no RGB565 palette");
            mat.indices = pm->frame[fr]; mat.bytes = (size_t)pm->frame_avail[fr]; mat.palette = pm->palette;
        }
        mat.blend_to = m->type == 288 ? g_high565_to : NULL;
        mat.blend_amount = m->type == 288 ? g_high565_amount : NULL;
        os_3dfx_vertex v[3] = {{j->ax,j->ay,j->ia,j->au,j->av}, {j->bx,j->by,j->ib,j->bu,j->bv}, {j->cx,j->cy,j->ic,j->cu,j->cv}};
        if (os_3dfx_draw(g_glide, &mat, v, g_fade_on ? g_fade_near : 0, g_fade_on ? g_fade_far : 0, fog)) glide_fail("cannot submit original material/triangle");
    }
    if (os_3dfx_end(g_glide, pixels, bytes)) glide_fail("GPU frame failed");
    for (int i = 0; i < FB_W * FB_H; ++i) fb[i] = os_pixel565(os_pack565(pixels[i]));
    g_tri_n = 0;
}

void raster_flush(void)
{
    if (os_renderer()) { glide_flush(); return; }
    tri_helper *h = tri_helper_get();
    if (!h) {
        for (int i = 0; i < g_tri_n; i++) raster_job(&g_tri[i], ROWS_ALL);
        g_tri_n = 0;
        return;
    }
    if (!atomic_load(&h->busy)) return;                /* nothing was listed, nothing asked for */
    atomic_store(&h->listed, g_tri_n);
    atomic_store(&h->closed, 1);
    host_signal_post(h->wake);
    while (atomic_load(&h->before) == 1) cpu_pause();
    while (!lanes_done(h))
        if (!lane_work(h, (g_lanes + 1) / 2)) cpu_pause();
    host_signal_wait(h->done);
    g_tri_n = 0;
}

void raster_list(const tri_job *j)
{
    if (os_renderer()) {
        if (g_tri_n == TRI_LIST) glide_fail("frame triangle capacity exceeded");
        g_tri[g_tri_n++] = *j;
        if (!g_tri_listing) glide_flush();
        return;
    }
    if (!g_tri_listing) { raster_job(j, ROWS_ALL); return; }
    if (g_tri_n == TRI_LIST) raster_flush();
    g_tri[g_tri_n++] = *j;
    tri_helper *h = tri_helper_get();
    if (!h) return;
    if (!atomic_load(&h->busy)) {                      /* the first of a list: the helper starts */
        h->list = g_tri;
        atomic_store(&h->listed, 0);
        atomic_store(&h->closed, 0);
        for (int k = 0; k < LANES; k++) atomic_store(&h->at[k], 0);
        atomic_store(&h->before, 0);
        atomic_store(&h->busy, 1);
        host_signal_post(h->wake);
    }
    if ((g_tri_n & 31) == 0) {                           /* and is told of more every 32 */
        atomic_store(&h->listed, g_tri_n);
        host_signal_post(h->wake);
    }
}

void draw_poly(float w[][3], float uv[][2], int n,
                      const material *m, int id)
{
    vtx in[8];
    for (int k = 0; k < n; k++) {
        to_view(w[k], &in[k]);
        in[k].u = uv[k][0];
        in[k].v = uv[k][1];
    }
    draw_poly_view(in, n, m, id);
}
