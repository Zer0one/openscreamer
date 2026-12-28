/*
 * glide_soft.c - the 3Dfx card on the CPU: a third answer to glide_gpu.h beside Metal and OpenGL,
 * for a host that has no graphics context to give, and for any system.
 *
 * It draws what the two games ask of the card (glide_material_state, render_3dfx.c), what the 3dfx logo
 * before them does (logo.c; fill_shaded), and refuses the rest: triangles with one texture of one level or a constant colour, the chroma key, the 64-entry
 * fog table, four blends, and the 16-bit picture with its 4 x 4 dither.  The sums a pixel goes
 * through are the shaders' (glide_rgb565.inc, glide.frag: the SST-1's own whole numbers), here in
 * whole numbers from the start; a triangle's corners and what runs across it are as the GPUs have
 * them (corners at 1/256 of a pixel, a pixel's middle inside, the top and left edges its own).
 *
 * Draws are listed and filled when somebody needs the picture.  The filling goes by strips of rows,
 * each strip all the triangles in their order, so any number of threads gives the same picture.
 */
#include "common/glide/glide_gpu_internal.h"
#include "common/maths.h"
#include "host/thread.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEX_SLOTS = 128, STRIP = 16, THREADS = 4, SUB = 8 };

/* a texture's pixels stay until the draws that name them are filled, whatever its slot gets next */
typedef struct soft_texture {
    struct soft_texture *next;                   /* the retired, freed after the filling */
    unsigned width, height;
    uint32_t pixels[];
} soft_texture;

enum { MIX_OPAQUE, MIX_ALPHA, MIX_GLASS, MIX_GLOW };        /* (4,0) (1,5) (4,2) (2,2) */

/* what the pixels of one draw have in common */
typedef struct {
    const soft_texture *texture;                 /* NULL: the constant colour */
    int     clamp_s, clamp_t, keyed, fogged, mix, depth, depth_write, texture_alpha;
    int     left, top, right, bottom, raster_x, raster_y;
    uint32_t key, fog, colour;                   /* rgb; the colour with its alpha */
    float   scale_s, scale_t;
    uint8_t owner;
    uint8_t fog_base[64], fog_delta[64];
    int     shaded, tinted, src, dst, over;      /* the logo's (fill_shaded): the corners' colours; times the texture's; the blend as the
                                                    card has it; whatever the depth says */
} soft_state;

typedef struct {
    int     state, top, bottom;                  /* rows that may have a pixel */
    int32_t x[3], y[3];                          /* the corners, clockwise or the other way made the same */
    float   at_x, at_y;                          /* the first corner, where the four below are */
    float   s, t, q, z, s_x, t_x, q_x, z_x, s_y, t_y, q_y, z_y;
    float   r, g, b, a, r_x, g_x, b_x, a_x, r_y, g_y, b_y, a_y;      /* (of a shaded one alone) */
} soft_triangle;

struct os_glide_soft {
    unsigned  width, height;
    uint32_t *colour[2];
    float    *depth;
    uint8_t  *owner;
    soft_texture *textures[TEX_SLOTS], *retired;
    soft_state *states;       int state_n, state_room;
    soft_triangle *triangles; int triangle_n, triangle_room;
    os_glide_state last;      int last_there;    /* the state the last of `states` was made of */
    /* the helpers */
    int           helpers;
    host_thread  *thread[THREADS - 1];
    host_signal  *wake, *done;
    atomic_int    strip, quit;
};

/* ------------------------------------------------------------- the SST-1's sums */

static uint32_t g_reciprocal[514];               /* 2^31 / (512 + i) */

/* 1 / W as the texture unit has it (glide_rgb565.inc, sst1_texture_reciprocal) */
static inline float reciprocal(float q)
{
    if (!(q > 0.0f)) return 0.0f;
    const float scale = q >= 1.0f ? 65536.0f : 4294967296.0f;
    const float whole = floorf(q * scale);
    if (whole == 0.0f) return 65536.0f;
    union { float f; uint32_t u; } v = { whole };
    const int power = (int)(v.u >> 23) - 127 - (q >= 1.0f ? 16 : 32);
    const uint32_t position = (v.u & 0x7fffff) >> 6, index = position >> 8, weight = position & 255;
    const uint32_t r = (g_reciprocal[index] * (256 - weight) + g_reciprocal[index + 1] * weight) >> 8;
    const int shift = -7 - power;
    return (shift >= 0 ? (float)((uint64_t)r << shift) : (float)(r >> -shift)) * (1.0f / 32768.0f);
}

