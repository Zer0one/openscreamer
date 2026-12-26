#include "engine/state.h"
#include "common/maths.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "host/port.h"
#include "common/draw.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "screamer2/s2_draw.h"
#include "screamerrally/sr_draw_effects.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_smoke.h"
#include "screamerrally/sr_sim_sparks.h"

/* Standalone geometry/particle presentation of caller-owned session state. */
static mesh sr_smoke_mesh[2];
static scene_object *sr_shadow[SR_ENTRANTS],*sr_smoke_objects[SR_ENTRANTS*SR_SMOKE_PER_CAR];
static mesh sr_spark_mesh[2];
static scene_object*sr_spark_object[SR_SPARKS];
static car_pose sr_opponent_pose[SR_ENTRANTS];
int sr_effects_init(const os_rally_paths *paths)
{
 char file[128];snprintf(file,sizeof file,"%s/MISC.MLB",paths->graphics);int base=mlb_add(file);if(base<0)return 0;
 snprintf(file,sizeof file,"%s/ASHADOW.3DX",paths->graphics);g_shadow_ok=mesh_load(&g_shadow_mesh,file)==0;if(!g_shadow_ok)return 0;mesh_rebase(&g_shadow_mesh,base);
 for(int i=0;i<sr_race_session.count;i++)sr_shadow[i]=shadow_new(g_car+i);
 if(sr_attack.active)sr_attack.shadow=shadow_new(sr_attack.vehicle);
 for(int k=0;k<2;k++){snprintf(file,sizeof file,"%s/%s.3DX",paths->graphics,k?"A2SMOKE":"ASMOKE");if(mesh_load(sr_smoke_mesh+k,file))return 0;mesh_rebase(sr_smoke_mesh+k,base);}
 for(int i=0;i<SR_ENTRANTS*SR_SMOKE_PER_CAR;i++){
  if(g_ncar>=MAX_CARS)return 0;scene_object*o=g_car+g_ncar++;*o=(scene_object){.sprite=1,.over=1,.radius=500};sr_smoke_objects[i]=o;
 }
 for(int i=0;i<2;i++){snprintf(file,sizeof file,"%s/%s.3DX",paths->graphics,i?"AZ1TRI":"AZTRI");if(mesh_load(sr_spark_mesh+i,file))return 0;mesh_rebase(sr_spark_mesh+i,base);}
 for(int i=0;i<SR_SPARKS;i++) {
  if(g_ncar>=MAX_CARS)return 0;scene_object*o=g_car+g_ncar++;*o=(scene_object){.radius=500};sr_spark_object[i]=o;
 }
 return 1;
}
/* STARTL interpolates the actor at 0x15823, truncates world positions and
 * publishes its angles on the 2048-entry model grid before projecting it. */
void sr_scene_actor(scene_object *object,const sr_drive *drive,float alpha)
{
 if(drive->using_display_pose){
  const sr_vehicle_pose *pose=&drive->display_pose;
  object->x=(float)pose->position[0];object->y=(float)pose->position[2];object->z=(float)pose->position[1];
  object->yaw=sr_model_angle(pose->angle[1]);
  object->pitch=-sr_model_angle(pose->angle[0]);object->roll=sr_model_angle(pose->angle[2]);
  return;
 }
 const sr_body *body=&drive->body;
 object->x=truncf(value_between(body->previous_position[0],body->position[0],alpha));
 object->y=truncf(value_between(body->previous_position[2],body->position[2],alpha));
 object->z=truncf(value_between(body->previous_position[1],body->position[1],alpha));
 object->yaw=sr_model_angle(angle_between(drive->previous_angle[1],body->angle[1],alpha));
 object->pitch=-sr_model_angle(angle_between(drive->previous_angle[0],body->angle[0],alpha));
 object->roll=sr_model_angle(angle_between(drive->previous_angle[2],body->angle[2],alpha));
}
void sr_scene_car_pose(car_pose *p, const sr_drive *d)
{
 p->wheel_anchor=d->model.wheel;
  memcpy(p->role,d->model.role,sizeof p->role);p->per_wheel=1;p->body_pitch=sr_model_angle(d->lean.pitch);p->body_roll=sr_model_angle(d->lean.roll);p->body_drop=-(float)d->suspension.mean_length;p->steer=-d->shown_steer;p->env=d->contact[2].kind==11?0x8000:0;
  for(int k=0;k<4;k++){p->wheel_in[k]=(float)d->suspension.wheel[k].bump;p->wheel_spin[k]=d->wheel_rotation[k];}
}

/* 0x3f380 / 0x3f3ac publish or hide a registered actor without moving it.
 * An empty mesh pointer excludes that reserved slot before scene culling. */
void sr_effects_show(float alpha)
{
 for(int i=0;i<sr_race_session.count;i++) {
  const sr_drive*d=sr_race_session.car+i;const sr_body*b=&d->body;scene_object*o=g_car+i;car_pose*p=sr_opponent_pose+i;
  if(i)sr_scene_actor(o,d,alpha);
  sr_scene_car_pose(p,d);
  o->pose=p;o->phase=(int)d->shown_look;
  scene_object*sh=sr_shadow[i];if(sh){sh->x=o->x;sh->y=o->y;sh->z=(float)d->suspension.mean_ground+4;sh->yaw=o->yaw;sh->pitch=-b->ground_pitch;sh->roll=b->ground_roll;}
 }
 if(sr_attack.active){
  const sr_drive*d=&sr_attack.session.car[0];const sr_body*b=&d->body;scene_object*o=sr_attack.vehicle;car_pose*p=&sr_attack.pose;
  sr_scene_actor(o,d,alpha);
  sr_scene_car_pose(p,d);
  o->pose=p;o->phase=(int)d->shown_look;
  scene_object*sh=sr_attack.shadow;if(sh){sh->x=o->x;sh->y=o->y;sh->z=(float)d->suspension.mean_ground+4;sh->yaw=o->yaw;sh->pitch=-b->ground_pitch;sh->roll=b->ground_roll;}
 }
 for(int i=0;i<SR_ENTRANTS*SR_SMOKE_PER_CAR;i++) {
  int car=i/16,index=i%16;const sr_drive*d=sr_race_session.car+car;const sr_smoke_puff*p=d->smoke.puff+index;scene_object*o=sr_smoke_objects[i];
  if(car>=sr_race_session.count || !p->active || getenv("OS_NOSMOKE")){o->m=NULL;continue;}
  const int *position=p->position;
  o->m=sr_smoke_mesh+(index>=8);o->x=(float)position[0];o->y=(float)position[2];o->z=(float)position[1];o->phase=p->phase;
 }
 for(int i=0;i<SR_SPARKS;i++) {
  const sr_spark*p=sr_race_session.spark+i;scene_object*o=sr_spark_object[i];
  if(!p->active || getenv("OS_NOSPARKS")){o->m=NULL;continue;}
  o->m=sr_spark_mesh+(i>=30);
  int position[3],angle[3];sr_spark_pose(p,position,angle);
  const float radians=3.14159265358979323846f/1024.f;
  o->x=position[0];o->y=position[2];o->z=position[1];
  o->pitch=-angle[0]*radians;o->yaw=angle[1]*radians;o->roll=angle[2]*radians;
 }
}

/* THE STATE (engine/state.h): the other cars' poses.  Smoke, sparks and shadows are placed
 * again for every picture from the race's own record. */
void sr_effects_state_list(os_state *io)
{
 for(int i=0;i<SR_ENTRANTS;i++)car_pose_state_list(io,sr_opponent_pose+i);
}
