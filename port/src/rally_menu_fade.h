#ifndef OS_RALLY_MENU_FADE_H
#define OS_RALLY_MENU_FADE_H

#include <stdint.h>

/* STARTL 0x30e29 and the corresponding callback-local x87 accumulators. */
static inline float rally_menu_fade_step(float *opacity,float dt,int rate,int shade_first)
{
 float before=*opacity;
 float next=(float)((double)dt*rate+before);
 *opacity=next>=1.f?1.f:next;
 return shade_first?before:*opacity;
}

static inline int rally_menu_fade_level(float opacity)
{
 return (int)((double)opacity*31.);
}

/* STARTL 0x450d7, also used in its 16-bit menu video mode. The table
 * builder stores the quotient to a float, then truncates the x87 result. */
static inline void rally_menu_fade_channels(int level,int white,uint16_t rb[32],uint16_t green[64])
{
 float share=(float)((31.-level)/31.);
 for(int value=0;value<64;value++){
  int target=white?63:0;
  green[value]=(uint16_t)((int)(target+(value-target)*(double)share)<<5);
  if(value<32){
   target=white?31:0;
   rb[value]=(uint16_t)(target+(value-target)*(double)share);
  }
 }
}
#endif