/* the depth's 4 bits of exponent and 12 of mantissa, which the fog table is read by */
static inline unsigned w_depth(float q)
{
    if (q < 0.0f || q >= 1.0f) return 0;
    if (q <= 1.0f / 65536.0f) return 65535;
    union { float f; uint32_t u; } v = { q };
    const unsigned w = (126 - (v.u >> 23)) * 4096 + 4096 - ((v.u & 0x7fffff) >> 11);
    return w > 65535 ? 65535 : w;
}

static inline int dither(int x, int y)
{
    return ((((x ^ y) & 1) * 2) + (y & 1)) * 4 + ((x ^ y) & 2) + ((y >> 1) & 1);
}

static inline int blend(int c, int was, int alpha, int mix, int d, int bits)
{
    if (mix == MIX_OPAQUE) return c;
    const int under = ((was << bits) + 15 - d) >> bits;      /* (the dither taken out again) */
    int sum = mix == MIX_ALPHA ? ((c * (alpha + 1)) >> 8) + ((under * (256 - alpha)) >> 8)
            : mix == MIX_GLASS ? c + ((under * (c + 1)) >> 8)
            : ((c * (under + 1)) >> 8) + ((under * (c + 1)) >> 8);
    return sum > 255 ? 255 : sum;
}

/* four texels by sixteenths, each stage cut to whole numbers */
static inline uint32_t mix16(uint32_t a, uint32_t b, uint32_t w)
{
    const uint32_t m = 0x00ff00ff, even = (((a & m) * (16 - w) + (b & m) * w) >> 4) & m;
    return even | ((((a >> 8 & m) * (16 - w) + (b >> 8 & m) * w) << 4) & ~m);
}

/* a row of one triangle.  Always taken in with constants for the flags: a filler for each kind */
static inline __attribute__((always_inline))
void fill(const os_glide_soft *g, const soft_state *s, const soft_triangle *t, int y, int from, int to,
          const int textured, const int keyed, const int fogged, const int mix, const int depth)
{
    const size_t row = (size_t)y * g->width;
    uint32_t *out = g->colour[1] + row;
    const float down = ((float)y + 0.5f) - t->at_y;
    const float s0 = t->s + down * t->s_y, t0 = t->t + down * t->t_y, q0 = t->q + down * t->q_y, z0 = t->z + down * t->z_y;
    const uint32_t *const px = textured ? s->texture->pixels : NULL;
    const int w = textured ? (int)s->texture->width : 1, h = textured ? (int)s->texture->height : 1;
    const float fw = (float)w * 16.0f, fh = (float)h * 16.0f;
    const int fr = s->fog >> 16 & 255, fg = s->fog >> 8 & 255, fb = s->fog & 255;
    for (int x = from; x < to; x++) {
        const float across = ((float)x + 0.5f) - t->at_x;
        const float q = q0 + across * t->q_x;
        float z = 0;
        if (depth) {
            z = (z0 + across * t->z_x) * (1.0f / 65535.0f);
            z = z < 0 ? 0 : z > 1 ? 1 : z;
            if (!(s->owner && g->owner[row + x] == s->owner) && !(z >= g->depth[row + x])) continue;
        }
        uint32_t c = s->colour;
        if (textured) {
            const float r = reciprocal(q);
            float u = (s0 + across * t->s_x) * r * s->scale_s, v = (t0 + across * t->t_x) * r * s->scale_t;
            u = s->clamp_s ? (u > 0 ? u < 1 ? u : 1 : 0) : u - floorf(u);
            v = s->clamp_t ? (v > 0 ? v < 1 ? v : 1 : 0) : v - floorf(v);
            const int uu = (int)floorf(u * fw - 8.0f), vv = (int)floorf(v * fh - 8.0f);
            int x0 = uu >> 4, y0 = vv >> 4, x1 = x0 + 1, y1 = y0 + 1;
            if (x0 < 0) x0 = s->clamp_s ? 0 : w - 1;
            if (y0 < 0) y0 = s->clamp_t ? 0 : h - 1;
            if (x1 >= w) x1 = s->clamp_s ? w - 1 : 0;
            if (y1 >= h) y1 = s->clamp_t ? h - 1 : 0;
            const uint32_t *a = px + y0 * w, *b = px + y1 * w;
            c = mix16(mix16(a[x0], a[x1], uu & 15), mix16(b[x0], b[x1], uu & 15), vv & 15);
            if (keyed && (c & 0xffffff) == s->key) continue;
            if (!s->texture_alpha) c = (c & 0xffffff) | (s->colour & 0xff000000u);
        }
        int cr = c >> 16 & 255, cg = c >> 8 & 255, cb = c & 255;
        if (fogged) {
            const unsigned deep = w_depth(q), i = deep >> 10;
            const int f = s->fog_base[i] + ((s->fog_delta[i] * (int)(deep >> 2 & 255)) >> 10) + 1;
            cr += ((fr - cr) * f) >> 8; cg += ((fg - cg) * f) >> 8; cb += ((fb - cb) * f) >> 8;
        }
        const int d = dither(x + s->raster_x, y + s->raster_y);
        const uint32_t was = out[x];
        cr = blend(cr, was >> 16 & 248, (int)(c >> 24), mix, d, 1);
        cg = blend(cg, was >> 8 & 252, (int)(c >> 24), mix, d, 2);
        cb = blend(cb, was & 248, (int)(c >> 24), mix, d, 1);
        cr = (((cr << 1) - (cr >> 4) + (cr >> 7) + d) >> 4) << 3;
        cg = (((cg << 2) - (cg >> 4) + (cg >> 6) + d) >> 4) << 2;
        cb = (((cb << 1) - (cb >> 4) + (cb >> 7) + d) >> 4) << 3;
        out[x] = (c & 0xff000000u) | (uint32_t)cr << 16 | (uint32_t)cg << 8 | (uint32_t)cb;
        if (depth) { g->owner[row + x] = s->owner; if (s->depth_write) g->depth[row + x] = z; }
    }
}

