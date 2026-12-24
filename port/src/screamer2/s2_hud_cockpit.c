/*
 * s2_hud_cockpit.c - the dashboard of Screamer 2's view from inside.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "common/art.h"
#include "common/needle.h"
#include "common/picture.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_cockpit.h"
#include "screamer2/s2_sim.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_instruments.h"

/*
 * THE DASHBOARD of the second view from the car, view 6 (0x46b76 -> 0x46589(speed, revs,
 * gear)): the picture COCK<n + 1>_L.PKC over the scene, then from the dashboard's record of
 * CRUSC.DTR (22 numbers, places in the 640-wide picture's units, halved here):
 *   +0x04 x, y, length, angle at nought, angle at the most, the most   the speed's needle
 *   +0x1c x, y, length, angle at nought, angle at the most             the revs' needle
 *   +0x30 five (x, y)                                                  the gear's lamp
 * A needle stands at  nought - value / most * (nought - most)  radians (under 0.001: 0),
 * counted anticlockwise from the right; its tip is length / 2 away; three lines of colour
 * 12 to the tip, from the centre and from one pixel to either side of it.  The lamp is
 * sprite 0x46 + 5 * dashboard + gear at that gear's place.  The first number is not used
 * by this routine.
 */
static int32_t g_s2_cock[FB_MAXW * FB_MAXH];
static int g_s2_cock_n = -1, g_s2_cock_ok;

static void s2_dash_needle(int which, const int32_t *r, float part)
{
    float a0, a1;
    memcpy(&a0, r + 3, 4); memcpy(&a1, r + 4, 4);
    float a = a0 - part * (a0 - a1);
    if (fabsf(a) < 0.001f) a = 0.0f;
    if (s2_screen_hi()) {                      /* (STARTH: the table's numbers whole, in the screen's own pixels) */
        const int cx = r[0], cy = r[1];
        const int tx = (int)(cosf(a) * (float)r[2] / 1.0f + (float)cx), ty = (int)((float)cy - sinf(a) * (float)r[2] / 1.0f);
        const float b = a + 1.5707964f, c = b - 3.1415927f;
        const os_pixel col = os_highcolor() ? os_pixel565(12) : 12;
        if (g_rally_glide_hud) {                         /* (Glide's lines, their ends on the 480 rows) */
            const int points[4][2] = { { cx, rally_glide_hud_y(cy) },
                { (int)(cosf(b) + (float)cx), rally_glide_hud_y((int)((float)cy - sinf(b))) },
                { (int)(cosf(c) + (float)cx), rally_glide_hud_y((int)((float)cy - sinf(c))) },
                { tx, rally_glide_hud_y(ty) } };
            rally_glide_dial(which, points, &col);
            return;
        }
        dash_line(cx, cy, tx, ty, col);
        dash_line((int)(cosf(b) + (float)cx), (int)((float)cy - sinf(b)), tx, ty, col);
        dash_line((int)(cosf(c) + (float)cx), (int)((float)cy - sinf(c)), tx, ty, col);
        return;
    }
    const int cx = r[0] / 2, cy = r[1] / 2;
    const int tx = (int)(cosf(a) * (float)r[2] * 0.5f + (float)cx), ty = (int)((float)cy - sinf(a) * (float)r[2] * 0.5f);
    const float b = a + 1.5707964f, c = b - 3.1415927f;
    const os_pixel col = os_highcolor() ? os_pixel565(12) : 12;
    dash_line(cx * g_s, cy * g_s, tx * g_s, ty * g_s, col);
    dash_line((int)(cosf(b) + (float)cx) * g_s, (int)((float)cy - sinf(b)) * g_s, tx * g_s, ty * g_s, col);
    dash_line((int)(cosf(c) + (float)cx) * g_s, (int)((float)cy - sinf(c)) * g_s, tx * g_s, ty * g_s, col);
}

void s2_dash_draw(const s2_hud_state *h)
{
    const int32_t *r = (const int32_t *)h->dash_rec;
    if (g_s2_cock_n != h->dash) {
        char file[64];
        snprintf(file, sizeof file, "build/dec/GAME1/COCK%d_%c.PKC", h->dash + 1, s2_screen_hi() ? 'H' : 'L');
        g_s2_cock_ok = pkc_load(file, g_s2_cock);
        g_s2_cock_n = h->dash;
        g_pkc_loads++;
    }
    /* (the scene stops at the view's rows; where the picture is open below them -- a few
       pixels at its upper edge -- the port leaves black: its own) */
    if (g_vh < FB_H) os_pixels_fill(fb + g_vh * FB_W, pal_near(0), (size_t)((FB_H - g_vh) * FB_W));
    if (g_s2_cock_ok && g_rally_glide_hud) {
        /* S2_3DFX's picture is the 400 rows brought to 480 as its sprites are */
        for (int y = 0; y < FB_H; y++) {
            const int32_t *from = g_s2_cock + rally_glide_sprite_row(y, ART_H, FB_H) * ART_W;
            os_pixel *to = fb + y * FB_W;
            for (int x = 0; x < ART_W; x++) if (from[x] >= 0) to[x] = (os_pixel)from[x];
        }
    } else if (g_s2_cock_ok) pkc_draw(g_s2_cock);
    const int gear = h->gear < 0 ? 0 : h->gear > 4 ? 4 : h->gear;
    if (s2_screen_hi()) hud_sprite_px(r[12 + gear * 2], r[13 + gear * 2], h->dash * 5 + 0x46 + gear);
    else hud_sprite_draw(r[12 + gear * 2] / 2, r[13 + gear * 2] / 2, h->dash * 5 + 0x46 + gear);
    s2_dash_needle(0, r + 1, r[6] ? g_s2_dial_speed / (float)r[6] : 0.0f);
    s2_dash_needle(1, r + 7, g_s2_dial_revs);
}
