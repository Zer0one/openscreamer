/* STARTL 0x3af88 with the easing helper at 0x110b8 and needle at 0x3cc44. */
#ifndef OPENSCREAMER_SR_HUD_INSTRUMENTS_H
#define OPENSCREAMER_SR_HUD_INSTRUMENTS_H
#include "common/maths.h"
#include "common/instruments.h"
#include <stdio.h>

typedef struct { float speed, revs; } sr_instruments;

/* STARTL 0x2f538. The hundredths are truncated before storage. */
static inline void sr_format_race_time(char *out,size_t size,float time)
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
static inline int sr_start_sprite(float race_clock,unsigned mode,unsigned car_flags)
{
    if(race_clock>=4.f || (mode&0x80) || (car_flags&1))return -1;
    return 47+(int)race_clock;
}

static inline void sr_instruments_update(sr_instruments *d, float speed, float rpm,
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
} sr_dial_reading;

/* 0x3af88 updates the filters when the HUD runs. Split mode visits both
 * players before returning, even when the selected camera hides a solo dial. */
static inline int sr_dial_frame(sr_instruments *filter, sr_dial_reading *out,
                            int split, int player, int view, int miles,
                            float speed, float rpm, float max_rpm, int gear, float easing)
{
    sr_instruments_update(filter, speed, rpm, max_rpm, easing);
    if (!split && view == 1) return 0;

    int top = split ? 35 + 100 * player : 132;
    *out = (sr_dial_reading){
        .sprite_y = top, .digits_y = top + 45, .pivot_y = top + 36,
        .speed = (int)(miles ? filter->speed * .625 : filter->speed),
        .gear = gear, .angle = filter->revs * 3.14159274f
    };
    return 1;
}

#endif
