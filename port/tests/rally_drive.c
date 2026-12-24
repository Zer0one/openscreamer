#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "screamerrally/sr_sim_drive.h"
typedef struct {int queries,fail;} terrain;
static int ground(void *user,int only,int x,int z,int *h,int n[3],int *kind)
{terrain*t=user;t->queries++;(void)only;(void)x;(void)z;*h=0;n[0]=n[2]=0;n[1]=16384;*kind=t->fail==2?-1:3;return t->fail!=1;}
static int nearest(void *user,int walls,int x,int z,float rec[7])
{terrain*t=user;(void)walls;(void)x;(void)z;memset(rec,0,28);return !t->fail;}
static void put(unsigned char*b,int at,int value){uint32_t v=(uint32_t)value;for(int k=0;k<4;k++)b[at+k]=(unsigned char)(v>>(k*8));}
/* Consecutive F3 poses from DOSBox-X on the Italy circuit, turning right. */
static void test_chase_turn(void)
{
 rally_chase_pose eye={{-107669,5591,45788},6.009185314f,2.225351572f,0,1040};
 rally_body body={.position={-106446,5072,46437},.speed=19.38466072f,.direction=1.661456347f};
 body.angle[1]=1.541852117f;
 float easing[100];
 assert(rally_easing_coefficients(4,easing));
 rally_chase_step(&eye,&body,148.7599945f,easing,0,0);
 assert(eye.position[0]==-107347 && eye.position[1]==5592 && eye.position[2]==46000);
 assert(fabsf(eye.yaw-2.021895885f)<1e-6f);
 rally_chase_step(&eye,&body,148.7599945f,easing,1,1);
 assert(eye.distance==1300 && eye.pitch==-.274f);
}
int main(void)
{
 test_chase_turn();
 const char car[]="CAR_PARAMS f150 f9000 d1 d4 f1 f1 f.9 f1 f1 f1 f1 f.5 f.5 f.5 f.5 f.5 f.25 d40 d30 d30 d-10 d550 END_LIST";
 const char track[]="TRACK_DATA\nd-50000 d0 d0 d0 d0 d0 d0 d0 d0 d0 d0 d3 d2 d1\n"
 "d3 f1 f1 f1 d0 d0 d0 d0 d0\n"
 "d-1 f0 f0 f0 d0 d0 d0 d0 d0\n"
 "d-1 f0 f0 f0 d0 d0 d0 d0 d0\n"
 "d-1 f0 f0 f0 d0 d0 d0 d0 d0\n"
 "d-1 f0 f0 f0 d0 d0 d0 d0 d0\n"
 "d-1 f0 f0 f0 d0 d0 d0 d0 d0 END_LIST";
 rally_track t;assert(rally_track_read(track,sizeof track-1,&t));assert(t.surface[3].grip[1]==1);
 rally_track keep=t;assert(!rally_track_read(track,sizeof track-9,&t));assert(!memcmp(&t,&keep,sizeof t));
 float damage[3]={0};const char damage_text[]="DAMAGES\nf5 f2.5 f1 END_LIST";
 assert(rally_damage_factors_read(damage_text,sizeof damage_text-1,damage));assert(damage[1]==2.5f);
 unsigned char bytes[632]={0};put(bytes,20,4);const char*names[4]={"flx","blx","frx","brx"};
 for(int i=0;i<4;i++){int a=40+148*i,pos=a+120;put(bytes,24+4*i,a);put(bytes,a+12,pos);strcpy((char*)bytes+a+104,names[i]);put(bytes,pos+16,i<2?200:-200);put(bytes,pos+20,100);put(bytes,pos+24,i&1?400:-400);}
 rally_model model;assert(rally_model_read(bytes,sizeof bytes,&model));assert(model.width==400 && model.length==800);
 rally_model saved=model;assert(!rally_model_read(bytes,40,&model));assert(!memcmp(&model,&saved,sizeof model));
 rally_car_spec specs[20];assert(rally_car_specs_read(car,sizeof car-1,specs)==1);
 rally_car_setup setup={2,2,-1,2,2,2};rally_car_tuning tuning;assert(rally_car_tune(&tuning,specs,&setup,0,t.gearing,1));
 terrain first={0},second={0};rally_world wa={&first,ground,nearest},wb={&second,ground,nearest};rally_drive a,b;
 assert(rally_drive_init(&a,&tuning,&t,&model,&wa,0,0,0));assert(rally_drive_init(&b,&tuning,&t,&model,&wb,0,0,0));
 rally_drive frozen=b;a.clock=3;rally_car_input gas={1,0,0,0};
 for(int i=0;i<200;i++)assert(rally_drive_step(&a,&wa,&gas,0,0,.04f,.04f));
 assert(a.body.position[2]< -1000 && a.body.speed>20 && a.engine.gear>0);
 /* A driven axle reads the incoming engine speed on the presentation pass.
  * Use a free front axle and a driven rear axle with deliberately different
  * speeds so an engine-first update or per-wheel selector fails this test. */
 rally_drive pose=a;
 pose.tuning.spec.drive_share[2]=0;
 pose.tuning.spec.drive_share[3]=1;
 pose.body.slip=0;
 pose.body.speed=0;
 pose.engine.front_brake=.5f;
 pose.steering.requested=pose.tuning.spec.max_steer;
 pose.shown_steer=0;
 pose.engine.wheel_speed=pose.tuning.spec.top_speed;
 memset(pose.wheel_rotation,0,sizeof pose.wheel_rotation);
 rally_drive_frame frame={0};
 assert(rally_drive_stage(&pose,&wa,&gas,0,0,.04f,.04f,4,&frame));
 assert(pose.wheel_rotation[0]==0 && pose.wheel_rotation[2]==0);
 assert(pose.wheel_rotation[1]==-3.14159274f && pose.wheel_rotation[3]==-3.14159274f);
 assert((pose.shown_look&0x8600u)==0x600u);
 assert(pose.shown_steer>0 && pose.shown_steer<.786f);
 assert(!memcmp(&b,&frozen,sizeof b));assert(first.queries>second.queries);
 rally_drive before=a;gas.accelerator=NAN;assert(!rally_drive_step(&a,&wa,&gas,0,0,.04f,.04f));assert(!memcmp(&a,&before,sizeof a));
 gas.accelerator=1;first.fail=2;assert(!rally_drive_step(&a,&wa,&gas,0,0,.04f,.04f));assert(!memcmp(&a,&before,sizeof a));
 first.fail=1;assert(rally_drive_step(&a,&wa,&gas,0,0,.04f,.04f));
 rally_body body={0};assert(!rally_body_angles(&body,.8f));assert(!rally_body_motion(&body,.04f));
 puts("PASS Rally content/model bounds, driving, independent worlds/instances and transactional failures");
 return 0;
}