/* THE LOGO'S TRIANGLES (logo.c), the one drawing that is not the two games': the corners' colours, alone or
   times the texture's, the strips beside the edges by the corners' alpha, a depth that is W's, two more
   blends.  The sums are the shader's as it writes them; nothing here is in the games' own filler. */
static int whole(float v) { return (int)((v < 0 ? 0 : v > 1 ? 1 : v) * 255.0f + 0.5f); }
static int written(int c, int was, int alpha, const soft_state *s, int d, int bits)
{
    if (s->src != 4 || s->dst != 0) {
        const int under = ((was << bits) + 15 - d) >> bits;
        c = (s->src == 4 ? c : (c * (s->src == 2 ? under + 1 : alpha + 1)) >> 8) +
            (s->dst == 4 ? under : s->dst == 5 ? (under * (256 - alpha)) >> 8 : 0);
        c = c > 255 ? 255 : c;
    }
    return bits == 2 ? (((c << 2) - (c >> 4) + (c >> 6) + d) >> 4) << 2 : (((c << 1) - (c >> 4) + (c >> 7) + d) >> 4) << 3;
}
static void fill_shaded(const os_glide_soft *g, const soft_state *s, const soft_triangle *t, int y, int from, int to)
{
    const float down = ((float)y + 0.5f) - t->at_y;
    for (int x = from; x < to; x++) {
        const float across = ((float)x + 0.5f) - t->at_x, q = t->q + down * t->q_y + across * t->q_x;
        const size_t at = (size_t)y * g->width + (size_t)x;
        const float z = (float)w_depth(q) / 65535.0f;
        if (!s->over && !(z <= g->depth[at])) continue;
#define RUNS(name) (t->name + down * t->name##_y + across * t->name##_x)
        float c[3] = { 1, 1, 1 };
        if (s->texture) {
            const int w = (int)s->texture->width, h = (int)s->texture->height;
            const float r = reciprocal(q);
            float u = RUNS(s) * r * s->scale_s, v = RUNS(t) * r * s->scale_t;
            u = u < 0 ? 0 : u > 1 ? 1 : u; v = v < 0 ? 0 : v > 1 ? 1 : v;      /* (it ends at its edge) */
            const int uu = (int)floorf(u * (float)w * 16.0f - 8.0f), vv = (int)floorf(v * (float)h * 16.0f - 8.0f);
            const int x0 = uu < 0 ? 0 : uu >> 4, y0 = vv < 0 ? 0 : vv >> 4;
            const int x1 = uu < 0 ? 0 : x0 + 1 < w ? x0 + 1 : x0, y1 = vv < 0 ? 0 : y0 + 1 < h ? y0 + 1 : y0;
            const uint32_t *a = s->texture->pixels + y0 * w, *b = s->texture->pixels + y1 * w;
            const uint32_t p = mix16(mix16(a[x0], a[x1], uu & 15), mix16(b[x0], b[x1], uu & 15), vv & 15);
            for (int k = 0; k < 3; k++) c[k] = (float)(p >> (16 - 8 * k) & 255) / 255.0f;
        }
        if (s->shaded) { c[0] *= RUNS(r) / 255.0f; c[1] *= RUNS(g) / 255.0f; c[2] *= RUNS(b) / 255.0f; }
        const int alpha = whole(RUNS(a) / 255.0f), d = dither(x, (int)g->height - 1 - y);      /* (its rows go up) */
#undef RUNS
        uint32_t *const out = &g->colour[1][at], was = *out;
        int put[3];
        for (int k = 0; k < 3; k++) {
            int n = whole(c[k]);
            if (s->fogged) {
                const unsigned deep = w_depth(q), i = deep >> 10;
                const int f = s->fog_base[i] + ((s->fog_delta[i] * (int)(deep >> 2 & 255)) >> 10) + 1;
                n += (((int)(s->fog >> (16 - 8 * k) & 255) - n) * f) >> 8;
            }
            put[k] = written(n, (int)(was >> (16 - 8 * k)) & (k == 1 ? 252 : 248), alpha, s, d, k == 1 ? 2 : 1);
        }
        *out = (uint32_t)alpha << 24 | (uint32_t)put[0] << 16 | (uint32_t)put[1] << 8 | (uint32_t)put[2];
        if (s->depth_write) g->depth[at] = z;
    }
}

