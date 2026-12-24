/*
 * text.c - fonts and sprites.  Loading them, in 256 colours and in 65K, and drawing text and
 * sprites with them.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/materials.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamerrally/sr_hud_instruments.h"

hud_font g_font[FONTS_MAX];
int      g_nfont;
static uint8_t *g_font_px;
static uint16_t g_font_palette[256];
static uint16_t *g_sprite_palettes;
static int *g_sprite_palette_index;
static int g_sprite_palette_count, g_hud_highcolor;
hud_sprite *g_spr;
int         g_nspr;
static uint8_t    *g_spr_px;
int32_t     g_implet[FB_MAXW * FB_MAXH], g_impres[FB_MAXW * FB_MAXH], g_cdfront[FB_MAXW * FB_MAXH];
int         g_have_cdfront;
int         g_have_implet, g_have_impres;
char g_text[GAME_TEXTS][32];
const char *g_fnt_file = "build/dec/GAME/GAMEL.FNT";
const char *g_spr_file = "build/dec/GAME/GAMEL.SPR";

void hud_load_format(int highcolor)
{
    g_pkc_loads++;
    g_nfont = g_nspr = 0;
    g_hud_highcolor = highcolor;
    char font_path[600], sprite_path[600];
    snprintf(font_path, sizeof font_path, "%s", res_name(g_fnt_file));
    snprintf(sprite_path, sizeof sprite_path, "%s", res_name(g_spr_file));
    if (g_hud_highcolor) {
        char *a = strchr(font_path + 10, '/'), *b = strchr(sprite_path + 10, '/');
        if (a && a[-1] == '1') a[-1] = '2';
        if (b && b[-1] == '1') b[-1] = '2';
    }
    FILE *f = fopen(font_path, "rb");
    if (f) {
        int n = fgetc(f) + 1;
        if (os_game() != 1) n--;                        /* (Screamer 2's first byte is the number itself: nine) */
        if (n > 0 && n <= FONTS_MAX) {
            for (int i = 0; i < n; i++) {
                int32_t h[3];
                if (fread(h, 4, 3, f) != 3) { n = 0; break; }
                /* The fourth field supplies the fixed glyph cell. A 16-byte name follows. */
                if (os_game() != 1) {
                    uint8_t more[20];
                    if (fread(more, 1, sizeof more, f) != sizeof more) { n = 0; break; }
                    int width=rd32(more);
                    g_font[i].fixed_width=width>=2?width-2:0;
                }
                g_font[i].rows = h[0]; g_font[i].height = h[0] / g_s; g_font[i].first = h[1]; g_font[i].count = h[2];
            }
            for (int i = 0; i < n; i++) {
                hud_font *ft = &g_font[i];
                ft->glyph = malloc(sizeof *ft->glyph * (size_t)ft->count);
                if (fread(ft->glyph, 8, (size_t)ft->count, f) != (size_t)ft->count) { n = 0; break; }
                ft->widest = 1;                         /* as 0x250d0 starts it */
                for (int k = 0; k < ft->count; k++)
                    if (ft->glyph[k][0] > ft->widest) ft->widest = ft->glyph[k][0];
            }
            int32_t size = 0;
            if (n && fread(&size, 4, 1, f) == 1 && size > 0) {
                if (g_hud_highcolor) {
                    uint8_t raw[512];
                    if (fread(raw, 1, 512, f) != 512) { fclose(f); return; }
                    for (int i = 0; i < 256; ++i) g_font_palette[i] = os_read16(raw + i * 2);
                }
                g_font_px = malloc((size_t)size);
                if (fread(g_font_px, 1, (size_t)size, f) == (size_t)size) g_nfont = n;
            }
        }
        fclose(f);
    }
    f = fopen(sprite_path, "rb");
    if (f) {
        int32_t count = 0, bytes = 0, palettes = 0;
        if (fread(&count, 4, 1, f) == 1 && (!g_hud_highcolor || fread(&palettes, 4, 1, f) == 1) &&
            fread(&bytes, 4, 1, f) == 1 && count > 0 && count < 1024 && bytes > 0 && bytes < (16 << 20) &&
            palettes >= 0 && palettes <= 1024) {
            g_spr = malloc(sizeof *g_spr * (size_t)count);
            g_spr_px = malloc((size_t)bytes);
            g_sprite_palette_index = calloc((size_t)count, sizeof(int));
            int ok = g_spr && g_spr_px && g_sprite_palette_index;
            for (int i = 0; ok && i < count; ++i) {
                ok = fread(g_spr + i, 20, 1, f) == 1;
                if (g_hud_highcolor) ok = ok && fread(g_sprite_palette_index + i, 4, 1, f) == 1;
                const hud_sprite *sp = &g_spr[i];
                if (sp->w < 0 || sp->h < 0 || sp->at < 0 || (int64_t)sp->at + (int64_t)sp->w * sp->h > bytes ||
                    (g_hud_highcolor && (g_sprite_palette_index[i] < 0 || g_sprite_palette_index[i] >= palettes))) ok = 0;
            }
            g_sprite_palette_count = palettes;
            g_sprite_palettes = g_hud_highcolor ? malloc((size_t)palettes * 512) : NULL;
            if (g_hud_highcolor) {
                uint8_t raw[512];
                for (int p = 0; ok && p < palettes; ++p) {
                    ok = g_sprite_palettes && fread(raw, 1, 512, f) == 512;
                    if (ok) for (int j = 0; j < 256; ++j) g_sprite_palettes[p * 256 + j] = os_read16(raw + j * 2);
                }
            }
            if (ok && fread(g_spr_px, 1, (size_t)bytes, f) == (size_t)bytes) g_nspr = count;
        }
        fclose(f);
    }
    f = fopen("build/dec/LOCAL/GAME.TXT", "r");
    if (f) {
        for (int i = 0; i < GAME_TEXTS && fgets(g_text[i], sizeof g_text[i], f); i++)
            g_text[i][strcspn(g_text[i], "\r\n")] = 0;
        fclose(f);
    }
    if (os_game() == 1) {                    /* (Screamer's race screen's pictures: Screamer 2 has none of them) */
        g_have_implet = pkc_load("build/dec/GAME/IMPLET_L.PKC", g_implet);
        g_have_cdfront = pkc_load("build/dec/GAME/CDFRONTL.PKC", g_cdfront);
        g_have_impres = pkc_load("build/dec/GAME/IMPRES_L.PKC", g_impres);
    } else g_have_implet = g_have_cdfront = g_have_impres = 0;
    if (!g_nfont || !g_nspr) fprintf(stderr, "note: no HUD font / sprites in build/dec/GAME\n");
}

