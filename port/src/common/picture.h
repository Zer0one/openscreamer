/* picture.h - the picture: its size, its memory, its palette: see picture.c */
#ifndef OPENSCREAMER_PICTURE_H
#define OPENSCREAMER_PICTURE_H

#include <stdint.h>
#include "engine/render_format.h"

/*
 * THE PICTURE'S SIZE.  Low: 320 x 200, the game's own.  High: 640 x 400 --
 * the size the game's second set of files is made for (every "H" picture is
 * 640 x 400, every "H" font and sprite exactly twice its "L" twin; the "H"
 * tracks have more scenery, the same textures).  Both are shown 4:3.
 * Everything flat keeps its 320 x 200 positions and is multiplied by g_s.
 */
#define FB_MAXW 640
#define FB_MAXH 480
#define ART_W (320 * g_s)
#define ART_H (200 * g_s)
#define SY    (g_s / g_yd)         /* screen rows to one row of the 320 x 200 layout */
#define TALL_ROWS 40
#define LAY_TOP() (g_oy = g_tall ? g_hud_top : 0)
#define LAY_MID() (g_oy = (g_tall + g_3dfx_rows) / 2)
#define LAY_BOT() (g_oy = g_3dfx_rows + (g_tall ? g_tall - g_hud_bot : 0))

#define COL_SKY_FALLBACK 0xFF161320u
#define COL_GROUND       0xFF23282Eu
#define COL_FOG          0xFF2A2434u
struct os_state;
void picture_state_list(struct os_state *io);     /* the picture's part of a game's state (engine/state.h) */
void picture_stands(void);          /* the picture about to be shown is shown again, or drawn over: it is state (picture.c) */
#define FB_BYTES ((size_t)(FB_W * FB_H) * sizeof *fb)
#define show_picture() show_pixels(fb, FB_H)
#define write_ppm(path) write_ppm_of((path), fb, FB_H)

extern int FB_W, FB_H;
extern int g_s;
extern int g_yd;
extern int g_tall, g_oy;
extern int g_3dfx_rows;
extern int g_rally_glide_hud, g_rally_race_text;
extern int g_mirror_pass;
extern int g_hud_top, g_hud_bot;
extern int g_clip[4];
extern os_pixel *fb;
extern float *zb;
extern int16_t *idb;
extern uint32_t g_pal[256];
extern const uint32_t *g_show_src;
extern float g_show_fade;
extern uint32_t g_show_to;
extern float g_show_to_k;
extern uint32_t g_high565_to[80];
extern float g_high565_amount[80];

float video_y_scale(void);
uint8_t pal_near(uint32_t rgb);
const uint8_t *pal_darker(float share);
uint32_t show_pixel(os_pixel p, const uint32_t *pal);
const uint32_t *show_palette(void);
void show_pixels(const os_pixel *pixels, int rows);
/* the picture as it stands swapped left to right, top to bottom, or both (Screamer's 0x1075f
   and 0x107a1, which it does to the finished 3D picture before the instruments go on) */
void picture_turn(int mirrored, int upside_down);
void pic_put(const uint8_t *pic, int scene);
uint32_t mix(uint32_t a, uint32_t b, float t);
os_pixel high_fade(uint16_t c, const uint8_t *fade);
os_pixel high_blend565(os_pixel under, unsigned index, const uint16_t palette[256]);
void write_ppm_of(const char *path, const os_pixel *pixels, int rows);

#endif
