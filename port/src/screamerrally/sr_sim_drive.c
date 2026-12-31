/* Standalone-independent Rally driving host. All state belongs to its caller;
 * world queries are services, not calls into S2 or a renderer. */
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_race_camera.h"
#include "common/maths.h"
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdio.h>
static uint32_t sr_le32(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int sr_easing_row(float step)
{
 if(!(step>0))return 49;
 double rate=1.0/(double)step;
 return rate>=49.0?49:(int)rate;
}
int sr_easing_coefficients(int row,float out[100])
{
 if(!out || row<0 || row>=50)return 0;
 /* STARTL 0x25fca builds each immutable row once.  The simulation and the menu run on the
  * program's one thread; a variable of a thread's own would keep a shared library (the Libretro
  * core) in the process after it is closed: macOS never lets go of a library that has one. */
 static float rows[50][100];
 static unsigned char ready[50];
 if(!ready[row]){
  for(int j=0;j<100;j++)rows[row][j]=(float)pow(.5+(double)j*(double).005f,50./(row+1));
  ready[row]=1;
 }
 memcpy(out,rows[row],sizeof rows[row]);
 return 1;
}
/* The original reads adjacent track words as floats in file order. */
static void sr_suspension_easing_tail(const sr_track *track,int row,float tail[100])
{
 if(row<49){
  sr_easing_coefficients(row+1,tail);
  return;
 }
 memset(tail,0,100*sizeof *tail);
 memcpy(tail+14,track->spring_track_words,sizeof track->spring_track_words);
}
/* THE ORIGINAL'S FAULT: a damaged spring's index (55 to 143) goes past the row's hundred values, and past
 * the last row stands the track's data: at 114 its depth field, -50000, which as a float is no number.  The
 * wheel's height is then the lowest whole number there is, and the car is gone.  Corrected, what is no
 * number is the row's last one; every other word, harmless, stays as the original reads it. */
static void sr_suspension_easing_fix(float easing[200])
{
 for(int j=100;j<200;j++)if(!isfinite(easing[j]))easing[j]=easing[99];
}
/* Rally 3Dfx 0x246a8 and 0x2494c share the turn law. F3 uses a shorter
 * boom and a higher aim point. The original stores the eye in integer units. */
void sr_chase_step(sr_chase_pose *p,const sr_body *body,float top_speed,
                      const float easing[100],int far_view,int snap)
{
 const float distance=far_view?1300.f:1040.f;
 const double share=top_speed>0?(double)body->speed/top_speed:0;
 float direction=body->direction;
 if(direction>6.28318548f)direction-=6.28318548f;
 else if(direction<0)direction+=6.28318548f;
 const float lead=(float)(sr_angle_difference(body->angle[1],direction)*.3*share);
 const float yaw=sr_angle_difference(body->angle[1],lead);
 int index=(int)(95.-10.*share);
 if(index<0)index=0;
 if(index>99)index=99;
 if(snap){
  p->distance=distance;p->pitch=-.274f;p->yaw=yaw;p->roll=0;
 }else{
  p->distance=(float)(((double)p->distance-distance)*easing[80]+distance);
  p->pitch=sr_angle_ease(p->pitch,-.274f,easing[index]);
  p->yaw=sr_angle_ease(p->yaw,yaw,easing[index]);
  p->roll=sr_angle_ease(p->roll,0,easing[index]);
 }
 double height=trunc((double)body->position[1]+(far_view?200:240)-sin(p->pitch)*p->distance);
 p->position[1]=snap?(int)height:(int)((p->position[1]-height)*easing[60]+height);
 double reach=p->distance*cos(p->pitch);
 p->position[0]=(int)((double)body->position[0]-sin(p->yaw)*reach);
 p->position[2]=(int)((double)body->position[2]+cos(p->yaw)*reach);
}
int sr_model_read(const unsigned char *data,size_t size,sr_model *out)
{
 if(!data || !out || size<24)return 0;
 unsigned n=sr_le32(data+20);if(!n || n>16 || size<24+4*n)return 0;
 sr_model m={0};int have=0;
 const char *wheel[8]={"flx","fli","blx","rli","frx","fri","brx","rri"};
 for(unsigned i=0;i<n;i++) {
  size_t a=sr_le32(data+24+4*i);if(a>size || size-a<120)return 0;
  size_t pos=sr_le32(data+a+12);if(pos>size || size-pos<28)return 0;
  const char *name=(const char*)data+a+104;
  if(!memchr(name,0,16))return 0;
  for(int j=0;j<8;j++)if(!strcmp(name,wheel[j])) {
   int w=j/2;m.role[i]=(unsigned char)((j&1?0x20:0x10)+w);
   for(int k=0;k<3;k++)m.wheel[w][k]=(float)(int32_t)sr_le32(data+pos+16+4*k);
   have|=1<<w;
  }
  if(!strcmp(name,"MV_mauto") || !strcmp(name,"fauto") || !strcmp(name,"rauto") || !strcmp(name,"fai"))m.role[i]=1;
  if(!strcmp(name,"MV_mauto"))m.body_height=(int32_t)sr_le32(data+pos+20);
 }
 if(have!=15)return 0;
 m.width=abs((int)m.wheel[0][0]-(int)m.wheel[2][0]);m.length=abs((int)m.wheel[0][2]-(int)m.wheel[1][2]);
 if(m.width<1 || m.width>10000 || m.length<1 || m.length>10000)return 0;
 *out=m;return 1;
}
/* Typed TRACK_DATA metadata and six surface rows, using a private numeric locale. */
int sr_track_read(const char *text,size_t size,sr_track *out)
{
 if(!text || !out || size>131072)return 0;
 char *copy=malloc(size+1);if(!copy)return 0;memcpy(copy,text,size);copy[size]=0;
 char *line=copy,*section=NULL;
 while(line && *line){char *end=strchr(line,'\n');if(end)*end=0;char *p=line;while(isspace((unsigned char)*p))p++;
  if(!strncmp(p,"TRACK_DATA",10) && (!p[10] || isspace((unsigned char)p[10]))){section=end?end+1:NULL;break;}line=end?end+1:NULL;}
 if(!section){free(copy);return 0;}
 sr_track t={0};int at=0,ended=0;float values[68];char kinds[68];
 char *p=section;
 while(*p && !ended){if(isspace((unsigned char)*p)){p++;continue;}if(*p=='*'){while(*p && *p!='\n')p++;continue;}
  char *token=p;while(*p && !isspace((unsigned char)*p) && *p!='*')p++;char saved=*p;*p=0;
  if(!strcmp(token,"END_LIST")){ended=1;break;}
  if(at>=68 || (token[0]!='d' && token[0]!='f'))break;
  if(token[0]=='d'){char *end;long v=strtol(token+1,&end,10);if(*end || v< -1000000 || v>1000000)break;values[at]=(float)v;}
  else if(!sr_decimal_read(token+1,strlen(token+1),values+at))break;
  kinds[at++]=token[0];*p=saved;if(!saved)break;
 }
 int ok=ended && at==68;
 if(ok){for(int i=0;i<14;i++)if(kinds[i]!='d')ok=0;
  for(unsigned i=0;i<sizeof t.spring_track_words/sizeof t.spring_track_words[0];i++){
   if(kinds[i]=='d')t.spring_track_words[i]=(uint32_t)(int32_t)values[i];
   else memcpy(t.spring_track_words+i,values+i,sizeof(float));
  }
  for(int i=0;i<3;i++){t.gearing[i]=(int)values[11+i];if(t.gearing[i]<0 || t.gearing[i]>4)ok=0;}
  for(int i=14;i<68;i+=9){int id=(int)values[i];if(kinds[i]!='d' || kinds[i+1]!='f' || kinds[i+2]!='f' || kinds[i+3]!='f' || kinds[i+4]!='d')ok=0;
   if(id== -1)continue;if(id<0 || id>=SR_SURFACES){ok=0;continue;}
   for(int k=0;k<3;k++)t.surface[id].grip[k]=values[i+1+k];t.surface[id].roughness=(int)values[i+4];t.surface[id].smoke=(int)values[i+5];t.surface[id].dispersion=(int)values[i+6];t.surface[id].rolling_sound=(int)values[i+7];t.surface[id].skid_sound=(int)values[i+8];
  }
 }
 free(copy);if(!ok)return 0;*out=t;return 1;
}
/* 0x1b094 publishes the four integer contact anchors when geometry is rebuilt.
 * A later terrain query reads the swept corners without moving these anchors. */
static int sr_update_body_corners(sr_drive *r)
{
 if(!sr_body_corners(&r->body))return 0;
 for(int i=0;i<4;i++){
  r->contact_position[i][0]=sr_trunc_i32(r->body.corner[i][0]);
  r->contact_position[i][1]=sr_trunc_i32(r->body.corner[i][2]);
 }
 return 1;
}

static int sr_read_contacts(sr_drive *r,const sr_world *w)
{
 sr_ground_sample sample[4]={0};sr_wheel_position pos[4];
 for(int i=0;i<4;i++) {
  pos[i]=(sr_wheel_position){r->body.corner[i][0],r->body.corner[i][1],r->body.corner[i][2]};
  sample[i].found=w->ground(w->user,0,sr_trunc_i32(pos[i].x),sr_trunc_i32(pos[i].y),&sample[i].height,sample[i].normal,&sample[i].kind);
  if(sample[i].found && (sample[i].kind<0 || sample[i].kind>=SR_SURFACES))return 0;
 }
 if(!sr_wheel_contacts(r->contact,pos,sample))return 0;
 for(int i=0;i<4;i++)r->body.ground_height[i]=r->contact[i].height;
 return 1;
}
int sr_drive_init(sr_drive *state,const sr_car_tuning *tuning,
                      const sr_track *track,const sr_model *model,
                      const sr_world *world,int x,int z,float heading)
{
 if(!state || !tuning || !track || !model || !world || !world->ground || !world->nearest ||
    !isfinite(heading) || fabs((double)heading)>100 || model->width<1 || model->length<1)return 0;
 sr_drive r={0};r.tuning=*tuning;r.track=*track;r.model=*model;
 r.body.width=model->width;r.body.length=model->length;r.body.position[0]=x;r.body.position[2]=z;r.body.angle[1]=heading;
 int height=0,normal[3],kind=0;if(!world->ground(world->user,0,x,z,&height,normal,&kind))return 0;
 r.body.position[1]=height;r.smoke_detail=2;r.grip=1;r.right_way=1;r.engine.gear=0;r.suspension.grounded=1;r.damage_factor=1;
 for(int i=0;i<4;i++)r.damage_state.spring_rate[i]=tuning->spring[i];
 if(!sr_update_body_corners(&r) || !sr_read_contacts(&r,world))return 0;
 /* 0x272a8 initializes untuned ride height/travel, settles once at the
  * menu's 20 ms step, zeros the vertical speeds, copies the previous frame,
  * and only then applies the selected setup (0x14388). */
 sr_suspension_input initial={.step=.02f,.softness=0};initial.top_speed=tuning->spec.top_speed;
 sr_easing_coefficients(49,initial.easing);sr_suspension_easing_tail(track,49,initial.easing+100);
 for(int i=0;i<4;i++) {
  sr_spring*spring=r.suspension.wheel+i;spring->rest=(float)tuning->spec.ride_height;spring->travel=(float)tuning->spec.extension;spring->length=spring->rest;spring->touching=1;
  spring->height=r.contact[i].height+(int)spring->rest;spring->corner_height=(float)spring->height;
  r.body.corner[i][1]=(float)spring->height;r.body.wheel_height[i]=spring->height;r.body.ground_height[i]=r.contact[i].height;
  initial.previous_contact[i]=1;
 }
 if(!sr_suspension_step(&r.suspension,r.contact,&initial))return 0;
 r.body.position[1]=r.suspension.body_height;
 for(int i=0;i<4;i++){sr_spring*spring=r.suspension.wheel+i;spring->vertical_speed=0;r.body.corner[i][1]=spring->corner_height;r.body.wheel_height[i]=spring->height;spring->rest=spring->travel=tuning->extension[i];}
 r.right_way=0;r.body.previous_heading=r.body.angle[1];memcpy(r.body.previous_position,r.body.position,sizeof r.body.position);
 memcpy(r.body.previous_corner,r.body.corner,sizeof r.body.corner);memcpy(r.previous_angle,r.body.angle,sizeof r.previous_angle);
 if(!sr_body_motion(&r.body,.02f) || !sr_read_contacts(&r,world))return 0;
 *state=r;return 1;
}
/* 0x157c4 points directly into the body at 1.0, otherwise it takes a
 * snapshot. The wheel records are copied as-is before interpolating the body. */
void sr_drive_publish_pose(sr_drive *d,float fraction)
{
 d->using_display_pose=fraction!=1.f;
 if(!d->using_display_pose)return;
 const sr_body *b=&d->body;
 for(int k=0;k<3;k++){
  double distance=(double)b->position[k]-b->previous_position[k];
  d->display_pose.position[k]=sr_trunc_i32(b->previous_position[k]+distance*fraction);
  float delta=sr_physics_difference(d->physics,b->angle[k],d->previous_angle[k]);
  d->display_pose.angle[k]=(float)((double)d->previous_angle[k]+(double)delta*fraction);
 }
 for(int w=0;w<2;w++){
  int rear=1+2*w;
  d->display_rear_wheels[w][0]=d->contact_position[rear][0];
  d->display_rear_wheels[w][1]=b->wheel_height[rear];
  d->display_rear_wheels[w][2]=d->contact_position[rear][1];
 }
}
int sr_drive_stage_sampled(sr_drive *state,const sr_world *world,
                      const sr_car_input *input,float combined,int kind,float step,float raw_step,int stage,sr_drive_frame *frame)
{
 if(!frame || stage<0 || stage>4 || !state || !world || !world->ground || !world->nearest || !input || !isfinite(step) || step<=0 || step>.2f ||
    !isfinite(raw_step) || raw_step<0 || raw_step>.3f || !isfinite(combined) || fabs((double)combined)>1 || (unsigned)kind>SR_STEER_BUTTONS)return 0;
 sr_drive r=*state;sr_body *b=&r.body;float ease[100];
 if(stage==0){r.clock=(float)((double)r.clock+raw_step);if(raw_step>0)frame->elapsed=raw_step;}
 if(!isfinite(input->accelerator) || input->accelerator<0 || input->accelerator>1 || !isfinite(input->brake) || input->brake<0 || input->brake>1)return 0;
 sr_car_input sampled=*input;
 int throttle=(int)(input->accelerator*1023.f+.5f),brake=(int)(input->brake*1023.f+.5f);
 sampled.accelerator=(float)((double)throttle*(double)(float)(1.f/1023.f));
 sampled.brake=(float)((double)brake*(double)(float)(1.f/1023.f));
 int rate=sr_easing_row(step);
 sr_easing_coefficients(rate,ease);
 if(stage==0) {
 r.previous_speed=b->speed;
 memcpy(r.previous_angle,b->angle,sizeof r.previous_angle);
 memcpy(b->previous_position,b->position,sizeof b->position);b->previous_heading=b->angle[1];
 memcpy(b->previous_corner,b->corner,sizeof b->corner);memcpy(b->previous_velocity,b->velocity,sizeof b->velocity);
 for(int i=0;i<4;i++)frame->previous_contact[i]=r.contact[i].touching;
 double grip=0;int rough=0;
 for(int i=0;i<4;i++){int kind=r.contact[i].kind;if(kind<0 || kind>=SR_SURFACES)return 0;grip+=r.track.surface[kind].grip[r.tuning.tyre];rough+=r.track.surface[kind].roughness;}
 float base=(float)(grip*.25),roughness=(float)((double)rough*.25-(4.-r.tuning.spring_average));
 /* STARTL 0x19630 uses half the player's roughness correction for
  * opponents. Attract cars also take the uncontrolled-driver branch. */
 double soft=r.ai_driver?.05:.1;
 float hold=roughness<=0?(float)((double)roughness*soft+base):(float)((double)base-roughness*(2.*soft));
 float lateral=0;
 if(((r.body.slip*r.steering.requested>=0 && fabs((double)r.body.slip)>=.01) ||
     fabs((double)r.steering.requested)<=r.tuning.spec.max_steer*.1) && r.suspension.grounded>=1) {
  lateral=(float)(fabs(cos((double)b->slip))-(double).7f);
  if(lateral>0){float share=(float)((double)b->speed/r.tuning.spec.top_speed);if(share>1)share=1;lateral=(float)((double)hold*r.tuning.spec.alignment*share*lateral);}else lateral=0;
 }
 const int order[4]={2,0,3,1};double sum=0;
 for(int k=0;k<4;k++) {
  int i=order[k],kind=r.contact[i].kind;sr_tyre_input in={0};sr_tyre_state result;
  in.step=step;in.angle=i==0 || i==2?(float)((double)b->angle[1]+r.steering.angle):b->angle[1];
  memcpy(in.velocity,b->velocity[i],sizeof in.velocity);memcpy(in.normal,r.contact[i].normal,sizeof in.normal);
  memcpy(in.position,b->corner[i],sizeof in.position);memcpy(in.previous,b->previous_corner[i],sizeof in.previous);
  in.wheel_speed=r.engine.wheel_speed;in.heading=b->angle[1];in.front_brake=r.engine.front_brake;in.rear_brake=r.engine.rear_brake;
  in.accelerator=r.engine.accelerator;in.side_slip=lateral;in.damage=r.damage_state.wheel[i];in.wheel_grip=r.tuning.spec.wheel_grip[i];
  in.surface_grip=r.track.surface[kind].grip[r.tuning.tyre];in.grip=r.tuning.spec.grip;in.drive_share=r.tuning.spec.drive_share[i];
  in.rpm=r.engine.rpm;in.max_rpm=r.tuning.spec.max_rpm;in.grounded=r.suspension.grounded;in.reverse_easing=ease[10];
  in.wheel=i;in.gear=r.engine.gear;in.automatic=r.tuning.spec.automatic;
  if(!sr_tyre_step_versioned(&result,&in,r.physics))return 0;memcpy(b->corner[i],result.position,sizeof result.position);
  r.wheel_skid[i]=result.skid;
  sum+=result.error;
  /* 0x198e3 keeps the fourth sum in ST(0) for the grip calculation. */
  if(k<3 || r.physics==SR_PHYSICS_OSR_5_7)sum=(float)sum;
 }
 r.grip=(float)(1.-(double)sum*.25/((double)r.tuning.spec.top_speed*111.));
 frame->audio.tyre=sr_tyre_cue(r.grip,r.suspension.grounded,b->speed,&r.track.surface[r.contact[2].kind]);
 if(r.suspension.grounded>0){
  sr_smoke_input smoke={.speed=b->speed,.seed=r.effect_ticks_valid?r.effect_ticks:(uint32_t)(r.clock*100),.force=r.grip<.93,.detail=r.smoke_detail,.carried=r.smoke_carried};
  memcpy(smoke.position,r.using_display_pose?r.display_pose.position:b->position,sizeof smoke.position);
  for(int i=0;i<2;i++){int wheel=i*2,rear=wheel+1;smoke.flags[i]=r.track.surface[r.contact[wheel].kind].smoke;smoke.dispersion[i]=r.track.surface[r.contact[wheel].kind].dispersion;
   smoke.world[i][0]=r.contact_position[rear][0];smoke.world[i][1]=b->wheel_height[rear];smoke.world[i][2]=r.contact_position[rear][1];
   if(r.using_display_pose)memcpy(smoke.world[i],r.display_rear_wheels[i],sizeof smoke.world[i]);
   smoke.relative[i][0]=(int)r.model.wheel[rear][0];smoke.relative[i][2]=(int)r.model.wheel[rear][2];}
  if(!sr_smoke_emit(&r.smoke,&smoke,frame->elapsed))return 0;
 }
 if(!sr_body_angles_versioned(b,ease[5],r.physics==SR_PHYSICS_OSR_5_7) || !sr_update_body_corners(&r))return 0;
 /* 0x19b46 samples the road once after the tyres. A retry's extra
  * wall-only pass uses the direction already stored in the car record. */
 float road[7]={0};
 world->nearest(world->user,0,b->position[0],b->position[2],road);
 r.road_heading=road[0];
 }
 if(stage==1) {
 sr_wall_sample walls[4]={0};
 for(int i=0;i<4;i++) {
  int h=0,n[3],kind=0,x=sr_trunc_i32(b->corner[i][0]),z=sr_trunc_i32(b->corner[i][2]);
  walls[i].outside=!world->ground(world->user,1,x,z,&h,n,&kind);
  if(walls[i].outside){float rec[7]={0};walls[i].valid=world->nearest(world->user,1,x,z,rec);walls[i].x=(int)rec[1];walls[i].y=(int)rec[2];walls[i].angle=rec[0];}
  r.wall.vertical_speed[i]=r.suspension.wheel[i].vertical_speed;
 }
 sr_wall_input wallin={b->speed,r.tuning.spec.top_speed,b->slip,r.steering.requested,r.tuning.spec.max_steer,r.road_heading,r.right_way,r.ai_driver};
 if(!sr_wall_step_versioned(&r.wall,b,walls,&wallin,r.physics) || !sr_read_contacts(&r,world))return 0;
 if(r.wall.touching){r.collisions++;r.collision_time=1;}
 if(r.wall.damage_side>=0 && r.damage_factor>0 &&
    !sr_damage_apply(&r.damage_state,r.wall.damage_side,r.wall.wheel,r.wall.damage_share,r.wall.impact,r.damage_factor))return 0;
 }
 if(stage==2) {
 if(r.wall.spin) {
  float difference=sr_physics_difference(r.physics,r.wall.spin_target,b->angle[1]);
  if(difference*r.wall.spin<0 || r.wall.spin*r.steering.requested<0)r.wall.spin=0;
  else b->angle[1]=sr_angle_ease(b->angle[1],(float)((double)r.wall.spin_target+r.wall.spin*.1),ease[87]);
 }
 /* Original 0x19b68 rebuilds geometry after wall/spin correction, before
  * suspension. The earlier world-query refresh must preserve swept corners. */
 if(!sr_update_body_corners(&r))return 0;
 sr_suspension_input spring={0};spring.step=step;spring.speed=b->speed;spring.top_speed=r.tuning.spec.top_speed;
 spring.softness=r.tuning.spring_average;spring.slip=b->slip;
 spring.suppress_upward=r.contact_hit || r.wall.touching;
 memcpy(spring.easing,ease,sizeof ease);
 sr_suspension_easing_tail(&r.track,rate,spring.easing+100);
 if(r.damage_fix)sr_suspension_easing_fix(spring.easing);
 const int masks[6]={0,15,31,63,127,3};
 for(int i=0;i<4;i++) {
  int kind=r.contact[i].kind,roughlevel=r.track.surface[kind].roughness;
  if(roughlevel<0 || roughlevel>5)return 0;
  spring.rough_mask[i]=masks[roughlevel];spring.rough_phase[i]=(int32_t)((uint32_t)r.contact_position[i][0]+(uint32_t)r.contact_position[i][1]);
  spring.skid_height[i]=r.wheel_skid[i];spring.previous_contact[i]=frame->previous_contact[i];spring.spring_rate[i]=r.damage_state.spring_rate[i];
  r.suspension.wheel[i].vertical_speed=r.wall.vertical_speed[i];r.suspension.wheel[i].corner_height=b->corner[i][1];
 }
 float previous_grounded=r.suspension.grounded;
 if(!sr_suspension_step(&r.suspension,r.contact,&spring))return 0;
 frame->audio.landed=previous_grounded==0 && r.suspension.grounded!=0;
 b->position[1]=r.suspension.body_height;
 for(int i=0;i<4;i++){b->corner[i][1]=r.suspension.wheel[i].corner_height;b->wheel_height[i]=r.suspension.wheel[i].height;b->ground_height[i]=r.contact[i].height;}
 if(!sr_body_motion_physics(b,step,r.physics))return 0;
 if(r.wall.touching) {
  double a=(double)r.wall.angle+(double)1.57079637f*2.;
  float sn=(float)sin(a),cs=(float)-cos(a);
  float factor=(float)((double)b->speed/r.tuning.spec.top_speed-.5);
  if(factor>0)for(int i=0;i<4;i++) {
   float *v=b->velocity[i];float dot=(float)((double)v[0]*sn+(double)v[2]*cs+(double)v[1]*0.f);
   double x=(double)sn*dot;float z=(float)((double)cs*dot);double scale=(double)factor*.8+.6;
   v[0]=(float)((double)x*scale);v[1]=0;v[2]=(float)((double)z*scale);
  }
 }
 if(r.wall.spin)for(int k=0;k<3;k++) {
  float s01=(float)((double)b->velocity[0][k]+b->velocity[1][k]);
  float s012=(float)((double)s01+b->velocity[2][k]);
  float mean=(float)(((double)s012+b->velocity[3][k])*.25);
  for(int i=0;i<4;i++)b->velocity[i][k]=mean;
 }
 /* 0x19b68 updates the wrong-way clock on every body pass, including
  * a collision retry. Only the filtered step is shortened for the retry. */
 float difference=sr_physics_difference(r.physics,b->angle[1],r.road_heading);
 r.right_way=fabs((double)difference)<1.570796370506286?fminf(1.f,r.right_way+frame->elapsed):fmaxf(-1.f,r.right_way-frame->elapsed);
 if(!sr_lean_step(&r.lean,&r.suspension,b->speed,r.previous_speed,b->slip,step,r.collision_time,b->width,b->length,r.contact_hit || r.wall.touching,ease))return 0;
 }
 if(stage==3 || stage==4) {
 r.collision_time=fmaxf(0,r.collision_time-raw_step);
 const int *origin=r.using_display_pose?r.display_pose.position:b->position;
 const float *angle=r.using_display_pose?r.display_pose.angle:b->angle;
 for(int i=0;i<SR_SMOKE_PER_CAR;i++){
  sr_smoke_puff *p=&r.smoke.puff[i];
  if(p->active && !sr_smoke_position(p->position,p,origin,angle[1],angle[0],r.smoke_carried))return 0;
 }
 if(!sr_smoke_step(&r.smoke,step))return 0;
 /* 0x157c4 presents both axles before 0x15628 advances engine speed.
  * The mesh angle is periodic, but the original float phase accumulates. */
 const double rolling_speed=(double)b->speed*cos((double)b->slip);
 float axle_ratio[2];
 for(int axle=0;axle<2;axle++) {
  const double speed=r.tuning.spec.drive_share[2+axle]<.2
                     ?rolling_speed:r.engine.wheel_speed;
  const float ratio=(float)(speed/r.tuning.spec.top_speed);
  axle_ratio[axle]=ratio;
  const float rotation=ratio*3.14159274f;
  r.wheel_rotation[axle]-=rotation;
  r.wheel_rotation[axle+2]-=rotation;
 }
 const float target=(float)(3.14159274f/((double)r.tuning.spec.max_steer*4.)*r.steering.requested);
 r.shown_steer=sr_angle_ease(r.shown_steer,target,ease[80]);
 const int front_drive=r.tuning.spec.drive_share[2]>.8;
 const int rear_drive=r.tuning.spec.drive_share[3]>.8;
 const unsigned blurred=fabs(axle_ratio[front_drive?0:1])>.29?0x400u:0;
 const unsigned other_blurred=(front_drive || rear_drive) &&
                              fabs(axle_ratio[front_drive?1:0])>.29?0x8000u:0;
 r.shown_look=(r.damage_state.look & ~0x180000u) | blurred | other_blurred;
 if(r.contact[2].kind==11)r.shown_look|=0x80000u;
 if(r.engine.front_brake+r.engine.rear_brake!=0)r.shown_look|=0x200u;
 sr_engine_feedback feedback={b->speed,b->slip,r.grip,r.damage_state.engine,r.suspension.grounded,r.speed_penalty,r.physics==SR_PHYSICS_OSR_5_7?0:r.cpu_handicap};
 if(!sr_engine_step(&r.engine,&r.tuning,&feedback,&sampled,step,raw_step,r.clock>3))return 0;
 if(stage==3) {
 if(!sr_car_pedals(&r.engine,&r.tuning,&sampled))return 0;
 sr_steering_input steering={combined,.8f,ease[(int)(21.f-r.tuning.spring_average*5.f)],kind,0};
 if(!sr_steering_step(&r.steering,&r.engine,&r.tuning,&feedback,&steering))return 0;
 }
 r.frames++;
 }
 *state=r;return 1;
}

int sr_drive_stage(sr_drive *state,const sr_world *world,
                      const sr_car_input *input,float steer,int analog,float step,float raw_step,int stage,sr_drive_frame *frame)
{
 if(!isfinite(steer) || fabsf(steer)>1)return 0;
 float combined=analog?(int)(steer*1023.f)*.0009765625f:
                     (steer>.3f?-1023:steer<-.3f?1023:0)*.0009765625f;
 return sr_drive_stage_sampled(state,world,input,combined,analog?SR_STEER_AXIS:SR_STEER_KEYS,step,raw_step,stage,frame);
}

int sr_drive_step(sr_drive *state,const sr_world *world,const sr_car_input *input,float steer,int analog,float step,float raw_step)
{
 if(!state)return 0;sr_drive next=*state;sr_drive_frame frame={0};
 for(int stage=0;stage<4;stage++)if(!sr_drive_stage(&next,world,input,steer,analog,step,raw_step,stage,&frame))return 0;
 *state=next;return 1;
}

int sr_damage_factors_read(const char *text,size_t size,float factors[3])
{
 if(!text || !factors || size>131072)return 0;
 char *copy=malloc(size+1);if(!copy)return 0;memcpy(copy,text,size);copy[size]=0;
 char *line=copy,*section=NULL;
 while(line && *line){char *end=strchr(line,'\n');if(end)*end=0;char*p=line;while(isspace((unsigned char)*p))p++;
  if(!strncmp(p,"DAMAGES",7) && (!p[7] || isspace((unsigned char)p[7]))){section=end?end+1:NULL;break;}line=end?end+1:NULL;}
 if(!section){free(copy);return 0;}
 float values[3];int count=0,ended=0;char*p=section;
 while(*p){if(isspace((unsigned char)*p)){p++;continue;}if(*p=='*'){while(*p && *p!='\n')p++;continue;}
  char*token=p;while(*p && !isspace((unsigned char)*p) && *p!='*')p++;size_t n=(size_t)(p-token);
  if(n==8 && !memcmp(token,"END_LIST",8)){ended=1;break;}
  if(count>=3 || n<2 || token[0]!='f' || !sr_decimal_read(token+1,n-1,values+count) || values[count]<0 || values[count]>100)break;count++;
 }
 free(copy);if(!ended || count!=3)return 0;memcpy(factors,values,sizeof values);return 1;
}

int sr_smoke_emit(sr_smoke*state,const sr_smoke_input*in,float elapsed)
{
 if(!state || !in || !isfinite(elapsed) || elapsed<0 || elapsed>.3f || !isfinite(state->clock) || !isfinite(in->speed))return 0;
 sr_smoke copy=*state,*s=&copy;
 for(int i=0;i<2;i++)if(in->dispersion[i]<0 || in->dispersion[i]>65535)return 0;
 if(in->detail!=2)return 1;
 if(s->clock<.05){s->clock=(float)((double)s->clock+elapsed);*state=copy;return 1;}s->clock=0;
 for(int wheel=0;wheel<2;wheel++){
  int flags=in->flags[wheel],kind=flags&3,spread=in->dispersion[wheel];if(spread<0 || spread>65535)return 0;
  if(!in->force && (!(flags&4) || in->speed<=20))continue;if(kind!=1 && kind!=2)continue;
  for(int i=(kind-1)*8;i<kind*8;i++)if(!s->puff[i].active){
   sr_smoke_puff*p=s->puff+i;int sign=(int)(((unsigned)spread*2)&in->seed)-spread,dx=(in->position[0]&7)*sign,dz=(in->position[2]&7)*sign;
   const int *anchor=in->carried?in->relative[wheel]:in->world[wheel];
   p->active=1;
   p->phase=0;
   p->stored[0]=sr_add_i32(anchor[0],dx);
   p->stored[2]=sr_add_i32(anchor[2],dz);
   /* 0x1ceb4 writes only X/Z. Y survives until a world-space emission. */
   if(!in->carried)p->stored[1]=anchor[1];
   break;
  }
 }
 *state=copy;return 1;
}
int sr_smoke_step(sr_smoke*state,float step)
{
 if(!state || !isfinite(step) || step<0 || step>.2f)return 0;sr_smoke copy=*state,*s=&copy;float advance=(float)((double)step*1.5f);
 for(int i=0;i<16;i++)if(s->puff[i].active){sr_smoke_puff*p=s->puff+i;if(p->phase<0 || p->phase>=65536)return 0;p->phase=(int)((double)advance*65535.f+p->phase);if(p->phase>=65536){p->phase-=65536;p->active=0;}}
 *state=copy;return 1;
}
int sr_smoke_position(int out[3],const sr_smoke_puff*p,const int position[3],float heading,float pitch,int carried)
{
 if(!out || !p || !position || !isfinite(heading) || !isfinite(pitch))return 0;
 if(!carried){memcpy(out,p->stored,sizeof p->stored);return 1;}
 double c=cos(-(double)heading),s=sin(-(double)heading);
 int x=sr_trunc_i32((double)p->stored[2]*s+(double)p->stored[0]*c);
 int z=sr_trunc_i32((double)p->stored[2]*c-(double)p->stored[0]*s);
 c=cos((double)pitch);s=sin((double)pitch);
 out[0]=sr_add_i32(x,position[0]);
 out[1]=sr_add_i32(sr_trunc_i32(-z*s),position[1]);
 out[2]=sr_add_i32(sr_trunc_i32((double)z*c),position[2]);
 return 1;
}

/* Rally adapter for the body-load service shared with Screamer 2. */
unsigned sr_model_angle_index(float radians)
{
 double ticks=(double)radians*1024.*.31830987334251404f;
 return (unsigned)sr_trunc_i32(ticks)&0x7ff;
}

float sr_model_angle(float radians)
{
 return sr_model_angle_index(radians)*(3.14159265358979323846f/1024.f);
}

/* STARTL 0x103d8 converts wheel spin followed by steering into the
 * engine's Euler order. It perturbs all three angles at a singularity. */
static void sr_spinning_wheel(unsigned spin, unsigned steer, int angles[3])
{
 const double tick = 3.14159274101257324219 / 1024.;
 const float x = (float)(spin * tick);
 const float y = (float)(steer * tick);
 float pitch_sin, yaw_cos, yaw_sin, roll_cos, roll_sin, divisor, determinant;
 for (int pass = 0; pass <= 1; pass++) {
  const double offset = pass * .002;
  const double sin_x = sin(x + offset), cos_x = cos(x + offset);
  const double sx = pass ? sin_x : (float)sin_x, cx = (float)cos_x;
  const double sin_y = sin(y + offset);
  const double sy = pass ? sin_y : (float)sin_y, cy = (float)cos(y + offset);
  const double sz = (float)sin(offset), cz = (float)cos(offset);
  pitch_sin = (float)(-cx * sy * sz - sx * cz);
  yaw_cos = (float)((pass ? cos_x : cx) * cy);
  yaw_sin = (float)((pass ? (float)(-cx * sy) : -cx * sy) * cz + sx * sz);
  roll_cos = (float)(-sx * sy * sz + cx * cz);
  roll_sin = (float)(cy * sz);
  divisor = (float)((pass ? -sx * sy : (float)(-sx * sy)) * cz - cx * sz);
  determinant = (float)(-cy * sz * yaw_cos - (double)roll_cos * pitch_sin * yaw_sin);
  if (fabs(determinant) >= .002) break;
 }
 const double ratio = (double)determinant / divisor;
 const float cosine = ratio < 0 ? 0.f : (float)sqrt(ratio);
 const double inv = 1. / cosine;
 const float cosines[3] = {cosine, (float)(yaw_cos * inv), (float)(roll_cos * inv)};
 const float signs[3] = {-pitch_sin, (float)(-yaw_sin * inv), (float)(roll_sin * inv)};
 for (int i = 0; i < 3; i++) {
  float radians = (float)acos(fmax(-1., fmin(1., cosines[i])));
  if (signs[i] < 0) radians = 6.28318548f - radians;
  angles[i] = sr_model_angle_index(radians);
 }
}

void sr_wheel_block_pose(int role, const float anchor[3], int bump, float spin, float steer, int angles[3], int origin[3])
{
 unsigned steering = (role & 1) ? 0 : sr_model_angle_index(steer);
 if (role & 0x10) {
  sr_spinning_wheel(sr_model_angle_index(spin), steering, angles);
 } else {
  angles[0] = 0;
  angles[1] = steering;
  angles[2] = 0;
 }
 for (int i = 0; i < 3; i++) origin[i] = (int)anchor[i];
 origin[1] -= bump;
}

int sr_lean_step(sr_lean*state,const sr_suspension*s,float speed,float previous,float slip,float step,float collision_time,int width,int length,int blocked,const float ease[100])
{
 if(!s)return 0;vehicle_lean_spring springs[4];for(int i=0;i<4;i++)springs[i]=(vehicle_lean_spring){s->wheel[i].rest,s->wheel[i].travel};
 return vehicle_lean_step(state,springs,speed,previous,slip,step,collision_time,width,length,blocked,ease);
}
