/*
 * logo.c - the 3dfx logo that turns in as the card is opened, before the game's first screen.
 *
 * On a PC the logo is not the games': the card's library (GLIDE2X.OVL, on the Rally disc HOTCGL/
 * VOODOO.OVL) shows it when a program opens the card for the first time.  It is drawn: three meshes
 * with a matrix each for every picture, three small textures, a light.  All of them are 3dfx's, and
 * NONE IS HERE: they are read from that library, which the player puts where the program looks for it
 * (host_system_dir); the library is read, never run.  Without the file, or with one this does not
 * know, there is no logo, and the game begins as it always did.  logo_3dfx (host/settings.h) is the
 * player's choice.
 *
 * WHAT IS DRAWN is written from the library's own picture loop (0x10e3c and on), with the card's
 * public calls, here those of glide_gpu.h.  The card is the one on the CPU (glide_soft.c) WHATEVER DRAWS THE
 * GAME: some thousand strips and faces go one over the other in turn, and a graphics card has to stop
 * between them (OpenGL: 200 ms a picture on an M-series Mac; the CPU: 2).  The two cards' pictures are
 * the same but for a step of a colour here and there.
 *
 *   74 pictures of 640 x 480, two sweeps of a 60 Hz screen each: 30 a second.  They go by the
 *   game's clock, so that they last as long at every frame rate
 *   the first 21 come out of black and the last 14 go back into it, by the fog table with one value
 *   object 2 and object 0 without a mark in the depth; the shadow, a square whose corners go
 *   from the light onto the plane under the logo, multiplied into the picture; object 1, whose
 *   faces are the textured letters, faces that show the room's reflection alone, or plain ones; and the
 *   letters' faces again with the reflection added
 *   some edges of the faces are marked: a strip one pixel wide goes out from them into nothing,
 *   which is how the card's library smooths an edge
 *
 * The library reads no key and makes no sound while the logo is there; so does this.
 *
 * THE STATE (engine/state.h) is the time the logo began at: which picture is due follows from the
 * clock, and the picture is drawn whole each time.
 */
#include "common/glide/logo.h"

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/glide/glide_gpu.h"
#include "common/glide/gpu_backend.h"
#include "engine/flow.h"
#include "engine/render_format.h"
#include "engine/state.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/input.h"
#include "host/port.h"
#include "host/settings.h"
#include "host/source.h"
#include "common/picture.h"

enum { WIDE = 640, HIGH = 480, PICTURES = 75, A_SECOND = 30, MESHES = 3, TEXTURES = 3, LEVELS = 7,
       CODE = 0x9800, DATA = 0x2b800, SIZE = 348791, MOST_VERTICES = 1694 };
#define IN_DATA(address) (DATA + (address) - 0x50000)
#define IN_CODE(address) (CODE + (address) - 0x10000)
enum { LETTERS, ROOM, SHADOW };                  /* the textures */
enum { TEXTURED, REFLECTING };                   /* the faces' materials; 2, 3 and 4 are plain */

typedef struct { float x, y, z, nx, ny, nz; } corner;           /* turned by its object's matrix */

static struct {
    unsigned char *file;
    os_glide_gpu  *card;
    os_pixel      *picture;
    int            drawn;                        /* which picture that is, 0: none */
} g_logo;
static struct { int begun; uint64_t from; } g_logo_time;

static const struct { int vertex, vertices, face, faces; } mesh[MESHES] = {
    { IN_DATA(0x53420),   68, IN_DATA(0x53ca0),  100 },
    { IN_DATA(0x54470), 1694, IN_DATA(0x61830), 1606 },
    { IN_DATA(0x695a8),   34, IN_DATA(0x699e8),   32 },
};
enum { VERTEX = 32, FACE = 20, MATRICES = IN_DATA(0x69c9c), COUNT = IN_DATA(0x69c98) };
static const struct { int at, wide, high; } texture[TEXTURES] = {
    { IN_DATA(0x6d59c), 64, 64 }, { IN_DATA(0x6ef14), 32, 32 }, { IN_DATA(0x6f88c), 64, 32 },
};