static void fill_kind(const os_glide_soft *g, const soft_state *s, const soft_triangle *t, int y, int from, int to)
{
#define KIND(textured, keyed, fogged, mix) fill(g, s, t, y, from, to, textured, keyed, fogged, mix, 0)
    if (s->tinted) fill_shaded(g, s, t, y, from, to);
    else if (s->depth) fill(g, s, t, y, from, to, s->texture != NULL, s->keyed, s->fogged, s->mix, 1);
    else if (!s->texture) fill(g, s, t, y, from, to, 0, 0, s->fogged, s->mix, 0);
    else if (s->mix == MIX_OPAQUE) {
        if (s->keyed) { if (s->fogged) KIND(1, 1, 1, MIX_OPAQUE); else KIND(1, 1, 0, MIX_OPAQUE); }
        else if (s->fogged) KIND(1, 0, 1, MIX_OPAQUE); else KIND(1, 0, 0, MIX_OPAQUE);
    } else if (s->mix == MIX_ALPHA) { if (s->fogged) KIND(1, s->keyed, 1, MIX_ALPHA); else KIND(1, s->keyed, 0, MIX_ALPHA); }
    else KIND(1, s->keyed, s->fogged, s->mix);
#undef KIND
}

static inline int64_t floor_div(int64_t a, int64_t b) { const int64_t q = a / b; return q - (a % b != 0 && (a < 0) != (b < 0)); }

/* one triangle's rows from `top` up to `bottom` */
static void triangle_rows(const os_glide_soft *g, const soft_triangle *t, int top, int bottom)
{
    const soft_state *s = &g->states[t->state];
    if (top < t->top) top = t->top;
    if (bottom > t->bottom) bottom = t->bottom;
    for (int y = top; y < bottom; y++) {
        const int64_t middle = ((int64_t)y << SUB) + (1 << (SUB - 1));
        int64_t from = s->left, to = s->right;
        for (int k = 0; k < 3; k++) {            /* inside of an edge: e - down * x * 2^SUB < 0; 0 is a top or left edge's own */
            const int n = k == 2 ? 0 : k + 1;
            const int64_t across = (int64_t)t->x[n] - t->x[k], down = (int64_t)t->y[n] - t->y[k];
            const int64_t e = across * (middle - t->y[k]) + down * t->x[k] - down * (1 << (SUB - 1));
            if (down > 0) {                      /* a left edge */
                const int64_t first = -floor_div(-e, down * (1 << SUB));
                if (first > from) from = first;
            } else if (down < 0) {               /* a right one */
                const int64_t end = -floor_div(e, -down * (1 << SUB));
                if (end < to) to = end;
            } else if (e > 0 || (e == 0 && across > 0)) { to = from; break; }
        }
        if (from < to) fill_kind(g, s, t, y, (int)from, (int)to);
    }
}

