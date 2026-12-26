/*
 * needle.c - the needles of the dials.  Used by the three games' dashboards.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdlib.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "common/needle.h"
#include "common/picture.h"
#include "common/glide/render_3dfx.h"
#include "common/instruments.h"
#include "common/raster.h"
#include <string.h>

/* The needle as a 3Dfx board draws it (Rally's and Screamer 2's 3Dfx programs), and a pixel of a
 * software needle. */
void glide_dial(int player,const int points[4][2],const os_pixel *colour)
{
    /* The tachometer's own blue comes dithered from the board; another colour is laid flat. */
    /* A 60-pixel radius becomes at most 72 rows after Glide maps the
     * anchor. Align the scratch origin to the physical 4x4 dither grid. */
    enum { W=128,H=152 };
    static int previous[2][4][2];
    static uint32_t mask[2][W*H];
    int x0=(points[0][0]&~3)-64,y0=(points[0][1]&~3)-72;
    int local[4][2];
    for(int i=0;i<4;i++){local[i][0]=points[i][0]-x0;local[i][1]=points[i][1]-y0;}
    if(!g_rally_dial_gpu){
        char err[512];
        g_rally_dial_gpu=os_3dfx_open_backend(os_backend(),W,H,err,sizeof err);
        if(!g_rally_dial_gpu)glide_fail(err);
    }
    if(!g_rally_dial_cached[player] || memcmp(local,previous[player],sizeof local)){
        if(os_3dfx_rally_needle(g_rally_dial_gpu,local,mask[player],sizeof mask[player]))
            glide_fail("cannot draw dashboard needle");
        memcpy(previous[player],local,sizeof local);
        g_rally_dial_cached[player]=1;
    }
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        uint32_t ink=mask[player][y*W+x];
        if((ink&0xffffff) && (unsigned)(x0+x)<(unsigned)FB_W && (unsigned)(y0+y+g_oy)<(unsigned)FB_H)
            fb[(y0+y+g_oy)*FB_W+x0+x]=colour?*colour:os_pixel565(os_pack565(ink));
    }
}

void needle_put(void *context,int x,int y)
{
    if(g_yd==2 && (y&1))return;
    y=y/g_yd+g_oy;
    if((unsigned)x<(unsigned)FB_W && (unsigned)y<(unsigned)FB_H)
        fb[y*FB_W+x]=*(const os_pixel *)context;
}

void dash_line(int x0, int y0, int x1, int y1, os_pixel col)
{
    software_needle_line(x0, y0, x1, y1, needle_put, &col);       /* (the same routine in the three games: STARTL 0x104c6) */
}
void dash_needle(int px, int py, int len, float angle, int colour)
{
    if (g_rally_glide_hud) {                             /* (S2_3DFX 0x4f2c8 is Rally's needle, at the same place) */
        int points[4][2];
        needle_points(points, g_s, py, angle);
        for (int i = 0; i < 4; i++) points[i][1] = glide_hud_y(points[i][1]);
        glide_dial(0, points, NULL);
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