/* ---- the file: what is outside is not trusted ---- */

static uint32_t word(int at)
{
    const unsigned char *p = g_logo.file + at;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static float number(int at)
{
    union { uint32_t u; float f; } v = { word(at) };
    return v.f;
}
static int numbers_fit(int at, int count, float most)
{
    for (int i = 0; i < count; i++) if (!(fabsf(number(at + 4 * i)) <= most)) return 0;      /* (not a number: no) */
    return 1;
}
/* Is it the library whose places are the ones above?  Its size, and then the tables themselves: every
   number in its range, every face's corners in its mesh, the textures' heads.  Any other sum of
   the file does not matter: only what is used is asked for. */
static int fits(void)
{
    if (word(COUNT) != PICTURES || !numbers_fit(MATRICES, PICTURES * MESHES * 16, 1e5f)) return 0;
    for (int m = 0; m < MESHES; m++) {
        if (!numbers_fit(mesh[m].vertex, mesh[m].vertices * 8, 1e5f)) return 0;
        for (int i = 0; i < mesh[m].faces; i++) {
            const int at = mesh[m].face + i * FACE;
            for (int k = 0; k < 3; k++) if (word(at + 4 * k) >= (uint32_t)mesh[m].vertices) return 0;
            if (word(at + 12) > 4 || word(at + 16) > 7) return 0;
        }
    }
    static const uint32_t format[TEXTURES] = { 1, 3, 3 };          /* (YIQ 4:2:2, two of brightness) */
    for (int t = 0; t < TEXTURES; t++)
        if (word(texture[t].at) != (uint32_t)texture[t].wide || word(texture[t].at + 4) != (uint32_t)texture[t].high ||
            word(texture[t].at + 0x14) != format[t]) return 0;
    return numbers_fit(IN_CODE(0x10010), 12, 1e5f) && numbers_fit(IN_CODE(0x10040), 8, 256) && numbers_fit(IN_CODE(0x10060), 3, 1e5f);
}

static void let_go(void)
{
    logo_card_close();
    free(g_logo.file); free(g_logo.picture);
    g_logo.file = NULL; g_logo.picture = NULL; g_logo.drawn = 0;
}

static int file_take(void)
{
    char path[1200];
    long size = 0;
    if (!os_source_beside(host_system_dir(), "VOODOO.OVL", path, sizeof path)) return 0;
    FILE *f = (fopen)(path, "rb");
    if (!f) return 0;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);
    g_logo.file = size == SIZE && !fseek(f, 0, SEEK_SET) ? malloc(SIZE) : NULL;
    const int whole = g_logo.file && fread(g_logo.file, 1, SIZE, f) == SIZE;
    fclose(f);
    if (whole && fits()) return 1;
    printf("3dfx logo: \"%s\" is not the library that is known: no logo\n", path);
    let_go();
    return 0;
}

/* ---- the card ---- */

static uint32_t bgra(int r, int g, int b)
{
#define BYTE(v) (uint32_t)((v) < 0 ? 0 : (v) > 255 ? 255 : (v))
    return 0xff000000u | BYTE(r) << 16 | BYTE(g) << 8 | BYTE(b);
#undef BYTE
}
static int ninth(uint32_t v, int shift) { const int n = (int)(v >> shift & 511); return n > 255 ? n - 512 : n; }

/* Every size of a texture is one of its own on the card: the size is chosen a face at a time (level_of),
   and the four texels are mixed by the card's own whole numbers. */
