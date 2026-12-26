/* instruments.h - what the dashboards of Screamer 2 and Screamer Rally measure with: the 3Dfx
 * programs' rows of a sprite, and the needle's lines (the same routine in the three games:
 * STARTL 0x104c6, 0x3cc44). */
#ifndef OPENSCREAMER_INSTRUMENTS_H
#define OPENSCREAMER_INSTRUMENTS_H
#include "common/maths.h"

/* STRT3FX 0xbfcae applies this to each sprite anchor; 0x551f1 builds
 * the corresponding size table for offsets, heights and line endpoints. */
static inline int glide_hud_y(int logical)
{
    return (int)((double)logical*1.2+.499);
}

/* 0xbf4b9 resizes each sprite independently through 0xdb470. The
 * fractional carry advances before the fetch, starting at source row zero. */
static inline int glide_sprite_row(int row,int source_height,int height)
{
    if(height==source_height)return row;
    unsigned step=((unsigned)(source_height-1)<<16)/(unsigned)height;
    return (int)(((unsigned long long)(row+1)*step)>>16);
}

/* The DOS dashboard's line writer covers both horizontal pixels on a
 * diagonal step. Its endpoints always lie inside the dial surface. */
typedef void (*needle_pixel)(void *,int,int);
static inline void software_needle_line(int x,int y,int end_x,int end_y,
                                      needle_pixel write_pixel,void *context)
{
    if(x>end_x){
        int swap=x;x=end_x;end_x=swap;
        swap=y;y=end_y;end_y=swap;
    }
    int dx=end_x-x;
    int sign=end_y<y?-1:1;
    int dy=(end_y-y)*sign;
    int steep=dy>dx,major=steep?dy:dx,minor=steep?dx:dy;
    if(!major)return;
    int error=2*minor-major;
    write_pixel(context,x,y);
    for(int i=0;i<major;i++){
        int diagonal=error>0;
        if(steep || diagonal)y+=sign;
        if(diagonal)write_pixel(context,x,y);
        if(!steep || diagonal)x++;
        write_pixel(context,x,y);
        error+=2*(minor-(diagonal?major:0));
    }
}

/* Three lines converge at the tip. Their base remains one physical pixel
 * wide either side of the pivot at both resolutions. */
static inline void needle_points(int points[4][2], int scale, int pivot_y, float angle)
{
    int x = 271*scale, y = pivot_y*scale;
    float a = angle - 2.f;
    if (fabs(a)<.001) a = 0.f;
    points[0][0] = x;
    points[0][1] = y;
    points[3][0] = (int)(x + 30*scale*sin(a));
    points[3][1] = (int)(y - 30*scale*cos(a));
    float side = a + 1.57079637f;
    for (int i=1; i<=2; i++) {
        points[i][0] = (int)(x + sin(side));
        points[i][1] = (int)(y - cos(side));
        side -= 3.14159274f;
    }
}
#endif