void hud_load(void)
{
    hud_load_format(os_highcolor());
}

void hud_put(int x, int y, int idx)
{
    if (g_yd == 2) y >>= 1;                          /* (a wide picture: two rows of the high set to one of the screen) */
    y += g_oy;
    if (x < g_clip[0] || x >= g_clip[1] || y < g_clip[2] || y >= g_clip[3]) return;
    fb[y * FB_W + x] = g_hud_highcolor ? os_pixel565(g_font_palette[idx & 255]) : (os_pixel)(idx & 255);
}
int g_hud_space = NO_SPACE;

/* Screamer 2's menu in high resolution: the game's routines give places, gaps and widths in the
   screen's own pixels (STARTH doubles them itself, docs/NOTES2.md S2-9) -- hud_text then scales
   nothing */
int g_hud_native;
int hud_text(int x, int y, const char *str, int font, int colour, int draw)
{
    if (font < 0 || font >= g_nfont) return 0;
    const hud_font *ft = &g_font[font];
    /* The RGB565 text dispatchers of Rally and of Screamer 2 (S2_3DFX 0xc1bb3) pass the font
     * index to both the glyph selector and the sixteen-shade palette lookup. */
    if (g_hud_highcolor && os_game() != 1) colour=font;
    const int s_ = g_hud_native ? 1 : g_s;
    /* Screamer's STARTH (0x25020) doubles the places, not the room between two letters: that is
       the same number of the picture's own pixels as in STARTL */
    const int own = os_game() == OS_GAME_SCREAMER, sp = own ? 1 : s_;
    x *= s_; y *= s_;
    if(g_rally_glide_hud)y=rally_glide_hud_y(y);
    /* (figures in a column, after a byte 1: every one takes the widest letter's room and
       what is left between two -- in Screamer 2 the routine's own argument, which makes
       the clocks' figures 5 apart in the small font, as the original's picture has them) */
    int cell = ft->widest + (g_hud_space != NO_SPACE ? g_hud_space * s_ : 2 * sp), fixed = 0, gap = sp, x0 = x;
    int first_glyph=1, rally_cell=ft->fixed_width;
    int rally_gap=g_hud_space!=NO_SPACE?g_hud_space*s_:2*s_;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        int ch = *p;
        if (ch < ft->first || ch >= ft->first + ft->count) {
            if (ch == 1) fixed = 1; else if (ch == 2) fixed = 0;
            else if (ch == 3) gap = 0; else if (ch == 4) gap = sp;
            continue;
        }
        int w = ft->glyph[ch - ft->first][0];
        int gx = x + (g_hud_space != NO_SPACE ? 0 : gap) + (fixed ? (cell - (w + sp)) / 2 : 0);
        if(g_rally_race_text){
            /* STARTL 0xc5040 and STRT3FX 0xdb8c0 start with the unspaced cell. Their spacing
             * argument takes effect only after the first printable glyph. */
            if(!fixed && !first_glyph)x+=rally_gap;
            gx=fixed?x+((rally_cell-w)>>1):x;
        }
        if (draw) {
            const uint8_t *px = g_font_px + ft->glyph[ch - ft->first][1];
            int bw = (w + 1) / 2;
            for (int r = 0; r < ft->rows; r++)
                for (int c = 0; c < w; c++) {
                    int b = px[r * bw + c / 2];
                    int shade = (c & 1) ? (b & 15) : (b >> 4);
                    if (!shade) continue;
                    if (g_yd == 2 && ((y + r) & 1) && r > 0) {
                        /* WIDE: the odd row shares a screen row with the even
                           one above it, which is the one that shows; the odd
                           row only fills what that one leaves open, so that
                           no stroke one row thick is lost */
                        int above = px[(r - 1) * bw + c / 2];
                        if ((c & 1) ? (above & 15) : (above >> 4)) continue;
                    }
                    hud_put(gx + c, y + r, colour * 16 + shade);
                }
        }
        if(g_rally_race_text){
            x+=fixed?rally_cell:w;
            if(first_glyph && fixed)rally_cell+=rally_gap;
            first_glyph=0;
        }else x += fixed ? cell : g_hud_space != NO_SPACE ? w + g_hud_space * s_ : w + sp + gap;
    }
    return own ? (x - x0) / s_ : (x - x0 + s_ - 1) / s_;    /* (STARTH's callers halve and cut: 0x2e254) */
}

