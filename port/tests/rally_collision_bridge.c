/* Private executable-record adapter for differential tests only. */
#include "rally_reference_bridge.c"
#include "screamerrally/sr_sim_collision.h"
static int fixture(void*p,const float*input,int count,unsigned char*before,unsigned char*after,rally_collision_event*event,int separate,int damage_enabled)
{
 if(count<1 || count>6)return 0;rally_drive cars[6],old[6];
 for(int n=0;n<count;n++) {
  cars[n]=*(rally_drive*)p;old[n]=cars[n];const float*v=input+n*8;
  cars[n].body.position[0]=(int)v[0];cars[n].body.position[1]=(int)v[7];cars[n].body.position[2]=(int)v[1];cars[n].body.angle[1]=v[4];
  old[n].body.position[0]=(int)v[2];old[n].body.position[1]=(int)v[7];old[n].body.position[2]=(int)v[3];old[n].body.angle[1]=v[5];
  if(!rally_body_corners(&cars[n].body) || !rally_body_corners(&old[n].body))return 0;
  memcpy(cars[n].body.previous_position,old[n].body.position,sizeof old[n].body.position);memcpy(cars[n].body.previous_corner,old[n].body.corner,sizeof old[n].body.corner);memcpy(cars[n].previous_angle,old[n].body.angle,sizeof old[n].body.angle);
  cars[n].body.speed=v[6];cars[n].damage_factor=damage_enabled?1:0;
  for(int w=0;w<4;w++) {
   for(int k=0;k<3;k++)cars[n].body.velocity[w][k]=(float)(((double)cars[n].body.corner[w][k]-old[n].body.corner[w][k])/.04);
   cars[n].suspension.wheel[w].height=100+(n+w)*10;old[n].suspension.wheel[w].height=100;
   cars[n].body.wheel_height[w]=cars[n].suspension.wheel[w].height;
   cars[n].suspension.wheel[w].length=200+n*20+w;old[n].suspension.wheel[w].length=200;
  }
  unsigned char*rec=before+n*0xcc8;export_record(cars+n,rec);
  for(int k=0;k<3;k++)memcpy(rec+0x740+4*k,old[n].body.angle+k,4);
  for(int w=0;w<4;w++) {
   for(int k=0;k<3;k++){int pos=k==1?old[n].suspension.wheel[w].height:(int)old[n].body.corner[w][k];memcpy(rec+0x7fc+w*0x70+k*4,&pos,4);}
   memcpy(rec+0x7e4+w*0x70,&old[n].suspension.wheel[w].length,4);
  }
 }
 if(separate){unsigned contacts;if(!rally_collision_separate(cars,count,&contacts))return 0;memset(event,0,sizeof *event);event->fraction=2;event->affected=contacts;}else if(!rally_collision_sweep(cars,old,count,event))return 0;
 for(int n=0;n<count;n++)export_record(cars+n,after+n*0xcc8);return 1;
}

int sweep_fixture(void*p,const float*v,int n,unsigned char*before,unsigned char*after,rally_collision_event*e,int damage_enabled){return fixture(p,v,n,before,after,e,0,damage_enabled);}
int separate_fixture(void*p,const float*v,int n,unsigned char*before,unsigned char*after,rally_collision_event*e){return fixture(p,v,n,before,after,e,1,1);}

#ifdef RALLY_TEST_SEPARATION
/* Up to fifteen unordered pairs from the six-car grid, in visit order. */
static int calls[15][3], used;
void rally_test_separation(int a,int b,int moved)
{
 if(used<15){calls[used][0]=a;calls[used][1]=b;calls[used][2]=moved;used++;}
}
int read_separation_calls(int *out)
{
 int n=used;
 memcpy(out,calls,n*sizeof calls[0]);
 used=0;
 return n;
}
#endif
