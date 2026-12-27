/*
 * s2_hud_attract.c - the texts over Screamer 2's attract race.
 */

#include "common/maths.h"
#include <stdint.h>
#include <string.h>

#include "engine/render_format.h"
#include "engine/state.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_attract.h"
#include "screamer2/s2_sim.h"

/*
 * THE ATTRACT RACE'S SCREEN (0x37ea9, called by the race screen 0x45882 in its place when the
 * mode has 0x80).  ATTRACT.TXT's lines: 0 and 1 under the two logos, then groups ended by '#'
 * (the empty lines in them are places), an empty group the end.  By stages (0x127ecc):
 *   0  the screen black; the next 1, the first group 2, the logo's place x 1000
 *   1, 2  the screen black, sprite 0x6d + stage at (x, 10), x eased towards the middle by row
 *         0x55 (0.925 to the power 50 x the step); once within 5 of it the line 0 / 1 under it
 *         (y 0xa5, font 0 colour 1, spaced 2); three seconds after, the next, x 640
 *   3  the race, out of white (the palette from white over 1 / 1.2 s), SCREAMER 2 (sprite 0x71
 *      in the middle at y 4); the CD's song from here (0x4d758)
 *   4  the logo, and the group (y 100 + 16 a line) for four seconds, then a second of nothing,
 *      then the next group
 * An empty group, or ENTER / ESC (0x131f20 0x10, 0x11, 0x20), ends it: before stage 3 at once,
 * else after half a second's fade to black (0x13249c += 2 x step); then the race is over
 * (0x11f0a8 |= 3).
 */
struct s2_att g_s2_att;
static char g_s2_att_txt[160][40];
static int  g_s2_att_n;

void s2_attract_start(void)
{
    memset(&g_s2_att, 0, sizeof g_s2_att);
    g_s2_att_n = text_lines("build/dec/LOCAL/ATTRACT.TXT", g_s2_att_txt, 160);
}

static void s2_attract_fill(uint32_t to, float k)      /* every pixel k of the way to the colour: the palette's, as shown */
{
    if (g_show_to_k > 0.0f && !(to & 0xffffffu)) { g_show_fade *= 1.0f - k; return; }   /* (to black after a colour already) */
    g_show_to = to; g_show_to_k = k;
}

/*
 * S2_3DFX.EXE draws its race screens on 480 rows as Rally's 3Dfx program does (0xc16ce for the
 * sprites, 0xc1bb3 for the texts, 0xc25ed for the darkened boxes): a place's row, an offset's and a
 * sprite's height go to (int)(row * 1.2 + .499), the letters keep their size.
 */
void s2_flat_rows(void (*draw)(float), float dt)
{
    const int rows = g_3dfx_rows, was = g_rally_glide_hud;
    if (rows && FB_H == 480 && g_s == 2) { g_rally_glide_hud = 1; g_3dfx_rows = 0; }
    draw(dt);
    g_3dfx_rows = rows; g_rally_glide_hud = was;
}

void s2_attract_draw(float dt)
{
    const float step = dt * S2_STEP_RATE;
    LAY_TOP();
    if (g_s2_att.stage == 0) {
        os_pixels_fill(fb, 0, (size_t)FB_W * FB_H);
        g_s2_att.group = 2; g_s2_att.stage = 1; g_s2_att.x = s2_screen_hi() ? 2000.0f : 1000.0f; g_s2_att.pause = 0.0f;
    } else if (g_s2_att.stage < 3) {
        os_pixels_fill(fb, 0, (size_t)FB_W * FB_H);
        LAY_MID();                                       /* (a taller picture: the title cards in the middle) */
        const int n = g_s2_att.stage + 0x6d;
        if (n < g_nspr) {
            /* (STARTH: the logo's place in the screen's own pixels -- from 2000, aimed at twice the
               low set's middle worked out from the H sprite halved, again from 1280; its height
               10 not doubled) */
            const int ox = g_spr[n].ox, w = g_spr[n].w;
            const float to = s2_screen_hi() ? (float)((((320 - (w + ox) / 2) >> 1) - ((ox - (ox >> 31)) >> 1) / 2) * 2)
                                            : (float)((320 - (w / g_s + ox / g_s)) / 2 - ox / g_s / 2);
            g_s2_att.x = (g_s2_att.x - to) * powf(0.925f, 50.0f * dt) + to;
            if (s2_screen_hi()) hud_sprite_px((int)g_s2_att.x, 10, n);
            else hud_sprite_draw((int)g_s2_att.x, 10, n);
            if (fabsf(g_s2_att.x - to) < 5.0f) {
                if (g_s2_att.stage - 1 < g_s2_att_n) s2_text_centred(0xa5, g_s2_att_txt[g_s2_att.stage - 1], 0, 1, 2);
                g_s2_att.shown += step;
                if (g_s2_att.shown > 3.0f) {
                    g_s2_att.shown = 0.0f; g_s2_att.x = s2_screen_hi() ? 1280.0f : 640.0f;
                    if (++g_s2_att.stage > 2) g_s2_att.shown = 1.0f;
                }
            }
        } else g_s2_att.stage = 3, g_s2_att.shown = 1.0f;
    } else if (g_s2_att.stage == 3) {
        s2_sprite_centred(4, 0x71);
        s2_attract_fill(0xffffffffu, g_s2_att.shown > 0.0f ? g_s2_att.shown : 0.0f);
        if (!g_s2_att.over) { g_s2_att.over = 1; s2_race_music(); }
        g_s2_att.shown -= step * 1.2f;
        if (g_s2_att.shown < 0.0f) { g_s2_att.shown = 1.0f; g_s2_att.pause = 0.0f; g_s2_att.stage = 4; }
    } else if (g_s2_att.stage == 4) {
        s2_sprite_centred(4, 0x71);
        if (g_s2_att.pause == 0.0f) {
            int k = 0;
            LAY_MID();                                   /* (the credits in the middle, the logo at the top) */
            while (g_s2_att.group + k < g_s2_att_n && g_s2_att_txt[g_s2_att.group + k][0] != '#') {
                s2_text_centred(k * 0x10 + 100, g_s2_att_txt[g_s2_att.group + k], 0, 1, 2);
                k++;
            }
            LAY_TOP();
            if (k == 0) { g_s2_att.stage = 5; g_s2_att.end = 1; }
            else {
                g_s2_att.shown -= step * 0.25f;
                if (g_s2_att.shown <= 0.0f) { g_s2_att.group += k + 1; g_s2_att.shown = 1.0f; g_s2_att.pause = 1.0f; }
            }
        } else {
            g_s2_att.pause -= step;
            if (g_s2_att.pause <= 0.0f) g_s2_att.pause = 0.0f;
        }
    }
    if (g_s2_att.black > 0.0f) s2_attract_fill(0xff000000u, g_s2_att.black > 1.0f ? 1.0f : g_s2_att.black);
    if (g_s2_att.end) {
        if (g_s2_att.stage < 3) g_s2_att.end = 2;                  /* (the race over now) */
        else if (g_s2_att.stage > 3) {
            g_s2_att.black += step * 2.0f;
            if (g_s2_att.black >= 1.0f) g_s2_att.end = 2;
        }
    }
}

/* THE ATTRACT RACE'S SCREEN, ITS STATE (engine/state.h) */
void s2_attract_state_list(os_state *io)
{
    os_state_var(io, g_s2_att);
}