/* ------------------------------------------------------------- the filling */

static void strips(os_glide_soft *g)
{
    const int n = ((int)g->height + STRIP - 1) / STRIP;
    for (int k; (k = atomic_fetch_add(&g->strip, 1)) < n; )
        for (int i = 0; i < g->triangle_n; i++) {
            const soft_triangle *t = &g->triangles[i];
            if (t->top < (k + 1) * STRIP && t->bottom > k * STRIP) triangle_rows(g, t, k * STRIP, (k + 1) * STRIP);
        }
}

static int helper(void *with)
{
    os_glide_soft *g = with;
    for (;;) {
        host_signal_wait(g->wake);
        if (atomic_load(&g->quit)) return 0;
        strips(g);
        host_signal_post(g->done);
    }
}

static void finish(os_glide_soft *g)
{
    if (g->triangle_n) {
        atomic_store(&g->strip, 0);
        for (int i = 0; i < g->helpers; i++) host_signal_post(g->wake);
        strips(g);
        for (int i = 0; i < g->helpers; i++) host_signal_wait(g->done);
    }
    g->triangle_n = g->state_n = g->last_there = 0;
    while (g->retired) { soft_texture *t = g->retired; g->retired = t->next; free(t); }
}

/* ------------------------------------------------------------- what is asked of the card */

void os_glide_soft_close(os_glide_soft *g)
{
    if (!g) return;
    atomic_store(&g->quit, 1);
    for (int i = 0; i < g->helpers; i++) host_signal_post(g->wake);
    for (int i = 0; i < g->helpers; i++) host_thread_join(g->thread[i]);
    if (g->wake) host_signal_free(g->wake);
    if (g->done) host_signal_free(g->done);
    g->triangle_n = 0;
    while (g->retired) { soft_texture *t = g->retired; g->retired = t->next; free(t); }
    for (int i = 0; i < TEX_SLOTS; i++) free(g->textures[i]);
    free(g->colour[0]); free(g->colour[1]); free(g->depth); free(g->owner); free(g->states); free(g->triangles); free(g);
}

os_glide_soft *os_glide_soft_open(unsigned w, unsigned h, char *error, size_t room)
{
    if (error && room) error[0] = 0;
    os_glide_soft *g = w && h && w <= 4096 && h <= 4096 ? calloc(1, sizeof *g) : NULL;
    const size_t n = (size_t)w * h;
    if (g) {
        g->width = w; g->height = h;
        g->colour[0] = malloc(n * 4); g->colour[1] = malloc(n * 4); g->depth = malloc(n * sizeof *g->depth); g->owner = malloc(n);
    }
    if (!g || !g->colour[0] || !g->colour[1] || !g->depth || !g->owner) {
        if (error && room) snprintf(error, room, "no memory for a picture of %u x %u", w, h);
        os_glide_soft_close(g);
        return NULL;
    }
    for (unsigned i = 0; i < 514; i++) g_reciprocal[i] = 2147483648u / (512 + i);
    g->wake = host_signal_new(); g->done = host_signal_new();
    if (g->wake && g->done)
        for (int i = 0; i < THREADS - 1; i++) {
            if (!(g->thread[g->helpers] = host_thread_start(helper, "glide", g))) break;
            g->helpers++;
        }
    os_glide_soft_clear(g, 0xff000000); os_glide_soft_swap(g); os_glide_soft_clear(g, 0xff000000);
    return g;
}

int os_glide_soft_clear_depth(os_glide_soft *g, uint32_t argb, float depth)
{
    if (!g || !isfinite(depth) || depth < 0 || depth > 1) return -1;
    finish(g);
    const size_t n = (size_t)g->width * g->height;
    for (size_t i = 0; i < n; i++) { g->colour[1][i] = argb; g->depth[i] = depth; }
    memset(g->owner, 0, n);
    return 0;
}
int os_glide_soft_clear(os_glide_soft *g, uint32_t argb) { return os_glide_soft_clear_depth(g, argb, 1); }

