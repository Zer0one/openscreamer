#ifndef OS_VEHICLE_LEAN_H
#define OS_VEHICLE_LEAN_H
/* Shared S2/Rally body load transfer. No game record layout or host state.
 * The caller supplies its own spring parameters and easing table. */
#include "common/maths.h"
typedef struct {float goal[4],pitch,roll;} vehicle_lean;
typedef struct {float rest,travel;} vehicle_lean_spring;
/* Body load transfer from 0x1a394. Goal lengths persist when a load is
 * exactly one, as in the original. These are visual offsets only. */
static inline int vehicle_lean_step(vehicle_lean*state,const vehicle_lean_spring springs[4],float speed,float previous,float slip,float step,float collision_time,int width,int length,int blocked,const float ease[100])
{
 if(!state || !springs || !ease || !isfinite(speed) || !isfinite(previous) || !isfinite(slip) || !isfinite(step) || step<=0 || step>.2f || !isfinite(collision_time) || collision_time<0 || collision_time>1 || width<1 || length<1)return 0;
 vehicle_lean out=*state;if(blocked){out.pitch=out.roll=0;*state=out;return 1;}
 if(!isfinite(springs[2].travel) || springs[2].travel<=0 || !isfinite(out.pitch) || !isfinite(out.roll))return 0;
 for(int i=0;i<4;i++)if(!isfinite(out.goal[i]) || !isfinite(springs[i].rest) || !isfinite(springs[i].travel) || springs[i].travel<0)return 0;
 double scale=.12/springs[2].travel;
 float roll=(float)(-scale*sin((double)slip)*speed),pitch=(float)(((double)previous-speed)*cos((double)slip)*scale/step);
 float front=(float)(1.-pitch),rear=(float)(1.+pitch),load[4]={(float)((double)front+roll),(float)((double)rear+roll),(float)((double)front-roll),(float)((double)rear-roll)},held[4];
 for(int i=0;i<4;i++){
  float rest=springs[i].rest,travel=springs[i].travel;
  if(load[i]!=1){float by=(float)(fabs(1.-load[i])*1.6666666666666665*travel);out.goal[i]=load[i]<1?(float)((double)rest-by):(float)((double)rest+by);}
  double delta=(double)out.goal[i]-rest;
  held[i]=fabs(delta)<=travel?out.goal[i]:(float)((delta<0?-1.:1.)*travel+rest);
 }
 int rate=(int)((double)collision_time*68.f+30.f);if(rate<0 || rate>=100 || !isfinite(ease[rate]) || ease[rate]<0 || ease[rate]>1)return 0;
 float by=(float)((((double)held[2]-held[3])+((double)held[0]-held[1]))*.5),target=(float)(atan((double)by/length)*2.);
 out.pitch=(float)(((double)out.pitch-target)*ease[rate]+target);
 by=(float)((((double)held[1]-held[3])+((double)held[0]-held[2]))*.5);target=(float)(atan((double)by/width)*2.);
 out.roll=(float)(((double)out.roll-target)*ease[rate]+target);*state=out;return 1;
}

#endif
