/* text.h - fonts and sprites: see text.c */
#ifndef OPENSCREAMER_TEXT_H
#define OPENSCREAMER_TEXT_H

#include <stdint.h>
#include "common/picture.h"

/* ------------------------------------------------------------------- HUD */

/*
 * GAMEL.FNT (loader 0x255f8, drawing 0x24fc0, measuring 0x25448):
 *
 *   byte   number of fonts - 1                          (7 fonts)
 *   per font, 12 bytes:  int32 height, first character, number of characters
 *   per font, per character, 8 bytes:  int32 width, offset into the pixels
 *   int32  size of the pixels, then the pixels
 *
 * A glyph is `height` rows of (width + 1) / 2 bytes, TWO PIXELS PER BYTE, the
 * high half first.  A pixel is a shade 1..15 (0 = see-through) and goes on the
 * screen as  colour * 16 + shade : the text colour picks one of the palette's
 * sixteen-colour ramps.  A character is followed by one empty column, and
 * preceded by one more unless switched off; in a string, byte 1 switches to
 * fixed pitch (every character as wide as the font's widest + 2, centred),
 * 2 back to proportional, 3 / 4 the extra column off / on.  Characters the
 * font does not have are skipped without moving on.
 *
 * GAMEL.SPR (loader 0x25750, drawing 0x25ab0):  int32 count, int32 size of
 * the pixels, count x 20 bytes [x offset, y offset, width, height, offset
 * into the pixels], then the pixels: one palette index each, 0 = see-through.
 *   0-3    the start lights (three out / one red / two red / green)
 *   4, 5   the radar's player arrow and opponent dot
 *   7-54   gear lamps N 1..6 in the sizes the dashboards use
 */
#define FONTS_MAX 12                 /* (Screamer 2's GAMEL.FNT has ten) */
typedef struct { int height, rows, first, count; int32_t (*glyph)[2]; int widest, fixed_width; } hud_font;
typedef struct { int32_t ox, oy, w, h, at; } hud_sprite;
/* GAME.TXT of LOCAL.DAT, one line each: 0 POSITION, 1-10 1ST..10TH, 11 GREAT!,
   12 NEW RECORD!, 13 TRY AGAIN, 14 YOU MADE IT!, 15 PERFECT!, ... 22 TIME OVER
   (the game keeps pointers to them from 0x18f90) */
#define GAME_TEXTS 26

/* 0x24fc0 with draw = 1, 0x25448 with draw = 0.  Positions and the width
   returned are in 320 x 200 units whatever the picture's size */
/* SCREAMER 2's text routine (0x50f45) has a seventh argument: what is left between two
   letters, in pixels (-1 for the small font, 1 or 2 for the figures).  NO_SPACE = Screamer's
   own fixed spacing. */
#define NO_SPACE (-99)

extern hud_font g_font[FONTS_MAX];
extern int g_nfont;
extern hud_sprite *g_spr;
extern int g_nspr;
extern int32_t g_implet[FB_MAXW * FB_MAXH], g_impres[FB_MAXW * FB_MAXH], g_cdfront[FB_MAXW * FB_MAXH];
extern int g_have_cdfront;
extern int g_have_implet, g_have_impres;
extern char g_text[GAME_TEXTS][32];
extern const char *g_fnt_file;
extern const char *g_spr_file;
extern int g_hud_space;
extern int g_hud_native;

void hud_load_format(int highcolor);
void hud_load(void);
void hud_put(int x, int y, int idx);
int hud_text(int x, int y, const char *str, int font, int colour, int draw);
void hud_text_centred(int y, const char *str, int font, int colour);
void hud_sprite_px(int x, int y, int n);
void hud_sprite_draw(int x, int y, int n);
void hud_clock(char *out, size_t n, float t);
int text_lines(const char *file, char out[][40], int max);

#endif
