#ifndef OS_RALLY_BACKDROP_H
#define OS_RALLY_BACKDROP_H

#include "screamerrally/sr_draw_transform.h"
#include "engine/render_format.h"
#include "common/glide/render_3dfx.h"

/* The signed product, shift and divide occur before the viewport offset. */
static inline int rally_backdrop_projection(int pitch)
{
    return ((-54152*(int)rally_turn_table[pitch&2047][0])>>7)/-54152;
}

/* STRT3FX 0x7b218 passes a 400-line logical view to 0xcb6b0.
 * Pitch and heading use the same camera table as the software builds. */
static inline os_3dfx_backdrop rally_glide_backdrop_view(int heading,int pitch,int centre,int rows,int mirror,int textured)
{
    int top=centre+42-512+rally_backdrop_projection(pitch);
    int source=top<0?-top:top;
    int last=rows-1, horizon=511-source;
    float crop=horizon>last?(horizon-last)*.5f:0.f;
    if(horizon>last)horizon=last;
    /* A negative horizon indexes the integer table immediately before the Y
     * floats. Its bit patterns round to zero at raster coordinates. */
    if(horizon<0)horizon=0;
    float u=((2047-heading)&1023)*.25f;
    float y0=mirror?(float)(28*1.2):0;
    /* Type 9 draws one solid quad through the full row count. */
    if(!textured){horizon=0;last=rows;}
    /* 0x78eb0 selects the half-width X table and reverses the texture U coordinates. */
    return (os_3dfx_backdrop){mirror?161.f:0.f,mirror?480.f:639.8f,y0,
                             y0+(float)(horizon*1.2),y0+(float)(last*1.2),
                             mirror?u+159:u,mirror?u:u+159,source*.5f,255.f-crop,
                             mirror?161:0,mirror?34:0};
}

/* STARTL 0x6fae8 and START65H 0x6ab08 copy consecutive texels.
 * Drawing across column 511 continues into the next source scanline. */
static inline void rally_software_backdrop(os_pixel *fb,int width,int height,int centre,
                                           const uint8_t *pixels,int high_colour,int heading,
                                           int pitch,os_pixel ground)
{
    const int scale=width/320;
    const int column=((2047-heading)&1023)/2;
    const int projection=rally_backdrop_projection(pitch);
    const int top=centre+20*scale-256*scale+2+projection;
    const int start_row=(top<0?-top:top)/scale;
    int rows=256*scale;
    if(top<0)rows+=top;
    if(top+256*scale>height)rows-=top+256*scale-height;
    int limit=(rows/scale-1)*scale*width;
    /* The 65K walkers back up the destination before filling the ground. */
    if(high_colour)limit-=scale==1?320:1536;
    if(limit<0)limit=0;
    if(limit>height*width)limit=height*width;
    for(int y=0;y*width<limit;y++){
        const int base=(start_row+y/scale)*512+column;
        int count=limit-y*width;
        if(count>width)count=width;
        os_pixel *row=fb+y*width;
        for(int x=0;x<count;x++){
            int texel=base+x/scale;
            if(texel>=512*256)row[x]=ground;
            else if(high_colour)row[x]=os_pixel565(os_read16(pixels+2*texel));
            else row[x]=pixels[texel];
        }
    }
    os_pixels_fill(fb+limit,ground,(size_t)(height*width-limit));
}

#endif
