/*
 * picture.c - the picture: its size, its memory, its palette.  Where flat things are put, the
 * fades as it is shown, and writing it to a file.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/host.h"
#include "host/port.h"
#include "common/picture.h"
#include "engine/state.h"
#include "common/raster.h"

int FB_W = 320, FB_H = 200;
int g_s = 1;                /* 1 low, 2 high */
/*
 * A WIDE PICTURE (640x200 and 640x240, sizes of the archived MiSTer host,
 * which no host sets any more: the test switch OS_WIDE went on 25 December
 * 2026 with the sizes the originals lack, and g_yd is always 1): twice the
 * columns, the same rows.  The artwork is the game's
 * high set (g_s = 2, as for 640x400) and everything flat is still worked
 * out in that set's own pixels; g_yd = 2 says that the screen has only every
 * second ROW of it, and the few routines that put a pixel down (hud_put,
 * dash_line, pkc_draw, pic_put, the darkenings) leave the odd rows out.  No
 * picture is stretched or squeezed by anything but that.  The 3D view has
 * the lens of the high set across and of the low set down.
 */
int g_yd = 1;
/*
 * A TALLER PICTURE (320x240, a size of the archived MiSTer host, which no
 * host sets any more: the test switch OS_TALL went with OS_WIDE, and g_tall
 * is always 0).
 * The game's artwork is all made for 200 rows and none of it is stretched:
 * g_tall is the extra rows (0 or 40) and g_oy how far down the flat thing
 * being drawn is put -- the middle for whole-screen pictures and menus (the
 * default), LAY_TOP / LAY_BOT for what belongs at an edge of the race's
 * screen: as far in from it as g_hud_top / g_hud_bot say (10 rows),
 * a television's edge being what it is.
 * The 3D view has all the rows.  The picture's memory is always 40 rows more
 * than it needs, so that the height can change while the program runs.
 */
int g_tall, g_oy;
/* The DOS 3Dfx race mode has square pixels, 640x480. Its flat assets remain
 * 640x400: keep their size and pin HUD elements to the corresponding edge. */
int g_3dfx_rows;
/* Set while the race screens of the original 3Dfx programs are drawn (Rally and
 * Screamer 2). Their services present directly into 480 rows, with separate
 * placement rules for glyphs and sprites. */
int g_rally_glide_hud, g_rally_race_text;
int g_mirror_pass;
float video_y_scale(void) { return 1.0f + (float)g_3dfx_rows / (float)ART_H; }
int g_hud_top = 10, g_hud_bot = 10;      /* (the HUD margins: tall_follow) */
int g_clip[4] = { 0, 320, 0, 200 };     /* where flat things may be drawn: x0, x1, y0, y1, in pixels */

os_pixel *fb;          /* colour: the palette's number (see show_palette) */
float    *zb;          /* 1/depth per pixel; bigger is nearer           */
int16_t  *idb;         /* which scene object owns the pixel, -1 = none  */
uint32_t g_pal[256];   /* MAPn.COL, scaled to 8 bits */
/*
 * THE PICTURE IS EIGHT BITS A PIXEL (2026-10-16: the 32-bit picture and its
 * pixels' palette numbers beside it moved twice the memory, and on a small ARM the memory, which
 * the two processors share, was what a picture's time went to).  fb holds palette numbers, as the
 * game's own screen did, and is shown through a palette: g_pal, or g_show_src where a picture
 * is shown through another (Screamer 2's menu: g_s2m_hw).  The game's fades of the whole
 * picture -- to black, to a colour -- are the palette's as it is shown (show_palette), as they
 * were the hardware palette's; they are asked for again before each picture (show_picture
 * puts them back).  A colour no palette has (black for a letterbox, a test's magenta) is the
 * palette's nearest (pal_near).
 */
const uint32_t *g_show_src = g_pal;

/*
 * WHAT OF THE PICTURE IS A GAME'S STATE.  A part draws its whole picture anew for each one it
 * shows, and then the picture shown is nothing the next one comes from: fb goes into a state
 * as zeros, and a frontend that keeps a state a picture (rewind) keeps nothing of it.  A part
 * that shows its last picture again, or draws on over it -- the loading picture that stands a
 * second, the half second in which a race's last picture goes dark -- says so before that
 * picture is shown: picture_stands(), which holds until the part ends (the restore between two
 * parts puts it back).  From then on fb is in the state.
 * The check that nobody forgot to say so: with OS_PICTURE_FORGET=1 a picture that does not
 * stand is spoilt as soon as it was shown, and a part that reads it shows other pictures than
 * without the switch.  tools/state_check.py runs every case so, with the normal tests.
 */
static int g_stands;
void picture_stands(void) { g_stands = 1; }
float    g_show_fade = 1.0f;                /* to black: 1 = none */
uint32_t g_show_to;                         /* towards this colour ... */
float    g_show_to_k;                       /* ... so much of the way: 0 = none */