int os_glide_soft_read_buffer(os_glide_soft *g, unsigned buffer, void *bgra, size_t room)
{
    if (!g || buffer > 1 || !bgra || room < (size_t)g->width * g->height * 4) return -1;
    finish(g);
    memcpy(bgra, g->colour[buffer], (size_t)g->width * g->height * 4);
    return 0;
}
int os_glide_soft_read(os_glide_soft *g, void *bgra, size_t room) { return os_glide_soft_read_buffer(g, 1, bgra, room); }

int os_glide_soft_write_buffer(os_glide_soft *g, unsigned buffer, const void *bgra, size_t bytes)
{
    if (!g || buffer > 1 || !bgra || bytes < (size_t)g->width * g->height * 4) return -1;
    finish(g);
    memcpy(g->colour[buffer], bgra, (size_t)g->width * g->height * 4);
    return 0;
}

int os_glide_soft_swap(os_glide_soft *g)
{
    if (!g) return -1;
    finish(g);
    uint32_t *front = g->colour[0]; g->colour[0] = g->colour[1]; g->colour[1] = front;
    return 0;
}

int os_glide_soft_texture(os_glide_soft *g, unsigned slot, unsigned w, unsigned h, unsigned levels, const uint32_t *bgra, size_t bytes)
{
    const size_t n = (size_t)w * h * 4;
    if (!g || slot >= TEX_SLOTS || !bgra || !w || !h || w > 256 || h > 256 || levels != 1 || bytes < n) return -1;
    soft_texture *t = malloc(sizeof *t + n);
    if (!t) return -1;
    t->width = w; t->height = h;
    memcpy(t->pixels, bgra, n);
    if (g->textures[slot]) { g->textures[slot]->next = g->retired; g->retired = g->textures[slot]; }
    g->textures[slot] = t;
    g->last_there = 0;
    return 0;
}

static uint32_t colour_of(const float f[4])
{
    uint32_t c = 0;
    static const int place[4] = { 16, 8, 0, 24 };
    for (int i = 0; i < 4; i++) { const float v = f[i] < 0 ? 0 : f[i] > 1 ? 1 : f[i]; c |= (uint32_t)(v * 255.0f + 0.5f) << place[i]; }
    return c;
}

static int fog_of(const os_glide_state *s, soft_state *o)
{
    const uint32_t *p = s->p;
    if (p[GS_FOG_MODE] == 3) {
        o->fogged = 1; o->fog = p[GS_FOG_COLOR] & 0xffffff;
        for (int i = 0; i < 64; i++) {
            const int base = (int)s->f[8 + i], next = (int)s->f[8 + (i < 63 ? i + 1 : 63)], delta = (next - base) * 4;
            o->fog_base[i] = (uint8_t)base; o->fog_delta[i] = (uint8_t)(delta < 0 ? 0 : delta > 255 ? 255 : delta);
        }
    } else if (p[GS_FOG_MODE]) return -1;
    return 0;
}

/* the same as the logo sets it (fill_shaded): known by its depth, which is W's */
static int shaded_state_of(const os_glide_soft *g, const os_glide_state *s, soft_state *o)
{
    const uint32_t *p = s->p;
    if (p[GS_ALPHA_SOURCE] != 1 || p[GS_KEY_MODE] || (p[GS_DEPTH_CMP] != 3 && p[GS_DEPTH_CMP] != 7) || s->f[GS_SURFACE_OWNER] != 0) return -1;
    if ((p[GS_SRC_RGB] != 1 && p[GS_SRC_RGB] != 2 && p[GS_SRC_RGB] != 4) || (p[GS_DST_RGB] != 0 && p[GS_DST_RGB] != 4 && p[GS_DST_RGB] != 5)) return -1;
    if (p[GS_COLOR_LOCAL]) return -1;
    if (p[GS_COLOR_FUNC] == 1) o->shaded = 1;
    else if (p[GS_COLOR_FUNC] == 3 && p[GS_COLOR_OTHER] == 1 && (p[GS_COLOR_FACTOR] == 1 || p[GS_COLOR_FACTOR] == 8)) {
        if (!p[GS_TEXTURE] || !g->textures[p[GS_TEXTURE] - 1] || p[GS_TEX_FUNC] != 1 || p[GS_TEX_INVERT] || !p[GS_MIN_FILTER] || !p[GS_MAG_FILTER] || !p[GS_CLAMP_S] || !p[GS_CLAMP_T]) return -1;
        o->texture = g->textures[p[GS_TEXTURE] - 1];
        o->scale_s = s->f[4]; o->scale_t = s->f[5];
        o->shaded = p[GS_COLOR_FACTOR] == 1;
    } else return -1;
    o->tinted = 1;
    o->src = (int)p[GS_SRC_RGB]; o->dst = (int)p[GS_DST_RGB]; o->over = p[GS_DEPTH_CMP] == 7; o->depth_write = p[GS_DEPTH_WRITE] != 0;
    o->left = (int)p[GS_LEFT]; o->top = (int)p[GS_TOP]; o->right = (int)p[GS_RIGHT]; o->bottom = (int)p[GS_BOTTOM];
    o->raster_x = (int)s->f[GS_RASTER_X]; o->raster_y = (int)s->f[GS_RASTER_Y];
    return fog_of(s, o);
}

