/*
 * backdrop.c - the backdrop behind the track.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "common/backdrop.h"
#include "common/glide/render_3dfx.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/view.h"
#include "screamerrally/sr_draw_backdrop.h"

int      g_ground_colour = -1;   /* TRACK_DATA `color`: the palette index the game
                                           fills the screen below the backdrop with (0x1337d) */

/* ------------------------------------------------------------------ sky */

/* The backdrop is MAPn.BCK in the track's own container: a PCX picture, 512 x
   256, with a palette of its own at its end.  (Until 2026-10-12 the port read
   a copy made by a tool, build/sky/MAPn.sky, that nobody but this machine
   had: no sky anywhere else.) */
int sky_load(sky *s, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)(n > 0 ? n : 1));
    if (n <= 0 || n > (16 << 20) || !d || fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return -1; }
    if (os_highcolor() && n == 512 * 256 * 2) {
        fclose(f); s->w = 512; s->h = 256; s->pix = d; s->highcolor = 1; return 0;
    }
    if (n < 128 + 769 || d[0] != 0x0a) { free(d); fclose(f); return -1; }
    s->highcolor = 0;
    fclose(f);
    const int w = (d[8] | d[9] << 8) - (d[4] | d[5] << 8) + 1, h = (d[10] | d[11] << 8) - (d[6] | d[7] << 8) + 1;
    const int bpl = d[66] | d[67] << 8;
    if (w < 1 || h < 1 || w > 4096 || h > 4096) { free(d); return -1; }
    /* (its own palette at the end is the track's, but for a few colours of two tracks -- Screamer's
       sixth, Screamer 2's third -- where the game's single palette, the track's, is what the
       original showed: the picture's numbers are taken, and shown through the track's palette) */
    s->w = w;
    s->h = h;
    s->pix = malloc((size_t)w * h);
    memset(s->pix, 0, (size_t)w * h);
    long p = 128;
    for (int y = 0; y < h; y++) {
        int x = 0;
        while (x < bpl && p < n - 769) {
            int c = d[p++], run = 1;
            if ((c & 0xc0) == 0xc0) { run = c & 0x3f; c = d[p++]; }
            for (; run > 0 && x < bpl; run--, x++)
                if (x < w) s->pix[(size_t)y * w + x] = (uint8_t)c;
        }
    }
    free(d);
    return 0;
}

/* the backdrop as whole pixels, made once (and by the main thread: sky_paint
   may be another thread's work, and the port's memory is the main thread's) */
static const uint8_t *g_sky_packed;
void sky_ready(const sky *s)
{
    g_sky_packed = s->pix;                           /* (the numbers as they are: nothing to make any more) */
}

