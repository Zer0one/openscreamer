#include "screamerrally/sr_sim_angles.h"
#include "screamerrally/sr_sim_ai.h"
#include <math.h>
#include <string.h>
static float heading(float x,float z){float a=z==0?1.57079637f:(float)atan(fabs((double)x/z));if(z>0)a=(float)((double)3.14159274f-a);if(x<0)a=(float)((double)6.28318548f-a);return a;}
static float norm(float x,float z){return (float)sqrt((double)x*x+(double)z*z);}
static double mix_wide(float a,float b,float t){double rest=1.-t;float left=(float)((double)a*rest),right=(float)((double)b*t);return (double)left+right;}
static float mix(float a,float b,float t){return (float)mix_wide(a,b,t);}
/* The original projection multiplies each extended difference by its stored
 * float, rounds the denominator, then accumulates the expanded numerator in
 * this order. A dot-product rewrite changes full-world avoidance decisions. */
static float projection(float px,float pz,float ax,float az,float tx,float tz)
{
 float dx=(float)((double)ax-tx),dz=(float)((double)az-tz);
 float denominator=(float)(((double)az-tz)*dz+((double)ax-tx)*dx);
 if(denominator==0)return 0;
 double numerator=((double)dz-pz)*az+((double)dx-px)*ax;
 numerator+=(double)tx*px;numerator+=(double)tz*pz;
 return (float)(numerator/denominator);
}
int rally_ai_lookahead(float*out,float speed,float clock,int arcade)
{
 if(!out || !isfinite(speed) || speed<0 || !isfinite(clock) || clock<0 || (unsigned)arcade>1)return 0;
 float pace=clock>=6?(float)(fminf(130,fmaxf(10,speed))*170.):22100;
 if(!arcade)pace=(float)((double)pace*.95);*out=pace;return 1;
}
static int ai(rally_ai_output *out,const rally_drive *car,const rally_ai_input *in,rally_ai_vehicle *vehicles,int count)
{
 if(!out || !car || !in || !isfinite(in->step) || in->step<=0 || in->step>.2f || !isfinite(in->clock) || in->clock<0 || !isfinite(in->aggression) || in->aggression<0 || in->aggression>10 || !isfinite(in->easing) || in->easing<0 || in->easing>1)return 0;
 if(count<0 || count>6 || (count && (!vehicles || in->id<0 || in->id>=count)))return 0;
 rally_ai_vehicle traffic[6];if(count)memcpy(traffic,vehicles,(size_t)count*sizeof *vehicles);
 for(int j=0;j<count;j++)if(!isfinite(traffic[j].speed) || traffic[j].speed<0 || !isfinite(traffic[j].distance) || !isfinite(traffic[j].lateral) || traffic[j].width<1 || traffic[j].width>10000 || traffic[j].length<1 || traffic[j].length>10000)return 0;
 if(count)traffic[in->id].flags&=~0x30u;
 const rally_body *b=&car->body;const rally_car_spec *spec=&car->tuning.spec;
 float angle_input[]={in->route_heading,in->road_heading,b->direction,b->angle[1],b->turn_rate,b->slip};
 for(unsigned k=0;k<sizeof angle_input/sizeof angle_input[0];k++)if(!isfinite(angle_input[k]) || fabs((double)angle_input[k])>1000)return 0;
 if(!isfinite(car->engine.rear_brake) || !isfinite(car->suspension.grounded))return 0;

 if(!isfinite(b->speed) || b->speed<0 || !isfinite(spec->top_speed) || spec->top_speed<=0 || !isfinite(spec->max_steer) || spec->max_steer<=0)return 0;
 for(int k=0;k<3;k++)if(!isfinite(in->target[k]))return 0;
 rally_ai_output r={0};if(!rally_ai_lookahead(&r.pace,b->speed,in->clock,in->arcade))return 0;
 float limit=(float)((100.-in->route_speed*(in->arcade?1.:.7))*.01);
 float lift=(double)b->speed/spec->top_speed>=limit?0:1;
 if(!in->started){int k=(int)((in->id*.4+3.)*in->clock+in->id*.4);r.accelerator=(k&3)?0:1;r.handbrake=(float)((double)car->engine.rear_brake*in->easing);if(count)memcpy(vehicles,traffic,(size_t)count*sizeof *vehicles);*out=r;return 1;}
 float off=fabsf(rally_physics_difference(car->physics,in->road_heading,in->route_heading));
 double ahead=(double)b->speed*((double)in->step*1.5)*111.;
 float ax=(float)(sin((double)b->direction)*ahead+b->position[0]);
 float az=(float)(b->position[2]-cos((double)b->direction)*ahead);
 float x=(float)((double)in->target[0]-ax),z=(float)((double)in->target[2]-az);
 double turn=(double)b->turn_rate*(spec->drive_share[2]>.8?-1.f:-2.f)*in->step;
 float aim=car->physics==RALLY_PHYSICS_OSR_5_7?rally_physics_difference(car->physics,b->angle[1],(float)turn):rally_physics_difference(car->physics,(float)(b->angle[1]-turn),0);
 float head=heading(x,z);r.steering=rally_physics_difference(car->physics,head,aim);int avoided=0,lifted=0;
 if(count && off<.9 && in->clock>6) {
  float best=2,reach=0,dx=0,dz=0,qx=0,qz=0;int who=-1;
  for(int j=0;j<count;j++)if(j!=in->id && traffic[j].speed<b->speed) {
   float px=(float)traffic[j].position[0],pz=(float)traffic[j].position[2];
   float share=projection(px,pz,ax,az,in->target[0],in->target[2]);
   if(share< -.2 || share>1 || share>=best)continue;
   float tx=(float)(mix_wide(ax,in->target[0],share)-px),tz=(float)((double)mix(az,in->target[2],share)-pz);
   /* STARTL 0x16c58 uses the double constant before storing the radius. */
   double width_scale=rally_physics_before_v10(car->physics)?(double)1.2f:1.2;
   float radius=(float)((double)(traffic[j].width+b->width)*width_scale);
   if(norm(tx,tz)>=radius)continue;
   who=j;best=share;reach=radius;dx=tx;dz=tz;qx=px;qz=pz;
  }
  if(who>=0) {
   if(!traffic[who].controlled)traffic[who].flags|=0x10;traffic[in->id].flags|=0x20;
   /* 0x16e65 and 0x16eb3 keep the square root in ST(0) until
    * the distance comparison or division. The unit normal below uses
    * a separately stored single-precision length at 0x17112. */
   double length=sqrt((double)x*x+(double)z*z);
   if(car->physics==RALLY_PHYSICS_OSR_5_7)length=(float)length;
   float limit=(float)(b->length*2);
   if(best<0 || (double)length*best<limit) {
    if(length==0)return 0;
    best=(float)((double)limit/length);qx=(float)((double)mix(ax,in->target[0],best)-dx);qz=(float)((double)mix(az,in->target[2],best)-dz);
   }
   float length_d=norm(dx,dz),nx=0,nz=0;
   if(length_d){float inverse=(float)(1./length_d);nx=(float)((double)dx*inverse);nz=(float)((double)dz*inverse);}
   float wx=(float)((double)nx*reach),wz=(float)((double)nz*reach);
   float lx=(float)((double)(float)((double)qx-wx)-ax),lz=(float)((double)(float)((double)qz-wz)-az);
   float rx=(float)((double)(float)((double)qx+wx)-ax),rz=(float)((double)(float)((double)qz+wz)-az);
   float left=heading(lx,lz),right=heading(rx,rz);
   r.steering=rally_physics_difference(car->physics,fabsf(rally_physics_difference(car->physics,right,head))>fabsf(rally_physics_difference(car->physics,left,head))?left:right,aim);
   if(fabsf(r.steering)>.7853981852531433){r.steering=rally_physics_difference(car->physics,head,aim);if(best>.1)lifted=1;}
   avoided=1;
  }
 } else if(count) {
  const int order[4]={2,0,3,1};double sum=0;
  for(int j=0;j<4;j++){int kind=car->contact[order[j]].kind;if(kind<0 || kind>=RALLY_SURFACES || car->tuning.tyre<0 || car->tuning.tyre>2)return 0;sum+=car->track.surface[kind].grip[car->tuning.tyre];}
  float grip=(float)(3.-sum*.25);
  for(int j=0;j<count;j++)if(j!=in->id) {
   float along=(float)((double)traffic[j].distance-traffic[in->id].distance);
   if(along>0 && along<(double)b->length*grip && fabs((double)traffic[j].lateral-traffic[in->id].lateral)<(double)b->width*grip*3. && b->speed>(double)spec->top_speed*.4)lifted=1;
  }
 }
 float by=spec->drive_share[3]>.8?(r.steering*b->slip<=0?3:5):spec->drive_share[2]>.8?2:3;
 if(!avoided)r.steering=(float)((double)r.steering*by);
 double t=(double)in->aggression*.3*((double)b->speed/spec->top_speed);
 r.accelerator=(float)(1.-(fminf(off,1)+.1)*t);
 if(lifted)r.accelerator=0;
 if(fabsf(r.steering)>spec->max_steer){r.steering=r.steering<0?-spec->max_steer:spec->max_steer;double q=in->aggression*1.5*b->speed/spec->top_speed;r.accelerator=(float)((1.-fmin(1,q))*r.accelerator);}
 if(r.accelerator>.7)r.accelerator=1;r.accelerator=(float)((double)r.accelerator*lift);
 float hand=r.accelerator>.5?0:(float)(1.-r.accelerator);if(car->suspension.grounded==0)hand=0;
 r.handbrake=(float)(((double)car->engine.rear_brake-hand)*in->easing+hand);
 if(!isfinite(r.steering) || !isfinite(r.accelerator) || !isfinite(r.handbrake))return 0;
 if(count)memcpy(vehicles,traffic,(size_t)count*sizeof *vehicles);*out=r;return 1;
}
int rally_ai_step(rally_ai_output*out,const rally_drive*car,const rally_ai_input*in){return ai(out,car,in,NULL,0);}
int rally_ai_traffic_step(rally_ai_output*out,const rally_drive*car,const rally_ai_input*in,rally_ai_vehicle*vehicles,int count){if(count<1)return 0;return ai(out,car,in,vehicles,count);}