/* the card's state as the games set it, or -1 for one they do not */
static int soft_state_of(const os_glide_soft *g, const os_glide_state *s, soft_state *o)
{
    const uint32_t *p = s->p;
    memset(o, 0, sizeof *o);
    if (p[GS_WIDTH] != g->width || p[GS_HEIGHT] != g->height || p[GS_RIGHT] > g->width || p[GS_BOTTOM] > g->height) return -1;
    if (s->f[GS_SST1_WRITE] == 0 || p[GS_COLOR_INVERT] || p[GS_MIPMAP] || p[GS_TEXTURE] > TEX_SLOTS) return -1;
    if (p[GS_DEPTH_MODE] == 2) return shaded_state_of(g, s, o);
    /* the colour: the texture's, or the constant one */
    int from_texture;
    if (p[GS_COLOR_FUNC] == 3 && p[GS_COLOR_FACTOR] == 8 && (p[GS_COLOR_OTHER] == 1 || p[GS_COLOR_OTHER] == 2)) from_texture = p[GS_COLOR_OTHER] == 1;
    else if (p[GS_COLOR_FUNC] == 1 && p[GS_COLOR_LOCAL] == 1) from_texture = 0;
    else return -1;
    o->colour = colour_of(s->f);
    if (from_texture) {
        if (!p[GS_TEXTURE] || !g->textures[p[GS_TEXTURE] - 1]) return -1;
        if (p[GS_TEX_FUNC] != 1 || p[GS_TEX_INVERT] || p[GS_TEX_ALPHA_INVERT] || !p[GS_MIN_FILTER] || !p[GS_MAG_FILTER]) return -1;
        o->texture = g->textures[p[GS_TEXTURE] - 1];
        o->clamp_s = p[GS_CLAMP_S] != 0; o->clamp_t = p[GS_CLAMP_T] != 0;
        o->scale_s = s->f[4]; o->scale_t = s->f[5];
        if (p[GS_KEY_MODE] > 1) return -1;
        o->keyed = p[GS_KEY_MODE] == 1; o->key = p[GS_KEY_COLOR] & 0xffffff;
    }
    if (p[GS_ALPHA_SOURCE] == 2) { o->texture_alpha = 1; if (!from_texture) o->colour |= 0xff000000u; }     /* (no texture: 255) */
    else if (p[GS_ALPHA_SOURCE] != 0) return -1;
    if (fog_of(s, o)) return -1;
    const unsigned src = p[GS_SRC_RGB], dst = p[GS_DST_RGB];
    if (src == 4 && dst == 0) o->mix = MIX_OPAQUE;
    else if (src == 1 && dst == 5) o->mix = MIX_ALPHA;
    else if (src == 4 && dst == 2) o->mix = MIX_GLASS;
    else if (src == 2 && dst == 2) o->mix = MIX_GLOW;
    else return -1;
    if (p[GS_DEPTH_MODE]) {
        if (p[GS_DEPTH_MODE] != 1 || p[GS_DEPTH_CMP] != 6 || !(s->f[GS_SURFACE_OWNER] >= 0) || s->f[GS_SURFACE_OWNER] > 255) return -1;
        o->depth = 1; o->depth_write = p[GS_DEPTH_WRITE] != 0; o->owner = (uint8_t)s->f[GS_SURFACE_OWNER];
    }
    o->left = (int)p[GS_LEFT]; o->top = (int)p[GS_TOP]; o->right = (int)p[GS_RIGHT]; o->bottom = (int)p[GS_BOTTOM];
    o->raster_x = (int)s->f[GS_RASTER_X]; o->raster_y = (int)s->f[GS_RASTER_Y];
    return 0;
}