void sky_paint(const float yaw, const float pitch, const float roll,
                      const sky *s, float focal_x, float focal_y)
{
    (void)focal_x;
    if (getenv("OS_SKYMARK")) {                 /* a test: no backdrop but magenta, to find holes in the scene */
        os_pixels_fill(fb, pal_near(0xff00ff), (size_t)FB_W * FB_H);
        return;
    }
    /* Screamer 2 has the same backdrop service as Rally in all four programs: the instructions of
     * STARTL, STARTH, START65L and S2_3DFX 0x7cc48 differ from Rally's in addresses alone. A wide
     * picture (g_yd 2) has no original and keeps the port's own way below. */
    if (os_game() == 2 && g_rally_race_projection != RALLY_PROJECT_GLIDE && s->w == 512 && s->h == 256 && s->pix && g_yd == 1) {
        const int heading = (int)lrintf((yaw + 1.57079637f) * (1024.f / (float)M_PI));
        const int angle = (int)lrintf(pitch * (1024.f / (float)M_PI));
        if (os_renderer() && g_3dfx_rows && !g_mirror_pass && s->highcolor) {
            /* its 400 logical rows are 480 on the screen */
            const int rows = (int)((float)g_vh / video_y_scale() + 0.5f);
            g_rally_backdrop_view = sr_glide_backdrop_view(heading, angle, (int)(rows * EYE_LINE), rows, 0, 1);
            g_rally_backdrop_pixels = s->pix;
            g_rally_backdrop_pending = 1;
            os_pixels_fill(fb, os_pixel565(0), (size_t)FB_W * FB_H);
            return;
        }
        const os_pixel ground = g_ground_colour >= 0 ? (os_pixel)g_ground_colour : pal_near(COL_GROUND);
        sr_software_backdrop(fb, FB_W, g_vh, (int)g_cy, s->pix, s->highcolor, heading, angle, ground);
        return;
    }
    if(g_rally_race_projection==RALLY_PROJECT_GLIDE && (!s->pix || (s->w==512 && s->h==256 && s->highcolor))){
        int heading=(int)lrintf((yaw+1.57079637f)*(1024.f/(float)M_PI));
        int angle=(int)lrintf(pitch*(1024.f/(float)M_PI));
        int rows=g_mirror_pass?70:g_rally_backdrop_rows;
        int centre=g_mirror_pass?45:g_rally_projection_centre;
        g_rally_backdrop_view=sr_glide_backdrop_view(heading,angle,centre,rows,g_mirror_pass,s->pix!=NULL);
        g_rally_backdrop_pixels=s->pix;
        g_rally_backdrop_pending=1;
        os_pixels_fill(fb,os_pixel565(0),(size_t)FB_W*FB_H);
        return;
    }
    if (!s->pix) {
        /* no backdrop (Screamer 2: indoors, or the condition without one): the clear colour */
        const os_pixel clear = (os_game() == 2 || os_game() == OS_GAME_RALLY) && g_ground_colour >= 0 ? (os_pixel)g_ground_colour : pal_near(COL_SKY_FALLBACK);
        os_pixels_fill(fb, clear, (size_t)FB_W * FB_H);
        return;
    }
    if((g_rally_race_projection==RALLY_PROJECT_SOFTWARE || g_rally_race_projection==RALLY_PROJECT_SOFTWARE_MIRROR) && s->w==512 && s->h==256){
        const int heading=(int)lrintf((yaw+1.57079637f)*(1024.f/(float)M_PI));
        const int angle=(int)lrintf(pitch*(1024.f/(float)M_PI));
        const os_pixel ground=g_ground_colour>=0?(os_pixel)g_ground_colour:pal_near(COL_GROUND);
        /* In Battle the projection includes the scanline at the lower limit.
         * The BCK service uses the limit itself. Its final ground fill also
         * covers that scanline before the split-screen divider is drawn. */
        const int rows=g_vh<g_rally_backdrop_rows?g_vh:g_rally_backdrop_rows;
        sr_software_backdrop(fb,FB_W,rows,(int)g_cy,s->pix,s->highcolor,heading,angle,ground);
        os_pixels_fill(fb+(size_t)rows*FB_W,ground,(size_t)(g_vh-rows)*FB_W);
        return;
    }
    float cr = cosf(roll), sr = sinf(roll);
    float heading = (yaw + 1.5707964f) * (1024.0f / (float)M_PI);
    float off = (2047.0f - heading) * 0.5f;
    off -= floorf(off / (float)s->w) * (float)s->w;
    /* the backdrop is the same picture in both sets: doubled in high, and
       in a wide picture doubled across only -- so it is worked out in the
       backdrop's own pixels, sx screen columns and sy screen rows to one */
    const float sx = (float)g_s, sy = (float)SY * video_y_scale();
    const float top = g_cy / sy + (22.0f - (float)s->h) + focal_y / sy * sinf(pitch);

    sky_ready(s);
    const uint8_t *const packed = g_sky_packed;
    /*
     * Where a pixel would be with the camera upright -- the backdrop's column
     * and row -- is a straight-line function of the screen's x and y: it is
     * worked out at the start of each row and stepped along it in whole
     * numbers (16 bits of fraction).  (It was floating point, two floors and
     * a remainder for every pixel: fifteen milliseconds a picture on a
     * small ARM.)
     */
    const os_pixel ground = g_ground_colour >= 0 ? (os_pixel)g_ground_colour : pal_near(COL_GROUND);
    const int w = s->w, h = s->h, pow2 = (w & (w - 1)) == 0;
    const int du = (int)(cr / sx * 65536.0f), dv = (int)(-sr / sx * 65536.0f);
    for (int y = 0; y < g_vh; y++) {
        os_pixel *row = fb + (size_t)y * FB_W;
        const float ax = -FB_W * 0.5f / sx, ay = (g_cy - (float)y) / sy;
        const float ux = ax * cr - ay * sr, uy = ax * sr + ay * cr;
        float fu = off + FB_W * 0.5f / sx + ux;
        fu -= floorf(fu / (float)w) * (float)w;                 /* (a whole number of times round) */
        int ui = (int)(fu * 65536.0f), vi = (int)floorf((g_cy / sy - uy - top) * 65536.0f);
        if (dv == 0) {
            /* upright: the whole row is one row of the backdrop, or ground */
            const int v = vi >> 16;
            if (v >= h) { for (int x = 0; x < FB_W; x++) row[x] = ground; continue; }
            const uint8_t *src = packed + (size_t)(v < 0 ? 0 : v) * w * (s->highcolor ? 2 : 1);
            if (pow2) for (int x = 0; x < FB_W; x++, ui += du) row[x] = s->highcolor ? os_pixel565(os_read16(src + 2 * ((ui >> 16) & (w - 1)))) : src[(ui >> 16) & (w - 1)];
            else for (int x = 0; x < FB_W; x++, ui += du) { int px = (ui >> 16) % w; if (px < 0) px += w; row[x] = s->highcolor ? os_pixel565(os_read16(src + 2 * px)) : src[px]; }
            continue;
        }
        for (int x = 0; x < FB_W; x++, ui += du, vi += dv) {
            int v = vi >> 16;
            if (v >= h) { row[x] = ground; continue; }
            if (v < 0) v = 0;
            int px = ui >> 16;
            if (pow2) px &= w - 1; else { px %= w; if (px < 0) px += w; }
            row[x] = s->highcolor ? os_pixel565(os_read16(packed + 2 * ((size_t)v * w + px))) : packed[(size_t)v * w + px];
        }
    }
}