uint8_t pal_near(uint32_t rgb)
{
    static uint32_t seen[64], sum_was = 1;
    static uint8_t gives[64];
    static unsigned char ok[64];
    uint32_t sum = 0;
    for (int i = 0; i < 256; i++) sum = sum * 31u + g_pal[i];
    if (sum != sum_was) { sum_was = sum; memset(ok, 0, sizeof ok); }
    rgb &= 0xffffffu;
    const unsigned h = (rgb * 2654435761u) >> 26;
    if (ok[h] && seen[h] == rgb) return gives[h];
    const int r = (int)(rgb >> 16 & 255), g = (int)(rgb >> 8 & 255), b = (int)(rgb & 255);
    long best = INT32_MAX; int at = 0;
    for (int i = 0; i < 256; i++) {
        const long dr = (long)(g_pal[i] >> 16 & 255) - r, dg = (long)(g_pal[i] >> 8 & 255) - g, db = (long)(g_pal[i] & 255) - b;
        const long d = dr * dr + dg * dg + db * db;
        if (d < best) { best = d; at = i; }
    }
    seen[h] = rgb; gives[h] = (uint8_t)at; ok[h] = 1;
    return (uint8_t)at;
}

/* for each palette number, the number of the colour nearest to `share` of it (the game's
   darkenings: 0x25870's table, 0.75); made again when the palette changes */
const uint8_t *pal_darker(float share)
{
    static uint8_t t[256];
    static uint32_t sum_was = 1;
    static float share_was = -1.0f;
    uint32_t sum = 0;
    for (int i = 0; i < 256; i++) sum = sum * 31u + g_pal[i];
    if (sum == sum_was && share == share_was) return t;
    sum_was = sum; share_was = share;
    for (int i = 0; i < 256; i++) {
        const int r = (int)((float)(g_pal[i] >> 16 & 255) * share), g = (int)((float)(g_pal[i] >> 8 & 255) * share),
                  b = (int)((float)(g_pal[i] & 255) * share);
        long best = INT32_MAX; int at = 0;
        for (int q = 0; q < 256; q++) {
            const long dr = (long)(g_pal[q] >> 16 & 255) - r, dg = (long)(g_pal[q] >> 8 & 255) - g, db = (long)(g_pal[q] & 255) - b;
            const long d = dr * dr + dg * dg + db * db;
            if (d < best) { best = d; at = q; }
        }
        t[i] = (uint8_t)at;
    }
    return t;
}

static uint32_t show_color(uint32_t c)
{
    if (g_show_to_k > 0.0f) {
        float k = g_show_to_k;
        c = 0xff000000u | (uint32_t)((c >> 16 & 255) + ((float)(g_show_to >> 16 & 255) - (c >> 16 & 255)) * k) << 16
          | (uint32_t)((c >> 8 & 255) + ((float)(g_show_to >> 8 & 255) - (c >> 8 & 255)) * k) << 8
          | (uint32_t)((c & 255) + ((float)(g_show_to & 255) - (c & 255)) * k);
    }
    if (g_show_fade < 1.0f)
        c = 0xff000000u | (uint32_t)((c >> 16 & 255) * g_show_fade) << 16
          | (uint32_t)((c >> 8 & 255) * g_show_fade) << 8 | (uint32_t)((c & 255) * g_show_fade);
    return c;
}
uint32_t show_pixel(os_pixel p, const uint32_t *pal)
{ return p & OS_RGB565 ? show_color(os_rgb565((uint16_t)p)) : pal[p & 255]; }

/* the palette the picture is shown through now: g_show_src with the fades asked for (the same
   sums the 32-bit picture's pixels had) */
const uint32_t *show_palette(void)
{
    static uint32_t out[256];
    for (int i = 0; i < 256; i++) {
        uint32_t c = g_show_src[i] | 0xff000000u;
        if (g_show_to_k > 0.0f) {
            const float k = g_show_to_k, r = (float)(g_show_to >> 16 & 255), g = (float)(g_show_to >> 8 & 255), b = (float)(g_show_to & 255);
            c = 0xff000000u | (uint32_t)((float)(c >> 16 & 255) + (r - (float)(c >> 16 & 255)) * k) << 16
              | (uint32_t)((float)(c >> 8 & 255) + (g - (float)(c >> 8 & 255)) * k) << 8 | (uint32_t)((float)(c & 255) + (b - (float)(c & 255)) * k);
        }
        if (g_show_fade < 1.0f)
            c = 0xff000000u | (uint32_t)((float)(c >> 16 & 255) * g_show_fade) << 16
              | (uint32_t)((float)(c >> 8 & 255) * g_show_fade) << 8 | (uint32_t)((float)(c & 255) * g_show_fade);
        out[i] = c;
    }
    return out;
}

/* the picture (`rows` of fb's width from `pixels`) to the host, through the palette as shown
   (show_palette); the fades asked for are put back after it.  The host shows it (host_show) */
void show_pixels(const os_pixel *pixels, int rows)
{
    host_picture_put(pixels, FB_W, rows, show_palette());
    g_show_fade = 1.0f; g_show_to_k = 0.0f;
    if (!g_stands && pixels == fb && host_switch("OS_PICTURE_FORGET"))      /* a check (tools/state_check.py) */
        for (int i = 0; i < FB_W * FB_H; i++) fb[i] = 0x5a;
}