static int room_for(void **list, int n, int *room, size_t size)
{
    if (n < *room) return 1;
    const int more = *room ? *room * 2 : 1024;
    void *p = realloc(*list, (size_t)more * size);
    if (!p) return 0;
    *list = p; *room = more;
    return 1;
}

static int32_t snapped(float v) { return (int32_t)lrintf(v * (float)(1 << SUB)); }

int os_glide_soft_draw(os_glide_soft *g, const os_glide_state *state, const os_glide_vertex *v, unsigned count, int lines)
{
    if (!g || !state || !v || !count || count % 3 || lines) return -1;
    if (!g->last_there || memcmp(&g->last, state, sizeof *state)) {
        if (!room_for((void **)&g->states, g->state_n, &g->state_room, sizeof *g->states)) return -1;
        if (soft_state_of(g, state, &g->states[g->state_n])) return -1;
        g->state_n++; g->last = *state; g->last_there = 1;
    }
    const soft_state *s = &g->states[g->state_n - 1];
    for (; count; count -= 3, v += 3) {
        soft_triangle t = { .state = g->state_n - 1 };
        for (int i = 0; i < 3; i++) {
            if (!(fabsf(v[i].x) < 4000000.0f) || !(fabsf(v[i].y) < 4000000.0f)) return -1;
            t.x[i] = snapped(v[i].x); t.y[i] = snapped(v[i].y);
        }
        const int64_t area = ((int64_t)t.x[1] - t.x[0]) * ((int64_t)t.y[2] - t.y[0]) - ((int64_t)t.x[2] - t.x[0]) * ((int64_t)t.y[1] - t.y[0]);
        if (!area) continue;
        const int a = area > 0 ? 2 : 1, b = 3 - a;                   /* the corners so that the inside is on one side */
        int32_t low = t.y[0], high = t.y[0];
        for (int i = 1; i < 3; i++) { if (t.y[i] < low) low = t.y[i]; if (t.y[i] > high) high = t.y[i]; }
        const int64_t half = 1 << (SUB - 1);
        t.top = (int)((low - half + (1 << SUB) - 1) >> SUB); t.bottom = (int)((high - half) >> SUB) + 1;
        if (t.top < s->top) t.top = s->top;
        if (t.bottom > s->bottom) t.bottom = s->bottom;
        if (t.top >= t.bottom) continue;
        const double unit = 1.0 / (1 << SUB), x1 = (t.x[1] - (double)t.x[0]) * unit, y1 = (t.y[1] - (double)t.y[0]) * unit,
                     x2 = (t.x[2] - (double)t.x[0]) * unit, y2 = (t.y[2] - (double)t.y[0]) * unit, over = 1.0 / (x1 * y2 - x2 * y1);
        t.at_x = (float)(t.x[0] * unit); t.at_y = (float)(t.y[0] * unit);
#define PLANE(name, field) do { const double d1 = (double)v[1].field - v[0].field, d2 = (double)v[2].field - v[0].field; \
        t.name = v[0].field; t.name##_x = (float)((d1 * y2 - d2 * y1) * over); t.name##_y = (float)((d2 * x1 - d1 * x2) * over); } while (0)
        PLANE(s, sow); PLANE(t, tow); PLANE(z, ooz);
        PLANE(q, q);
        if (s->tinted) { PLANE(r, r); PLANE(g, g); PLANE(b, b); PLANE(a, a); }
#undef PLANE
        if (s->fogged && (v[0].q != v[0].oow || v[1].q != v[1].oow || v[2].q != v[2].oow)) return -1;     /* (one W for both, as the games have) */
        const int32_t ax = t.x[a], ay = t.y[a], bx = t.x[b], by = t.y[b];
        t.x[1] = ax; t.y[1] = ay; t.x[2] = bx; t.y[2] = by;
        if (!room_for((void **)&g->triangles, g->triangle_n, &g->triangle_room, sizeof *g->triangles)) return -1;
        g->triangles[g->triangle_n++] = t;
    }
    return 0;
}

/* (nobody captures draws before their background here) */
int os_glide_soft_defer_begin(os_glide_soft *g) { (void)g; return -1; }
int os_glide_soft_defer_submit(os_glide_soft *g, const void *bgra, size_t bytes) { (void)g; (void)bgra; (void)bytes; return -1; }
int os_glide_soft_defer_cancel(os_glide_soft *g) { (void)g; return -1; }