/* 0x2e598: a string centred on the screen */
void hud_text_centred(int y, const char *str, int font, int colour)
{
    hud_text((320 - hud_text(0, 0, str, font, colour, 0)) / 2, y, str, font, colour, 1);
}

/* a sprite at a place given in the picture's own pixels */
void hud_sprite_px(int x, int y, int n)
{
    if (n < 0 || n >= g_nspr) return;
    const hud_sprite *sp = &g_spr[n];
    /* (hud_put's sums and clipping, a row at a time) */
    const int x0 = x + sp->ox;
    const int c0 = x0 < g_clip[0] ? g_clip[0] - x0 : 0, c1 = x0 + sp->w > g_clip[1] ? g_clip[1] - x0 : sp->w;
    if (c0 >= c1) return;
    int height=sp->h;
    int top=y+sp->oy;
    if(g_rally_glide_hud){
        top=rally_glide_hud_y(y)+rally_glide_hud_y(sp->oy);
        height=rally_glide_hud_y(height);
    }
    for (int r = 0; r < height; r++) {
        const int yy = top + r, sy = (g_yd == 2 ? yy >> 1 : yy) + g_oy;
        if (sy < g_clip[2] || sy >= g_clip[3]) continue;
        int source_row=g_rally_glide_hud?rally_glide_sprite_row(r,sp->h,height):r;
        const uint8_t *const from = g_spr_px + sp->at + source_row * sp->w, *const above = from - sp->w;
        os_pixel *const to = fb + sy * FB_W + x0;
        const int odd = g_yd == 2 && (yy & 1) && r > 0;        /* (as in hud_text) */
        for (int c = c0; c < c1; c++) {
            const uint8_t v = from[c];
            if (v && !(odd && above[c])) to[c] = g_hud_highcolor ? os_pixel565(g_sprite_palettes[g_sprite_palette_index[n] * 256 + v]) : v;
        }
    }
}

/* ... and at a place in 320 x 200 units */
void hud_sprite_draw(int x, int y, int n)
{
    hud_sprite_px(x * g_s, y * g_s, n);
}

void hud_clock(char *out, size_t n, float t)
{
    int whole = (int)t;                 /* the game's float -> int (0x4d7b4) cuts, it does not round */
    int hund = (int)((t - (float)whole) * 100.0f);
    snprintf(out, n, "%02d:%02d:%02d", whole / 60, whole % 60, hund);
}

int text_lines(const char *file, char out[][40], int max)
{
    FILE *f = fopen(file, "r");
    int n = 0;
    if (!f) return 0;
    char line[128];
    while (n < max && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '*') continue;                  /* a comment in the text files */
        snprintf(out[n++], 40, "%.39s", line);
    }
    fclose(f);
    return n;
}