static int textures_up(void)
{
    for (int t = 0; t < TEXTURES; t++) {
        const int table = texture[t].at + 0x18;
        int at = texture[t].at + 0x420, w = texture[t].wide, h = texture[t].high;
        for (int level = 0; level < LEVELS && w * h > 0; level++) {
            uint32_t pixels[64 * 64];
            for (int i = 0; i < w * h; i++) {
                const int c = g_logo.file[at + i];
                if (t != LETTERS) { pixels[i] = bgra(c, c, c); continue; }
                /* the table as the card takes it, after the same in plain numbers: 16 brightnesses, 4 colours of the
                   one kind, 4 of the other */
                const int y = g_logo.file[table + 64 + (c >> 4)];
                const uint32_t a = word(table + 80 + 4 * (c >> 2 & 3)), b = word(table + 96 + 4 * (c & 3));
                pixels[i] = bgra(y + ninth(a, 18) + ninth(b, 18), y + ninth(a, 9) + ninth(b, 9), y + ninth(a, 0) + ninth(b, 0));
            }
            if (os_glide_gpu_texture(g_logo.card, (unsigned)(t * LEVELS + level), (unsigned)w, (unsigned)h, 1, pixels, (size_t)(w * h) * 4)) return 0;
            at += w * h;
            if (w == 1 && h == 1) break;
            w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
        }
    }
    return 1;
}

void logo_card_close(void)
{
    os_glide_gpu_close(g_logo.card);
    g_logo.card = NULL;
    g_logo.drawn = 0;
}

static int card_open(void)
{
    char why[512] = "";
    if (g_logo.card) return 1;
    g_logo.card = os_glide_gpu_open_backend(OS_BACKEND_CPU, WIDE, HIGH, why, sizeof why);
    if (g_logo.card && textures_up()) return 1;
    printf("3dfx logo: it cannot be drawn (%s): no logo\n", why);
    return 0;
}

/* ---- what goes to the card: triangles of one state in a row ---- */

static struct {
    os_glide_state  state;
    os_glide_vertex vertex[3 * 256];
    unsigned        count;
    int             failed;
} g_logo_draw;
#define D g_logo_draw

static void send(void)
{
    if (D.count && os_glide_gpu_draw(g_logo.card, &D.state, D.vertex, D.count, 0)) D.failed = 1;
    D.count = 0;
}
static void triangle(const os_glide_state *s, const os_glide_vertex v[3])
{
    if (D.count + 3 > sizeof D.vertex / sizeof *D.vertex || (D.count && memcmp(&D.state, s, sizeof *s))) send();
    D.state = *s;
    memcpy(D.vertex + D.count, v, 3 * sizeof *v);
    D.count += 3;
}

static float snapped(float v) { return roundf(v * 16.0f) / 16.0f; }      /* (the card's corners: sixteenths of a pixel) */

/* a point of the room in the picture; the library's rows go up from the bottom, ours down from the top */
static os_glide_vertex in_picture(float x, float y, float z)
{
    os_glide_vertex v = { 0 };
    v.oow = v.q = 1.0f / z;
    v.x = snapped(x * v.oow * 480.0f + 320.0f);
    v.y = HIGH - snapped(y * v.oow * 480.0f + 240.0f);
    v.r = v.g = v.b = v.a = 255.0f;
    return v;
}

static const os_glide_state plain_state = { .p = {
    [GS_WIDTH] = WIDE, [GS_HEIGHT] = HIGH, [GS_RIGHT] = WIDE, [GS_BOTTOM] = HIGH,
    [GS_DEPTH_MODE] = 2, [GS_DEPTH_CMP] = 3,
    [GS_COLOR_FUNC] = 1, [GS_ALPHA_SOURCE] = 1,
    [GS_SRC_RGB] = 1, [GS_DST_RGB] = 5, [GS_SRC_ALPHA] = 4,
    [GS_MIN_FILTER] = 1, [GS_MAG_FILTER] = 1, [GS_TEX_FUNC] = 1, [GS_CLAMP_S] = 1, [GS_CLAMP_T] = 1,
}, .f = { 1, 1, 1, 1, 1.0f / 256.0f, 1.0f / 256.0f, [GS_SST1_WRITE] = 1 } };

