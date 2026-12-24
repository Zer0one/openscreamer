/*
 * art.c - flat pictures from the games' files.  PCX and the run-length PKC.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/picture.h"

int pkc_load(const char *file, int32_t *out)
{
    for (int i = 0; i < ART_W * ART_H; i++) out[i] = -1;
    file = res_name(file);
    FILE *f = fopen(file, "rb");
    if (!f) { fprintf(stderr, "note: no picture at %s\n", file); return 0; }
    uint8_t palette[512];
    const int high = os_highcolor();
    if (high) {
        uint8_t length[4];
        if (fread(palette, 1, 512, f) != 512 || fread(length, 1, 4, f) != 4) { fclose(f); return 0; }
    }
    long at = 0;
    int32_t n;
    while (at < ART_W * ART_H && fread(&n, 4, 1, f) == 1) {
        if (n < 0) { at += -(long)n; continue; }
        for (int k = 0; k < n; k++) {
            int ch = fgetc(f);
            if (ch == EOF) break;
            if (at < ART_W * ART_H) out[at] = high ? (int32_t)os_pixel565(os_read16(palette + 2 * ch)) : ch;
            at++;
        }
    }
    fclose(f);
    return 1;
}

int g_pkc_loads;                 /* goes up whenever the pictures are read again: what pkc_draw remembers is stale */

void pkc_draw(const int32_t *pic)
{
    /* where a picture has pixels at all is found once (most of it is
       see-through): runs of them, a row at a time, with where on the screen
       each goes -- in a wide picture only the even rows have a place */
    static struct { const int32_t *pic; int n, loads; int *run; } known[6];
    int k = 0;
    os_pixel *const to = fb + g_oy * FB_W;                  /* (a picture is 200 rows of the layout: see g_tall) */
    while (k < 6 && known[k].pic && known[k].pic != pic) k++;
    if (k == 6) k = 0;
    if (known[k].pic != pic || known[k].loads != g_pkc_loads) {
        int n = 0;
        for (int pass = 0; pass < 2; pass++) {
            n = 0;
            for (int y = 0; y < ART_H; y++)
                for (int x = 0; x < ART_W; x++) {
                    /* (WIDE: an odd row only where the even row over it is open: see hud_text) */
#define PKC_SHOWS(xx) (pic[y * ART_W + (xx)] >= 0 && !(g_yd == 2 && (y & 1) && pic[(y - 1) * ART_W + (xx)] >= 0))
                    if (!PKC_SHOWS(x)) continue;
                    int x1 = x;
                    while (x1 < ART_W && PKC_SHOWS(x1)) x1++;
                    if (pass) { known[k].run[3 * n] = y * ART_W + x; known[k].run[3 * n + 1] = y / g_yd * FB_W + x; known[k].run[3 * n + 2] = x1 - x; }
                    n++;
                    x = x1;
                }
            if (!pass) known[k].run = malloc(sizeof(int) * 3 * (size_t)(n + 1));
        }
        known[k].n = n; known[k].pic = pic; known[k].loads = g_pkc_loads;
    }
    for (int r = 0; r < known[k].n; r++) {
        const int32_t *from = pic + known[k].run[3 * r];
        os_pixel *at = to + known[k].run[3 * r + 1];
        const int len = known[k].run[3 * r + 2];
        for (int i = 0; i < len; i++) at[i] = (os_pixel)from[i];
    }
}

/* ------------------------------------------------------------------ menu */

/*
 * TRACK AND CAR SELECTION -- a first piece of the menus.
 *
 * The original's menu is one 3D scene (0x27eb4 is its loop, 0x27f9c a frame,
 * 0x28080 the keys, 0x29530 a camera that flies from screen to screen, and
 * the screens' 2D parts are drawn by 0x2df38 / 0x2e08c / 0x2e384).  What is
 * from the game here:
 *   - the backgrounds MENU2L.PCX (cars) and MENU3L.PCX (tracks) of GRAF.DAT,
 *     and their palettes;
 *   - MENUL.FNT / MENUL.SPR: four fonts; sprites 0-3 the arrows, 4-8 and 9-13
 *     the five-step GRIP and ACCELERATION bars;
 *   - the texts: MENU.TXT, CARDAT.TXT (name, gearbox, top speed in km/h,
 *     grip step, acceleration step), TRACKDAT.TXT;
 *   - the car screen's layout (0x2e08c): title at y 2 in font 3; the name
 *     centred at 3 x its height in font 0; the gearbox at 200 - 5 x height;
 *     three lines starting at 210 - 5 x (font 1's height): MAX SPEED and the
 *     number, GRIP and its bar, ACCELERATION and its bar, the labels' column
 *     as wide as the longest label written in 'A's; arrows at (8, 100) and
 *     (238, 100), missing at the ends of the list;
 *   - the track screen's (0x2e384): title, the name at 200 - 2 x height in
 *     font 2, the arrows;
 *   - the models: AAUTOnn.3DX and AMAPn.3DX with MENU.MLB.
 * The 3D scene these are drawn over -- the cubes of the pages, the rows of
 * cars and tracks, the camera -- is ms_* further down (0x29530, 0x2af30...).
 */
int pcx_load(const char *file, uint8_t *pix, uint32_t pal[256])
{
    FILE *f = fopen(res_name(file), "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n);
    if (n < 128 + 769 || fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return 0; }
    fclose(f);
    int w = (d[8] | d[9] << 8) - (d[4] | d[5] << 8) + 1, h = (d[10] | d[11] << 8) - (d[6] | d[7] << 8) + 1;
    int bpl = d[66] | d[67] << 8;
    long p = 128;
    for (int y = 0; y < h && y < ART_H; y++) {
        int x = 0;
        while (x < bpl && p < n - 769) {
            int c = d[p++], run = 1;
            if ((c & 0xc0) == 0xc0) { run = c & 0x3f; c = d[p++]; }
            while (run-- > 0 && x < bpl) { if (x < ART_W && x < w) pix[y * ART_W + x] = (uint8_t)c; x++; }
        }
    }
    const uint8_t *q = d + n - 768;
    for (int i = 0; i < 256; i++)
        pal[i] = 0xFF000000u | ((uint32_t)q[3 * i] << 16) | ((uint32_t)q[3 * i + 1] << 8) | q[3 * i + 2];
    free(d);
    return 1;
}
