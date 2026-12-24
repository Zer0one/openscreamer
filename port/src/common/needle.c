/*
 * needle.c - the needles of the dials.  Used by the three games' dashboards.
 */

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "common/needle.h"
#include "common/picture.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_instruments.h"

void dash_line(int x0, int y0, int x1, int y1, os_pixel col)
{
    if (os_game() == 2) { rally_software_needle_line(x0, y0, x1, y1, rally_needle_put, &col); return; }  /* (the same routine in both games) */
    int dx = abs(x1 - x0), dy = abs(y1 - y0), n = dx > dy ? dx : dy;
    for (int i = 0; i <= n; i++) {
        int x = n ? x0 + (x1 - x0) * i / n : x0, y = n ? y0 + (y1 - y0) * i / n : y0;
        if (g_yd == 2) { if (y & 1) continue; y >>= 1; }
        y += g_oy;
        if (x >= 0 && y >= 0 && x < FB_W && y < FB_H) fb[y * FB_W + x] = col;
    }
}
void dash_needle(int px, int py, int len, float angle, int colour)
{
    if (g_rally_glide_hud) {                             /* (S2_3DFX 0x4f2c8 is Rally's needle, at the same place) */
        int points[4][2];
        rally_needle_points(points, g_s, py, angle);
        for (int i = 0; i < 4; i++) points[i][1] = rally_glide_hud_y(points[i][1]);
        rally_glide_dial(0, points, NULL);
        return;
    }
    float a = angle - 2.0f;
    px *= g_s; py *= g_s; len *= g_s;
    int tx = (int)((float)px + (float)len * sinf(a));
    int ty = (int)((float)py - (float)len * cosf(a));
    /* (Screamer 2's high-colour programs write the number itself as the pixel) */
    const os_pixel col = os_game() == 2 && os_highcolor() ? os_pixel565((uint16_t)colour) : (uint8_t)colour;
    dash_line(px, py, tx, ty, col);
    float b = a + 1.5707964f;
    dash_line((int)((float)px + sinf(b)), (int)((float)py - cosf(b)), tx, ty, col);
    dash_line((int)((float)px - sinf(b)), (int)((float)py + cosf(b)), tx, ty, col);
}
