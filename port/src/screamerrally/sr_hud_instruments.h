/* STARTL 0x3af88 with the easing helper at 0x110b8 and needle at 0x3cc44. */
#ifndef OPENSCREAMER_RALLY_INSTRUMENTS_H
#define OPENSCREAMER_RALLY_INSTRUMENTS_H
#include <math.h>
#include <stdio.h>

typedef struct { float speed, revs; } rally_instruments;

/* STRT3FX 0xbfcae applies this to each sprite anchor; 0x551f1 builds
 * the corresponding size table for offsets, heights and line endpoints. */
static inline int rally_glide_hud_y(int logical)
{
    return (int)((double)logical*1.2+.499);
}

/* 0xbf4b9 resizes each sprite independently through 0xdb470. The
 * fractional carry advances before the fetch, starting at source row zero. */
static inline int rally_glide_sprite_row(int row,int source_height,int height)
{
    if(height==source_height)return row;
    unsigned step=((unsigned)(source_height-1)<<16)/(unsigned)height;
    return (int)(((unsigned long long)(row+1)*step)>>16);
}

/* STARTL 0x2f538. The hundredths are truncated before storage. */
static inline void rally_format_race_time(char *out,size_t size,float time)
{
    if(time==3599.999f){
        snprintf(out,size,"--:--:--");
        return;
    }
    int seconds=(int)time;
    int hundredths=(int)(((double)time-seconds)*100.);
    snprintf(out,size,"%02d:%02d:%02d",seconds/60,seconds%60,hundredths);
}

/* STARTL 0x3ae10. The caller draws this sprite centred at logical y=60. */
static inline int rally_start_sprite(float race_clock,unsigned mode,unsigned car_flags)
{
    if(race_clock>=4.f || (mode&0x80) || (car_flags&1))return -1;
    return 47+(int)race_clock;
}

static inline void rally_instruments_update(rally_instruments *d, float speed, float rpm,
                                     float max_rpm, float easing)
{
    float target_speed = (float)(speed * 1.513);
    float target_revs = (float)((double)rpm / max_rpm);
    d->speed = (float)(target_speed + ((double)d->speed - target_speed)*easing);
    d->revs = (float)(target_revs + ((double)d->revs - target_revs)*easing);
}

typedef struct {
    int sprite_y, digits_y, pivot_y, speed, gear;
    float angle;
} rally_dial_reading;

/* 0x3af88 updates the filters when the HUD runs. Split mode visits both
 * players before returning, even when the selected camera hides a solo dial. */
static inline int rally_dial_frame(rally_instruments *filter, rally_dial_reading *out,
                            int split, int player, int view, int miles,
                            float speed, float rpm, float max_rpm, int gear, float easing)
{
    rally_instruments_update(filter, speed, rpm, max_rpm, easing);
    if (!split && view == 1) return 0;

    int top = split ? 35 + 100 * player : 132;
    *out = (rally_dial_reading){
        .sprite_y = top, .digits_y = top + 45, .pivot_y = top + 36,
        .speed = (int)(miles ? filter->speed * .625 : filter->speed),
        .gear = gear, .angle = filter->revs * 3.14159274f
    };
    return 1;
}

/* The DOS dashboard's line writer covers both horizontal pixels on a
 * diagonal step. Its endpoints always lie inside the dial surface. */
typedef void (*rally_needle_pixel)(void *,int,int);
static inline void rally_software_needle_line(int x,int y,int end_x,int end_y,
                                      rally_needle_pixel write_pixel,void *context)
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
static inline void rally_needle_points(int points[4][2], int scale, int pivot_y, float angle)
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
