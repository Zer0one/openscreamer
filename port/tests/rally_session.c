#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "screamerrally/sr_sim.h"
static void put(unsigned char*b,int at,int value){uint32_t v=(uint32_t)value;for(int k=0;k<4;k++)b[at+k]=(unsigned char)(v>>(k*8));}
static int ground(void*u,int only,int x,int z,int*h,int n[3],int*kind){(void)u;(void)only;(void)x;(void)z;*h=0;n[0]=n[2]=0;n[1]=16384;*kind=3;return 1;}
static int nearest(void*u,int walls,int x,int z,float rec[7]){(void)u;memset(rec,0,28);if(walls)return 0;rec[0]=atan2f((float)-z,(float)-x);return 1;}
/* Flat road with a vertical wall at x = 19000. */
static int wall_ground(void *user,int only,int x,int z,int *h,int n[3],int *kind)
{
 ground(user,only,x,z,h,n,kind);
 return !only || x<19000;
}
static int wall_nearest(void *user,int walls,int x,int z,float rec[7])
{
 if(!walls)return nearest(user,0,x,z,rec);
 memset(rec,0,7*sizeof *rec);rec[1]=19000;rec[2]=(float)z;
 return 1;
}
int main(void)
{
 unsigned char bytes[8+8*56]={0};put(bytes,0,8);
 for(int i=0;i<8;i++) {
  double a=i*6.283185307179586/8.;int x=(int)(cos(a)*20000),z=(int)(sin(a)*20000),tx=(int)(-sin(a)*8000),tz=(int)(cos(a)*8000),p=8+56*i;
  put(bytes,p+4,x);put(bytes,p+8,z);put(bytes,p+16,(i+1)%8);put(bytes,p+20,x-tx);put(bytes,p+24,z-tz);put(bytes,p+32,x+tx);put(bytes,p+36,z+tz);
 }
 rally_path path;assert(rally_path_read(bytes,sizeof bytes,&path));
 const char text[]="CAR_PARAMS f150 f9000 d1 d4 f1 f1 f.9 f1 f1 f1 f1 f.5 f.5 f.5 f.5 f.5 f.25 d40 d30 d30 d-10 d550 END_LIST";
 rally_car_spec specs[20];assert(rally_car_specs_read(text,sizeof text-1,specs)==1);rally_car_setup setup={2,2,-1,2,2,2};int gears[3]={3,2,1};rally_car_tuning tuning;assert(rally_car_tune(&tuning,specs,&setup,0,gears,1));
 rally_model model={.width=400,.length=800};rally_track terrain={0};terrain.surface[3]=(rally_surface){.grip={1,1,1},.roughness=0,.smoke=5,.dispersion=63};
 rally_world world={NULL,ground,nearest};rally_drive cars[2];
 for(int i=0;i<2;i++){float p[3],q[3];assert(rally_path_sample(&path,0,0,.3f-i*.1f,p));assert(rally_path_sample(&path,0,0,.31f-i*.1f,q));float heading=atan2f(q[0]-p[0],p[1]-q[1]);assert(rally_drive_init(cars+i,&tuning,&terrain,&model,&world,(int)p[0],(int)p[1],heading));}
 rally_session a,b,saved;
 rally_path empty={0};assert(!rally_session_init(&a,cars,2,&empty,&path,1,&world));
 assert(!rally_session_init(&a,cars,2,&path,&empty,1,&world));
 assert(rally_session_init(&a,cars,2,&path,&path,1,&world));b=a;saved=b;
 rally_car_input input={1,0,0,0};
 /* Countdown settles suspension and revs neutral engines without timing a race. */
 for(int i=0;i<74;i++)assert(rally_session_step(&a,&world,&input,1,1,0));
 for(int i=0;i<2;i++){assert(a.car[i].engine.gear==0);assert(a.car[i].frames==74);assert(a.car[i].engine.rpm>0);assert(abs(a.car[i].body.position[0]-saved.car[i].body.position[0])<5);assert(abs(a.car[i].body.position[2]-saved.car[i].body.position[2])<5);}assert(a.timing[0].race_time==0 && a.timing[1].race_time==0);
 a=saved;
 for(int i=0;i<300;i++)assert(rally_session_step(&a,&world,&input,0,0,1));assert(!memcmp(&b,&saved,sizeof b));
 for(int i=0;i<300;i++)assert(rally_session_step(&b,&world,&input,0,0,1));assert(!memcmp(&a,&b,sizeof a));
 saved=a;input.accelerator=NAN;assert(!rally_session_step(&a,&world,&input,0,0,1));assert(!memcmp(&a,&saved,sizeof a));input.accelerator=1;
 /* Battle sends a separate control bank to each live car. Opposite throttle
  * inputs must swap the engine outcome without enabling the AI in either slot. */
 assert(rally_session_init_mode(&a,cars,2,&path,&path,1,RALLY_RACE_SPLIT_SCREEN,&world));
 b=a;
 rally_local_input pair[2]={{{1,0,0,0},0,0},{{0,1,0,0},0,0}};
 rally_local_input other[2]={pair[1],pair[0]};
 for(int i=0;i<100;i++){
  assert(rally_session_step_players(&a,&world,pair,2,0));
  assert(rally_session_step_players(&b,&world,other,2,0));
 }
 assert(a.car[0].engine.rpm>b.car[0].engine.rpm && a.car[1].engine.rpm<b.car[1].engine.rpm);
 assert(a.car[0].engine.accelerator==1 && a.car[1].engine.accelerator==0);
 assert(b.car[0].engine.accelerator==0 && b.car[1].engine.accelerator==1);
 saved=a;pair[1].pedals.brake=NAN;
 assert(!rally_session_step_players(&a,&world,pair,2,0) && !memcmp(&a,&saved,sizeof a));
 assert(!rally_session_step(&a,&world,&input,0,0,0));
 /* Force overlapping outlines to exercise coupled collision separation. */
 cars[1]=cars[0];cars[1].body.position[0]+=100;assert(rally_body_corners(&cars[1].body));
 assert(rally_session_init(&a,cars,2,&path,&path,1,&world));a.clock=3;assert(rally_session_step(&a,&world,&input,0,0,1));assert(a.collisions>0);
 /* Original pair separation moves current/previous wheel outlines; the body
  * centre is derived on the next physical step, rather than pushed directly. */
 assert(fabsf(a.car[0].body.corner[0][0]-a.car[1].body.corner[0][0])>100);
 /* The same swept pair and wall contacts in an ordinary race and in the
  * attract session emit sparks in both. Only a race damages cars and plays
  * the impact sample. The difficulty setting survives the demo tick. */
 rally_drive contact[2];
 for(int i=0;i<2;i++){
  assert(rally_drive_init(contact+i,&tuning,&terrain,&model,&world,20000+i*100,i*1200,.1f*i));
  contact[i].body.speed=50;contact[i].engine.wheel_speed=50;contact[i].engine.gear=1;
  contact[i].damage_factor=i?2.5f:5.f;
  for(int j=0;j<4;j++)contact[i].body.velocity[j][2]=i?-8000.f:8000.f;
 }
 assert(rally_session_init(&a,contact,2,&path,&path,1,&world));
 assert(rally_session_init_mode(&b,contact,2,&path,&path,1,RALLY_MODE_ATTRACT,&world));
 a.clock=b.clock=3;
 assert(rally_session_step(&a,&world,&input,0,0,1) && rally_session_step(&b,&world,&input,0,0,1));
 assert(a.impact.affected==3 && b.impact.affected==3 && a.impact.fraction==b.impact.fraction);
 assert(a.spark[0].active && b.spark[0].active);
 assert(rally_session_pair_sample(&a)==17 && rally_session_pair_sample(&b)==-1);
 assert(a.car[1].damage_state.engine>0);
 for(int i=0;i<2;i++){
  assert(!memcmp(&b.car[i].damage_state,&contact[i].damage_state,sizeof(rally_damage)));
  assert(b.car[i].damage_factor==contact[i].damage_factor);
 }
 rally_world walled={NULL,wall_ground,wall_nearest};
 assert(rally_drive_init(contact,&tuning,&terrain,&model,&walled,20000,0,.7f));
 contact[0].body.speed=80;contact[0].engine.wheel_speed=80;contact[0].engine.gear=1;
 for(int j=0;j<4;j++)contact[0].body.velocity[j][0]=8000.f;
 assert(rally_session_init(&a,contact,1,&path,&path,1,&walled));
 assert(rally_session_init_mode(&b,contact,1,&path,&path,1,RALLY_MODE_ATTRACT,&walled));
 a.clock=b.clock=3;
 assert(rally_session_step(&a,&walled,&input,0,0,1) && rally_session_step(&b,&walled,&input,0,0,1));
 assert(a.wall_sample_count==1 && a.wall_sample[0]==13 && b.wall_sample_count==0);
 assert(a.spark[30].active && b.spark[30].active && rally_session_pair_sample(&a)==-1);
 assert(memcmp(&a.car[0].damage_state,&contact[0].damage_state,sizeof(rally_damage)));
 assert(!memcmp(&b.car[0].damage_state,&contact[0].damage_state,sizeof(rally_damage)));
 /* A configured live session consumes route distances and the copied skill
  * table. Restarting the same configuration must reproduce the entire state. */
 rally_path_metrics metrics;assert(rally_path_measure(&path,&metrics));
 rally_competition_config config={.spacing_km=.2f,.spacing_strength=.2f,.overtake_seconds=20};
 for(int i=0;i<3;i++)for(int j=0;j<7;j++)config.skills[i][j]=1+i*.25f;
 assert(rally_session_init(&a,cars,2,&path,&path,1,&world));
 assert(rally_session_competition(&a,&metrics,&metrics,&config,1,0));b=a;
 for(int i=0;i<300;i++)assert(rally_session_step(&a,&world,&input,0,0,1));
 for(int i=0;i<300;i++)assert(rally_session_step(&b,&world,&input,0,0,1));
 assert(!memcmp(&a,&b,sizeof a));assert(a.competitor[1].handicap>0);
 assert(a.competitor[0].controlled && !a.competitor[1].controlled);
 saved=a;assert(!rally_session_competition(&a,&metrics,&metrics,&config,3,0));assert(!memcmp(&a,&saved,sizeof a));
 return 0;
}