/* the size of a texture for a face: the one of which a texel is about a pixel */
static int level_of(const os_glide_vertex v[3], int t)
{
    float most = 0;
    const float x1 = v[1].x - v[0].x, y1 = v[1].y - v[0].y, x2 = v[2].x - v[0].x, y2 = v[2].y - v[0].y, area = x1 * y2 - x2 * y1;
    if (area == 0) return 0;
    for (int across = 0; across < 2; across++) {
        float length = 0;
        for (int c = 0; c < 2; c++) {
            const float a = c ? v[0].tow / v[0].q : v[0].sow / v[0].q;
            const float d1 = (c ? v[1].tow / v[1].q : v[1].sow / v[1].q) - a, d2 = (c ? v[2].tow / v[2].q : v[2].sow / v[2].q) - a;
            const float d = (across ? d1 * y2 - d2 * y1 : d2 * x1 - d1 * x2) / area * (float)texture[t].wide / 256.0f;
            length += d * d;
        }
        if (length > most) most = length;
    }
    int level = 0, last = t == ROOM ? 5 : 6;
    while (level < last && most >= 4.0f) { most /= 4.0f; level++; }
    return level;
}

static void with_texture(os_glide_state *s, const os_glide_vertex v[3], int t)
{
    s->p[GS_TEXTURE] = (uint32_t)(t * LEVELS + level_of(v, t) + 1);
    s->p[GS_COLOR_FUNC] = 3; s->p[GS_COLOR_OTHER] = 1;
}

/* Does the card draw it?  (It leaves out a face seen from behind: with rows that go down, one that goes round clockwise is in front.) */
static int faces_us(const os_glide_vertex v[3])
{
    return (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y) < 0;
}

/* A marked edge from a to b of a face whose third corner is c: a strip of one pixel beside it, sideways or up
   and down as the edge stands, in the face's own colours going on, and from full to nothing. */
static void edge(const os_glide_state *face, const os_glide_vertex v[3], int from)
{
    const os_glide_vertex *a = &v[from], *b = &v[(from + 1) % 3], *c = &v[(from + 2) % 3];
    const float dx = b->x - a->x, dy = b->y - a->y, side = dx * (c->y - a->y) - dy * (c->x - a->x);
    if (side == 0) return;
    const int upright = fabsf(dx) <= fabsf(dy);
    /* the side the third corner is not on */
    const float out = upright ? ((dy > 0) == (side > 0) ? 1.0f : -1.0f) : ((dx > 0) == (side > 0) ? -1.0f : 1.0f);
    const float mx = upright ? out : 0, my = upright ? 0 : out;
    /* the face's plane of every value, for a step of one pixel */
    const float x1 = v[1].x - v[0].x, y1 = v[1].y - v[0].y, x2 = v[2].x - v[0].x, y2 = v[2].y - v[0].y, area = x1 * y2 - x2 * y1;
    const float w1 = (mx * y2 - my * x2) / area, w2 = (my * x1 - mx * y1) / area;
    os_glide_vertex step = { 0 };
#define STEP(field) step.field = (v[1].field - v[0].field) * w1 + (v[2].field - v[0].field) * w2
    STEP(oow); STEP(r); STEP(g); STEP(b); STEP(sow); STEP(tow); STEP(q);
#undef STEP
    os_glide_vertex strip[4] = { *a, *b, *a, *b };
    for (int i = 2; i < 4; i++) {
        os_glide_vertex *p = &strip[i];
        p->x += mx; p->y += my; p->a = 0;
        p->oow += step.oow; p->r += step.r; p->g += step.g; p->b += step.b; p->sow += step.sow; p->tow += step.tow; p->q += step.q;
    }
    os_glide_state s = *face;
    s.p[GS_DEPTH_WRITE] = 0;
    triangle(&s, (os_glide_vertex[3]){ strip[0], strip[1], strip[2] });
    triangle(&s, (os_glide_vertex[3]){ strip[1], strip[3], strip[2] });
}

static void turned(const float m[16], const float p[3], float out[3])
{
    for (int k = 0; k < 3; k++) out[k] = p[0] * m[k] + p[1] * m[4 + k] + p[2] * m[8 + k] + m[12 + k];
}
static void matrix(int picture, int object, float m[16])
{
    for (int i = 0; i < 16; i++) m[i] = number(MATRICES + ((picture * MESHES + object) * 16 + i) * 4);
}

