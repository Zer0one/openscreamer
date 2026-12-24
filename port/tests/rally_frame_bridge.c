/* Private record adapter; never linked into the standalone executable. */
#include "rally_reference_bridge.c"
#include "screamerrally/sr_sim_frame.h"
int frame_fixture(void*p,const float*values,int count,unsigned char*before,unsigned char*after,rally_collision_event*impact)
{
 if(!p || count<1 || count>6)return 0;
 rally_drive cars[6];rally_frame_input input[6]={0};rally_frame_result result;
 for(int i=0;i<count;i++) {
  rally_drive*base=p;const float*v=values+i*8;
  if(!rally_drive_init(cars+i,&base->tuning,&base->track,&base->model,&world,(int)v[0],(int)v[1],v[2]))return 0;
  cars[i].clock=3;cars[i].damage_factor=.05f;cars[i].body.speed=v[3];cars[i].engine.wheel_speed=v[3];cars[i].engine.rpm=2000;cars[i].engine.gear=1;
  for(int w=0;w<4;w++){cars[i].body.velocity[w][0]=v[4];cars[i].body.velocity[w][2]=v[5];}
  input[i]=(rally_frame_input){{v[6],v[7],0,0},0,0,1};
  export_record(cars+i,before+i*0xcc8);
  int32_t id=i,key=0x190000+i*0xc0;memcpy(before+i*0xcc8,&id,4);memcpy(before+i*0xcc8+0xb4,&key,4);
 }
 if(!rally_frame_step(cars,count,&world,input,.04f,.04f,&result))return 0;
 for(int i=0;i<count;i++) {
  if(!rally_drive_stage(cars+i,&world,&input[i].pedals,0,0,.04f,.04f,3,result.car+i))return 0;
  export_record(cars+i,after+i*0xcc8);
 }
 *impact=result.impact;return 1;
}
