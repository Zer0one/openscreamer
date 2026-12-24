/* Developer-only original-record adapter. Never linked into openscreamer. */
#include "screamerrally/sr_sim_drive.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int bound=0;
static int ground(void*u,int only,int x,int z,int*h,int n[3],int*kind){(void)u;(void)only;(void)z;*h=0;n[0]=0;n[1]=16384;n[2]=0;*kind=3;return !bound || abs(x)<2500;}
static int nearest(void*u,int walls,int x,int z,float rec[7]){(void)u;memset(rec,0,28);if(walls){rec[0]=x>0?0:3.14159274f;rec[1]=x>0?2500:-2500;rec[2]=(float)z;}return 1;}
static rally_world world={0,ground,nearest};
void *create(const char*c,size_t nc,const char*t,size_t nt,const unsigned char*m,size_t nm,int wall)
{
 rally_car_spec specs[20];rally_track track;rally_model model;rally_car_tuning tuning;rally_car_setup setup={2,2,-1,2,2,2};
 bound=wall;if(rally_car_specs_read(c,nc,specs)!=20 || !rally_track_read(t,nt,&track) || !rally_model_read(m,nm,&model) || !rally_car_tune(&tuning,specs,&setup,0,track.gearing,1))return 0;
 rally_drive *r=calloc(1,sizeof *r);if(!r)return 0;
 if(!rally_drive_init(r,&tuning,&track,&model,&world,0,0,0)){free(r);return 0;}r->clock=3;return r;
}
int tick(void*p,int accel,int brake,float steer){rally_car_input i={accel?1:0,brake?1:0,0,0};return rally_drive_step(p,&world,&i,steer,0,.04f,.04f);}
void release(void*p){free(p);}
void export_record(void*p,unsigned char *record)
{
 rally_drive *r=p;rally_body*b=&r->body;memset(record,0,0xcc8);
#define I(a,v) do{int32_t q=(int32_t)(v);memcpy(record+(a),&q,4);}while(0)
#define F(a,v) do{float q=(float)(v);memcpy(record+(a),&q,4);}while(0)
 I(0,100);I(0xb4,0x190000);I(0x50,r->tuning.tyre);memcpy(record+0x5c,&r->tuning.spec,88);F(0x70,r->tuning.engine_strength);F(0x2c,r->tuning.spring_average);
 I(0x4c8,b->width);I(0x4d0,b->length);
 for(int k=0;k<3;k++){I(0x4d8+4*k,b->position[k]);I(0x734+4*k,b->previous_position[k]);F(0x4e4+4*k,b->angle[k]);}
 F(0x744,b->previous_heading);F(0x500,b->speed);F(0x508,b->direction);F(0x50c,b->slope);F(0x44,b->turn_rate);F(0x4d4,b->slip);F(0x34,b->correction_time);
 F(8,r->damage_state.engine);I(0xb8,r->damage_state.look);
 for(int i=0;i<4;i++){F(0xc+4*i,r->damage_state.wheel[i]);F(0x1c+4*i,r->damage_state.body[i]);}
 F(0xc14,b->ground_roll);F(0xc0c,b->ground_pitch);
 F(0x4fc,r->engine.wheel_speed);F(0xc7c,r->engine.rpm);I(0xc80,r->engine.gear);F(0x140,r->engine.shift_time);F(0x1ec,r->engine.accelerator);F(0x1e4,r->engine.front_brake);F(0x1e8,r->engine.rear_brake);
 F(0xbc,r->steering.angle);F(0x660,r->steering.requested);F(0x510,r->suspension.grounded);F(0x76c,r->suspension.grounded);F(0xc38,r->grip);F(0x1f0,r->right_way);
 I(0x150,r->wall.touching);I(0x58,r->wall.spin);F(0x54,r->wall.spin_target);F(0x160,r->wall.angle);
 for(int i=0;i<4;i++) {
  int w=0x574+0x70*i;rally_spring*s=r->suspension.wheel+i;
  for(int k=0;k<3;k++){F(0x514+12*i+4*k,b->corner[i][k]);F(0x770+12*i+4*k,b->previous_corner[i][k]);F(0x544+12*i+4*k,b->velocity[i][k]);F(0x7a0+12*i+4*k,b->previous_velocity[i][k]);F(w+0x64+4*k,r->contact[i].normal[k]);}
  F(w,s->vertical_speed);I(w+4,s->touching);I(w+8,r->contact[i].touching);F(w+0x14,s->length);F(w+0x18,s->rest);F(w+0x20,s->travel);I(w+0x28,r->damage_state.spring_rate[i]);
  I(w+0x2c,r->contact_position[i][0]);I(w+0x34,r->contact_position[i][1]);I(w+0x30,s->height);I(w+0x44,r->contact[i].height);I(w+0x48,s->bump);I(w+0x5c,r->contact[i].kind);I(w+0x60,r->wheel_skid[i]);I(0x7d8+0x70*i,r->contact[i].touching);
 }
#undef I
#undef F
}
void export_roads(void*p,unsigned char*out){rally_drive*r=p;memset(out,0,64*36);for(int j=0;j<64;j++){memcpy(out+36*j+4,r->track.surface[j].grip,12);memcpy(out+36*j+16,&r->track.surface[j].roughness,4);}}

void *read_snapshot(const char *file)
{
 FILE*f=fopen(file,"rb");if(!f)return 0;char magic[8];uint32_t size;
 if(fread(magic,1,8,f)!=8 || memcmp(magic,"RALLYR2",8) || fread(&size,4,1,f)!=1 || size!=sizeof(rally_drive)){fclose(f);return 0;}
 rally_drive*r=malloc(sizeof *r);if(!r){fclose(f);return 0;}
 if(fread(r,sizeof *r,1,f)!=1){free(r);fclose(f);return 0;}fclose(f);return r;
}
