#include "screamerrally/sr_sim_frame.h"
#include "common/maths.h"
#include <string.h>
static void sr_wall_event(sr_frame_result*r,const sr_drive*car,int id){if(car->wall.effect.emitted && r->wall_count<18){r->wall[r->wall_count]=car->wall;r->wall_car[r->wall_count++]=id;}}
int sr_frame_step(sr_drive*cars,int count,const sr_world*w,const sr_frame_input*input,float step,float elapsed,sr_frame_result*out)
{
 if(!cars || !w || !input || !out || count<1 || count>SR_FRAME_CARS || !isfinite(step) || step<=0 || step>.2f || !isfinite(elapsed) || elapsed<0 || elapsed>.3f)return 0;
 sr_drive next[SR_FRAME_CARS];memcpy(next,cars,(size_t)count*sizeof *next);
 for(int i=0;i<count;i++)next[i].contact_hit=0;
 sr_frame_result result={0};result.impact.fraction=2;
 for(int i=0;i<count;i++)if(!input[i].moving) {
  memcpy(next[i].body.previous_position,next[i].body.position,sizeof next[i].body.position);
  memcpy(next[i].body.previous_corner,next[i].body.corner,sizeof next[i].body.corner);
  memcpy(next[i].previous_angle,next[i].body.angle,sizeof next[i].body.angle);
 }
 for(int stage=0;stage<3;stage++)for(int i=0;i<count;i++)if(input[i].moving) {
  if(!sr_drive_stage(next+i,w,&input[i].pedals,input[i].steer,input[i].analog,step,elapsed,stage,result.car+i))return 0;
  if(stage==1)sr_wall_event(&result,next+i,i);
 }
 result.walls_before_sweep=result.wall_count;
 for(int i=0;i<count;i++)result.first_audio[i]=result.car[i].audio;
 if(!sr_collision_sweep(next,cars,count,&result.impact))return 0;
 if(result.impact.fraction<2) {
  float remaining=(float)((1.-result.impact.fraction)*step);
  if((double)remaining>.005) {
   result.retried=result.impact.affected;
   for(int i=0;i<count;i++){if(!sr_drive_stage(next+i,w,&input[i].pedals,0,1,remaining,0,1,result.car+i))return 0;sr_wall_event(&result,next+i,i);}
   result.walls_before_car_retry=result.wall_count;
   for(int i=0;i<count;i++)if(result.impact.affected&(1u<<i))for(int stage=0;stage<3;stage++) {
    if(!sr_drive_stage(next+i,w,&input[i].pedals,0,1,remaining,0,stage,result.car+i))return 0;
    if(stage==1)sr_wall_event(&result,next+i,i);
   }
  }
 }
 if(!sr_collision_separate(next,count,&result.separations))return 0;
 memcpy(cars,next,(size_t)count*sizeof *next);*out=result;return 1;
}