/* the picture swapped left to right, top to bottom */
void picture_turn(int mirrored, int upside_down)
{
    if (mirrored)
        for (int y = 0; y < FB_H; y++)
            for (int x = 0; x < FB_W / 2; x++) {
                os_pixel t = fb[y * FB_W + x];
                fb[y * FB_W + x] = fb[y * FB_W + FB_W - 1 - x]; fb[y * FB_W + FB_W - 1 - x] = t;
            }
    if (upside_down)
        for (int y = 0; y < FB_H / 2; y++)
            for (int x = 0; x < FB_W; x++) {
                os_pixel t = fb[y * FB_W + x];
                fb[y * FB_W + x] = fb[(FB_H - 1 - y) * FB_W + x]; fb[(FB_H - 1 - y) * FB_W + x] = t;
            }
}

/* a whole-screen picture (200 rows) put in the middle of the screen */
void pic_put(const uint8_t *pic, int scene)
{
    const int top = g_tall / 2 * FB_W, rows = FB_H - g_tall, n = FB_W * rows;
    const uint8_t black = pal_near(0);
    for (int i = 0; i < top; i++) fb[i] = fb[top + n + i] = black;
    if (scene) for (int i = 0; i < FB_W * FB_H; i++) { zb[i] = 0.0f; idb[i] = -1; }
    for (int y = 0; y < rows; y++) {                 /* (g_yd: every second row of the picture in a wide one) */
        const uint8_t *from = pic + (size_t)(y * g_yd) * ART_W;
        for (int x = 0; x < FB_W; ++x) fb[top + y * FB_W + x] = from[x];
    }
}

uint32_t mix(uint32_t a, uint32_t b, float t)
{
    if (t <= 0) return a;
    if (t > 1) t = 1;
    int ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    int br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    return 0xFF000000u | ((uint32_t)(ar + (br - ar) * t) << 16)
                       | ((uint32_t)(ag + (bg - ag) * t) << 8)
                       |  (uint32_t)(ab + (bb - ab) * t);
}

os_pixel high_fade(uint16_t c, const uint8_t *fade)
{
    if (!fade) return os_pixel565(c);
    /* START65L e5a13..e5a23: local HIC colour -> 64K quantizer ->
     * global depth palette, 512 bytes per row. The first 64K of DPT is
     * the quantizer; the remaining 128K is 256 RGB565 palettes. */
    size_t row = (size_t)(fade - g_dpt) / 256;
    return os_pixel565(os_read16(g_dpt + 65536 + row * 512 + g_dpt[c] * 2));
}
uint32_t g_high565_to[80];
float g_high565_amount[80];
os_pixel high_blend565(os_pixel under, unsigned index, const uint16_t palette[256])
{
    /* START65L ed7d4..ed83c: 0 is transparent, 0..79 select 16-level
     * channel tables, 80..255 are literal HIC colours. Families: shadow,
     * smoke, dust, brighten, white. These are NOT the indexed SMG rows. */
    if (!index) return under;
    if (index >= 80) return os_pixel565(palette[index]);
    uint16_t c = os_pack565(os_pixel_rgb(under, g_pal));
    if (index >= 48 && index < 64) return os_pixel565(os_brighten565(c, index & 15));
    return os_pixel565(os_mix565(c, os_pack565(g_high565_to[index]), index & 15));
}

/* `rows` of fb's width from `pixels`, through the palette as shown */
void write_ppm_of(const char *path, const os_pixel *pixels, int rows)
{
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", FB_W, rows);
    const uint32_t *const pal = show_palette();
    for (int i = 0; i < FB_W * rows; i++) {
        uint32_t c = show_pixel(pixels[i], pal);
        unsigned char rgb[3] = { (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

/*
 * THE PICTURE'S STATE (engine/state.h): the picture as it stands -- a still one is shown again
 * for many pictures (a loading screen, a menu going dark) --, its palette and the fades asked
 * for.  Not the depths and the owners beside it: they are made again with every picture.
 */
void picture_state_list(os_state *io)
{
    if (os_renderer()) { os_state_var(io, FB_H); os_state_var(io, g_oy); }     /* (400 rows, or the 480 of a 3Dfx page: Rally's menu goes from the ones to the others) */
    /* (the room of the largest picture always: a state's size is asked before the first part has
       chosen the picture's, and must not change after) */
    const size_t pixels = fb ? (size_t)(FB_W * FB_H) : 0, most = (size_t)FB_MAXW * FB_MAXH;
    os_state_var(io, g_stands);
    os_state_planes(io, g_stands ? fb : NULL, pixels, sizeof *fb);
    if (os_state_reading(io) && !g_stands && fb) memset(fb, 0, pixels * sizeof *fb);
    os_state_pass(io, NULL, (most - pixels) * sizeof *fb);
    os_state_var(io, g_pal);
    os_state_var(io, g_show_fade);
    os_state_var(io, g_show_to);
    os_state_var(io, g_show_to_k);
    os_state_var(io, g_clip);
    os_state_var(io, g_hud_top);
    os_state_var(io, g_hud_bot);
    os_state_var(io, g_mirror_pass);
}