/* an object's faces in the library's order; `again`: only the letters, the room's reflection added to them */
static void object(int picture, int which, const os_glide_state *base, int again)
{
    static corner at[MOST_VERTICES];
    static const float colour[5][3] = { { 1, 1, 1 }, { .125f, .125f, .125f }, { 10 / 255.0f, 75 / 255.0f, 120 / 255.0f }, { 1, 1, 1 }, { 248 / 255.0f, 204 / 255.0f, 0 } };
    const float light = -0.57735027f;
    float m[16];
    matrix(picture, which, m);
    for (int i = 0; i < mesh[which].vertices; i++) {
        float p[3], n[3], q[3], r[3];
        for (int k = 0; k < 3; k++) { p[k] = number(mesh[which].vertex + i * VERTEX + 4 * k); n[k] = number(mesh[which].vertex + i * VERTEX + 12 + 4 * k); }
        turned(m, p, q); turned(m, n, r);
        at[i] = (corner){ q[0], q[1], q[2], r[0] - m[12], r[1] - m[13], r[2] - m[14] };
    }
    for (int i = 0; i < mesh[which].faces; i++) {
        const int face = mesh[which].face + i * FACE, material = (int)word(face + 12), edges = (int)word(face + 16);
        if (again && material != TEXTURED) continue;
        const int room = again || material == REFLECTING;
        os_glide_vertex v[3];
        int behind = 0;
        for (int k = 0; k < 3; k++) {
            const uint32_t n = word(face + 4 * k);
            const corner *c = &at[n];
            if (!(c->z > 1.0f)) { behind = 1; break; }
            v[k] = in_picture(c->x, c->y, c->z);
            const float lit = ((c->nx + c->ny + c->nz) * light + 1.0f) * 127.5f;
            v[k].r = lit * colour[material][0]; v[k].g = lit * colour[material][1]; v[k].b = lit * colour[material][2];
            v[k].sow = (room ? c->nx * 128.0f + 128.0f : number(mesh[which].vertex + (int)n * VERTEX + 24)) * v[k].q;
            v[k].tow = (room ? c->ny * 128.0f + 128.0f : number(mesh[which].vertex + (int)n * VERTEX + 28)) * v[k].q;
        }
        if (behind || !faces_us(v)) continue;
        os_glide_state s = *base;
        if (room) { with_texture(&s, v, ROOM); s.p[GS_COLOR_FACTOR] = 8; }
        else if (material == TEXTURED) { with_texture(&s, v, LETTERS); s.p[GS_COLOR_FACTOR] = 1; }
        triangle(&s, v);
        if (again) continue;
        for (int k = 0; k < 3; k++) if (edges & 4 >> k) edge(&s, v, k);
    }
}

/* the logo's shadow: a square of a texture, each corner where the line from the light through it meets the plane */
static void shadow(int picture)
{
    float m[16], ground[16], light[3];
    os_glide_vertex v[4];
    matrix(picture, 1, m); matrix(picture, 0, ground);
    for (int k = 0; k < 3; k++) light[k] = number(IN_CODE(0x10060) + 4 * k);
    light[2] += ground[14];
    const float plane = ground[14] - 26.0f;
    if (!(plane > 1.0f)) return;
    for (int i = 0; i < 4; i++) {
        float p[3], q[3];
        for (int k = 0; k < 3; k++) p[k] = number(IN_CODE(0x10010) + (i * 3 + k) * 4);
        turned(m, p, q);
        const float along = (plane - light[2]) / (q[2] - light[2]);
        if (!isfinite(along)) return;
        v[i] = in_picture((q[0] - light[0]) * along + light[0], (q[1] - light[1]) * along + light[1], plane);
        v[i].sow = number(IN_CODE(0x10040) + i * 8) * v[i].q;
        v[i].tow = number(IN_CODE(0x10040) + i * 8 + 4) * v[i].q;
    }
    os_glide_state s = plain_state;
    s.f[5] = 1.0f / 128.0f;                      /* (twice as wide as high) */
    s.p[GS_COLOR_FACTOR] = 8; s.p[GS_SRC_RGB] = 2; s.p[GS_DST_RGB] = 0;
    s.p[GS_DEPTH_CMP] = 7; s.p[GS_DEPTH_WRITE] = 1;
    static const int corners[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
    for (int t = 0; t < 2; t++) {
        os_glide_vertex one[3];
        for (int k = 0; k < 3; k++) one[k] = v[corners[t][k]];
        if (!faces_us(one)) { const os_glide_vertex swap = one[1]; one[1] = one[2]; one[2] = swap; }      /* (seen from both sides) */
        with_texture(&s, one, SHADOW);
        triangle(&s, one);
    }
}

/* how much black lies over a picture, of 255; -1: none */
static int black_over(int picture)
{
    const int in = (int)(PICTURES * 0.3f), out = (int)(PICTURES * 0.2f);
    if (picture < in) return 255 - (picture + 1) * 255 / in;
    if (picture > PICTURES - out) return 255 - (PICTURES - picture) * 255 / out;
    return -1;
}

static int draw(int picture)
{
    static uint32_t out[WIDE * HIGH];
    if (!card_open()) return 0;
    D.count = 0; D.failed = 0;
    if (os_glide_gpu_clear_depth(g_logo.card, 0xff000000u, 1.0f)) return 0;
    os_glide_state base = plain_state;
    const int black = black_over(picture);
    if (black >= 0) {
        base.p[GS_FOG_MODE] = 3; base.p[GS_FOG_COLOR] = 0xff000000u;
        for (int i = 0; i < 64; i++) base.f[8 + i] = (float)black;
    }
    object(picture, 2, &base, 0);
    object(picture, 0, &base, 0);
    shadow(picture);
    base.p[GS_DEPTH_WRITE] = 1;
    object(picture, 1, &base, 0);
    base.p[GS_SRC_RGB] = base.p[GS_DST_RGB] = 4;
    object(picture, 1, &base, 1);
    send();
    if (D.failed || os_glide_gpu_read(g_logo.card, out, sizeof out)) return 0;
    for (int i = 0; i < WIDE * HIGH; i++) g_logo.picture[i] = os_pixel565(os_pack565(out[i]));
    g_logo.drawn = picture;
    return 1;
}

/* ---- the part (engine/flow.h) ---- */

static os_step_next over(void)
{
    let_go();
    return OS_STEP_OVER;
}

static os_step_next step(void *state, int *code)
{
    os_event event;
    (void)state;
    *code = 0;
    while (host_poll(&event)) if (event.type == OS_EVENT_QUIT) { os_next_done(); return over(); }
    if (!g_logo_time.begun) { g_logo_time.begun = 1; g_logo_time.from = host_ms(); }
    /* (to the nearest: at 30 pictures a second the clock's 33 ms are one picture, not none) */
    const uint64_t due = 1 + ((host_ms() - g_logo_time.from) * A_SECOND + 500) / 1000;
    if (due >= PICTURES) return over();
    if (g_logo.drawn != (int)due && !draw((int)due)) return over();
    host_picture_put(g_logo.picture, WIDE, HIGH, show_palette());
    return OS_STEP_PICTURE;
}

/*
 * To be asked by a game's first screen: 1, the logo is the part in hand, and that screen the next.  0:
 * no logo.  The mark OS_LOGO_DONE is the flow's: it says that a part begins after the logo, or
 * that there was none, so that a state's part is begun again as it was.
 */
int logo_part(void)
{
    if (!os_renderer() || getenv("OS_LOGO_DONE")) return 0;
    setenv("OS_LOGO_DONE", "1", 1);
    os_next(1, NULL, NULL);
    if (!logo_3dfx() || !file_take()) return 1;
    g_logo.picture = malloc((size_t)WIDE * HIGH * sizeof *g_logo.picture);
    g_logo_time.begun = 0; g_logo_time.from = 0;
    if (!g_logo.picture || !host_window() || !host_picture(WIDE, HIGH)) { let_go(); return 1; }
    os_flow_steps(step, NULL);
    return 1;
}

void logo_state_list(os_state *io)
{
    os_state_var(io, g_logo_time);
}
