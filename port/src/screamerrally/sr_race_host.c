#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "engine/content_profile.h"
#include "engine/keys.h"
#include "engine/player_input.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/port.h"
#include "common/raster.h"
#include "common/sound.h"
#include "common/view.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_timing.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_camera.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_race_trackside.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_ai.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_sim_collision.h"
#include "screamerrally/sr_sim_competition.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_grid.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_sim_smoke.h"
#include "screamerrally/sr_sim_sparks.h"
#include "screamerrally/sr_sim_tables.h"
#include "screamerrally/sr_sound.h"
#include "screamerrally/sr_world.h"
#include "screamerrally/sr_world_path.h"

/* SDL host adapters only; the simulation itself is frontend-independent. */
rally_race_tables rally_tables;
rally_timing_hud rally_split_times;
float rally_wrong_way_time[RALLY_ENTRANTS];
static rally_world_map rally_loaded_world;
rally_instruments rally_dials[2];
rally_text_line rally_game_text[64];
FILE *rally_world_log;
static const rally_world rally_world_service;
rally_session rally_race_session;
int rally_session_on,rally_entrant_model[RALLY_ENTRANTS];
static int rally_prepare_vehicle(rally_drive*,const os_rally_paths*,int,int,int,int,float,int,int,const rally_choice*,int);
static FILE *rally_ai_trace;static unsigned rally_ai_trace_count;
static void rally_host_ai_observe(void*,const rally_drive*,const rally_ai_input*,const rally_ai_vehicle*,const rally_ai_vehicle*,int,const rally_ai_output*,float);
static FILE *rally_session_trace,*rally_input_record,*rally_input_replay;
static FILE *rally_competition_trace,*rally_track_trace;
static void rally_host_track_observe(void *file,unsigned frame,int car,const float position[3],
                                     float heading,float previous,int height,int split,const rally_path_cursor *c)
{
 fprintf((FILE *)file,"%u,%d,%.0f,%.0f,%.0f,%.9g,%.9g,%d,%d,%d,%d,%d,%.9g,%.9g,%.9g,%d,%d,%d,%d\n",
         frame,car,position[0],position[1],position[2],heading,previous,height,split,c->laps,
         c->node,c->half,c->share,c->progress,c->lateral,c->point[0],c->point[1],c->point[2],c->lap_delta);
}
static unsigned char *rally_path_bytes;
static rally_path_metrics rally_route_metrics;
static unsigned char *rally_sign_bytes;
rally_path rally_signs;
rally_direction rally_direction_state[2];
int rally_host_session(rally_drive *player,int track,int selected,const os_rally_paths*graphics)
{
 rally_path path;char name[128];size_t size;
 snprintf(name,sizeof name,"build/dec/MAP%d/MAP%dOPP.SPL",track,track);
 free(rally_path_bytes);rally_path_bytes=rally_read_content(name,&size);
 if(!rally_path_bytes || !rally_path_read(rally_path_bytes,size,&path) || !rally_path_measure(&path,&rally_route_metrics))return 0;
 snprintf(name,sizeof name,"build/dec/MAP%d/MAP%dDIR.SPL",track,track);
 free(rally_sign_bytes);rally_sign_bytes=rally_read_content(name,&size);
 if(!rally_sign_bytes || !rally_path_read(rally_sign_bytes,size,&rally_signs))return 0;
 memset(rally_direction_state,0,sizeof rally_direction_state);
 rally_split_times=(rally_timing_hud){0};
 memset(rally_wrong_way_time,0,sizeof rally_wrong_way_time);
 rally_drive cars[RALLY_ENTRANTS];int count=getenv("OS_RALLY_ENTRANTS")?atoi(getenv("OS_RALLY_ENTRANTS")):6;
 if(count<1 || count>RALLY_ENTRANTS)return 0;
 int ui=rally_ui && rally_ui->from_menu;
 int mode=ui && rally_ui->race.mode==RALLY_CHAMPIONSHIP?0:ui && rally_ui->race.mode>=RALLY_TIME_ATTACK?2:1;
 int league=ui?rally_ui->profile.championship.league:0;
 int fifth=ui?rally_ui->roster_fifth:0;
 int difficulty=getenv("OS_DIFF")?atoi(getenv("OS_DIFF")):2;
 if(ui && rally_ui->dos_replay.count)memcpy(rally_entrant_model,rally_ui->dos_replay.models,sizeof rally_entrant_model);
 else if(ui && rally_ui->battle_active)memcpy(rally_entrant_model,rally_ui->battle.models,sizeof rally_ui->battle.models);
 else if(ui && rally_ui->attract){for(int i=0;i<count;i++)rally_entrant_model[i]=i%4;}
 else {
  /* 0x2b137 reads the menu difficulty for the optional fifth model. The
   * Time Attack race difficulty can still belong to the preceding mode. */
  int roster_difficulty=ui && mode==2?2-rally_ui->profile.choice.difficulty:2-difficulty;
  if(!rally_roster_models(rally_entrant_model,selected,mode,league,fifth,roster_difficulty))return 0;
 }
 rally_ui_reserve_replay();
 if(!rally_attack_plan(track,graphics))return 0;
 float x=(float)(int32_t)rally_ui_get32(path.bytes+12),z=(float)(int32_t)rally_ui_get32(path.bytes+16),road[7]={0};
 /* 0x272a8 samples the road direction at the first OPP anchor. The
  * cinematic camera spline does not determine the starting grid heading. */
 if(!rally_world_service.nearest(rally_world_service.user,0,(int)x,(int)z,road))return 0;float yaw=road[0];
 int laps=getenv("OS_RALLY_LAPS")?atoi(getenv("OS_RALLY_LAPS")):3;
 if(rally_attack.active){
  rally_drive ghost;os_rally_paths content=*graphics;int position[2];const rally_choice*c=&rally_attack.info.choice;
  snprintf(content.car,sizeof content.car,"%s/AUTO%d",graphics->cars,c->car+1);
  if(!rally_attack_position(position,x,z,yaw,rally_attack.info.start_side))return 0;
  if(!rally_prepare_vehicle(&ghost,&content,track,c->car,position[0],position[1],yaw,0,0,c,-1) || !rally_session_init(&rally_attack.session,&ghost,1,&path,&path,laps,&rally_world_service) || !rally_session_competition(&rally_attack.session,&rally_route_metrics,&rally_route_metrics,&rally_tables.competition,c->difficulty,4))return 0;
  rally_attack.session.car[0].physics=rally_private_physics(rally_attack.info.version);
  rally_attack.session.rules.entrants=2;
  if(rally_attack_validate(&rally_world_service)){
   rally_attack.ready=1;
  }else{
   fprintf(stderr,"Rally ghost: incompatible state, file preserved\n");
   rally_attack.active=0;
   rally_attack.preserve_existing=1;
   rally_ui->race_side=1;
  }
 }
 for(int i=0;i<count;i++) {
  int position[2];if(ui && rally_ui->race.mode==RALLY_TIME_ATTACK){if(!rally_attack_position(position,x,z,yaw,rally_ui->race_side))return 0;}else if(!rally_grid_position(position,x,z,yaw,count-1-i))return 0;
  if(!i) {
   if(!rally_drive_init(cars,&player->tuning,&player->track,&player->model,&rally_world_service,position[0],position[1],yaw))return 0;
   cars[0].damage_factor=player->damage_factor;
   cars[0].ai_driver=player->ai_driver;
  } else {
   os_rally_paths content=*graphics;snprintf(content.car,sizeof content.car,"%s/AUTO%d",graphics->cars,rally_entrant_model[i]+1);
   int local_second=ui && rally_ui->battle_active && i==1;
   rally_choice settings;
   if(ui){
    settings=rally_ui->race;
    if(local_second){settings.car=rally_entrant_model[i];settings.automatic=rally_ui->battle.automatic[1];}
   }
   int arcade_ai=mode==1 && !(ui && (rally_ui->attract || rally_ui->battle_active));
   /* 0x27806 selects the specification by team and model. 0x28514
    * passes each entrant's own six setup values to the constructor. */
   if(!rally_prepare_vehicle(cars+i,&content,track,rally_entrant_model[i],position[0],position[1],yaw,local_second?2:1,
                             arcade_ai,ui?&settings:NULL,i))return 0;
  }
 }
 for(int i=0;i<count;i++)cars[i].smoke_detail=g_detail>=2?2:g_detail;
 *player=cars[0];
 unsigned split=ui && rally_ui->battle_active?RALLY_RACE_SPLIT_SCREEN:0;
 rally_session_on=rally_session_init_mode(&rally_race_session,cars,count,&path,&path,laps,split,&rally_world_service);
 if(rally_session_on) {
  if(rally_ui)rally_race_session.seed=rally_ui->random_state;
  unsigned flags=ui?rally_ui->race.mode==RALLY_ARCADE?1:rally_ui->race.mode==RALLY_CHAMPIONSHIP?2:rally_ui->race.mode==RALLY_TIME_ATTACK?4:8:1;
  if(split)flags=split;
  if(ui && rally_ui->attract)flags=RALLY_MODE_ATTRACT;
  rally_session_on=rally_session_competition(&rally_race_session,&rally_route_metrics,&rally_route_metrics ,&rally_tables.competition,difficulty,flags);
  if(flags==4)rally_race_session.rules.entrants=2;
 }
 /* The DOS race descriptor takes the selected length even in Time Attack.
  * The loading screen and the results page have their own total-time rule. */
 if(rally_session_on && ui && !split && !rally_ui->attract && rally_ui->race.mode!=RALLY_FREE_DRIVING){
  int length=rally_lap_slot(rally_ui->profile.choice.laps);
  rally_score_row best_lap,best_total;
  if(rally_score_read(&rally_ui->profile.scores,rally_score_group(mode,track-1,length,1),0,&best_lap))
   rally_race_session.rules.lap_record=best_lap.time;
  if(rally_score_read(&rally_ui->profile.scores,rally_score_length_group(mode,track-1,length),0,&best_total))
   rally_race_session.rules.race_record=best_total.time;
 }
 if(rally_session_on && ui && rally_ui->dos_replay.count){
  rally_race_session.rules.lap_record=rally_ui->dos_replay.lap_record;
  rally_race_session.rules.race_record=rally_ui->dos_replay.race_record;
  memcpy(rally_race_session.rules.split_record,rally_ui->dos_replay.split_record,sizeof rally_race_session.rules.split_record);
 }
 if(rally_session_on)rally_ui_record_race(&rally_race_session,rally_entrant_model);
 if(rally_session_on && (rally_race_session.rules.mode&RALLY_RACE_FREE))
  rally_sector_reset(&rally_split_times,rally_race_session.rules.split_record[0]);
 if(rally_session_on && getenv("OS_RALLY_GRID_TRACE")){
  printf("Rally race distance: laps=%d\n",rally_race_session.rules.target_laps);
  int ghost=rally_attack.active && rally_attack.ready;
  for(int i=0;i<count+ghost;i++){
   const rally_body *body=i<count?&rally_race_session.car[i].body:&rally_attack.session.car[0].body;
   int model=i==count?rally_attack.info.choice.car:rally_entrant_model[i];
   printf("Rally grid: track=%d mode=%u entrant=%d ghost=%d x=%d z=%d heading=%.9g model=%d skill=%d damage=%.6g\n",
          track,rally_race_session.mode,i,i==count,body->position[0],body->position[2],body->angle[1],model,difficulty,
          i<count?rally_race_session.car[i].damage_factor:rally_attack.session.car[0].damage_factor);
  }
 }
 if(rally_session_on && getenv("OS_RALLY_TRACK_TRACE")){
  rally_track_trace=fopen(getenv("OS_RALLY_TRACK_TRACE"),"w");
  if(!rally_track_trace)return 0;
  rally_race_session.track_observer=rally_host_track_observe;
  rally_race_session.track_observer_user=rally_track_trace;
 }
 if(rally_session_on && getenv("OS_RALLY_AI_TRACE")){
  rally_ai_trace=fopen(getenv("OS_RALLY_AI_TRACE"),"wb");if(!rally_ai_trace)return 0;rally_ai_trace_count=0;
  uint32_t sizes[4]={sizeof(rally_drive),sizeof(rally_ai_input),sizeof(rally_ai_vehicle),sizeof(rally_ai_output)+sizeof(float)};
  if(fwrite("RLYAI002",1,8,rally_ai_trace)!=8 || fwrite(sizes,4,4,rally_ai_trace)!=4)return 0;
  rally_race_session.ai_observer=rally_host_ai_observe;
 }
 return rally_session_on;
}

static void rally_host_ai_observe(void*user,const rally_drive*d,const rally_ai_input*input,const rally_ai_vehicle*before,const rally_ai_vehicle*after,int count,const rally_ai_output*out,float wheel)
{
 (void)user;if(!rally_ai_trace || rally_ai_trace_count>=6000 || rally_race_session.frames%25)return;
 uint32_t n=(uint32_t)count;
 if(fwrite(&n,4,1,rally_ai_trace)!=1 || fwrite(d,sizeof *d,1,rally_ai_trace)!=1 || fwrite(input,sizeof *input,1,rally_ai_trace)!=1 || fwrite(before,sizeof *before,RALLY_ENTRANTS,rally_ai_trace)!=RALLY_ENTRANTS || fwrite(after,sizeof *after,RALLY_ENTRANTS,rally_ai_trace)!=RALLY_ENTRANTS || fwrite(out,sizeof *out,1,rally_ai_trace)!=1 || fwrite(&wheel,sizeof wheel,1,rally_ai_trace)!=1){fprintf(stderr,"Rally AI trace: write failed\n");return;}
 rally_ai_trace_count++;
}
static unsigned rally_world_frame;
static unsigned char *rally_read_bytes(const char *name,size_t *size,size_t limit)
{
 FILE *f=os_fopen(name,"rb");if(!f)return NULL;
 if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long n=ftell(f);
 if(n<1 || (uintmax_t)n>limit || fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
 unsigned char *p=malloc((size_t)n+1);
 if(!p){fclose(f);return NULL;}
 if(fread(p,1,(size_t)n,f)!=(size_t)n){free(p);fclose(f);return NULL;}
 fclose(f);p[n]=0;*size=(size_t)n;return p;
}
unsigned char *rally_read_content(const char *name,size_t *size)
{
 return rally_read_bytes(name,size,1024*1024);
}
int rally_load_local_text(const char *path, rally_text_line *lines, int capacity)
{
 FILE *stream=fopen(path,"rb");
 if(!stream)return 0;
 int count=rally_read_local_lines(stream,lines,capacity);
 fclose(stream);
 return count;
}
int rally_load_world(const os_rally_paths *paths)
{
 char path[256];
 size_t mmp_size=0,unr_size=0;
 snprintf(path,sizeof path,"%s/%s.MMP",paths->graphics,paths->geometry);
 unsigned char *mmp=rally_read_bytes(path,&mmp_size,SIZE_MAX-1);
 snprintf(path,sizeof path,"%s/%s.UNR",paths->graphics,paths->geometry);
 unsigned char *unr=rally_read_bytes(path,&unr_size,SIZE_MAX-1);
 if(rally_world_map_init(&rally_loaded_world,(rally_world_bytes){mmp,mmp_size},
                         (rally_world_bytes){unr,unr_size}))return 1;
 free(mmp);free(unr);
 return 0;
}
static int rally_world_ground(void *context,int only,int x,int z,int *height,int normal[3],int *kind)
{
 *height=0;normal[0]=normal[1]=normal[2]=0;*kind=0;
 int found=rally_map_ground(context,only,x,z,height,normal,kind);
 if(rally_world_log)fprintf(rally_world_log,"%u,1,%d,%d,%d,%d,%d,%d,%d,%d,%d,0,0,0,0,0,0,0\n",rally_world_frame,only,x,z,found,*height,normal[0],normal[1],normal[2],*kind);
 return found;
}
static int rally_world_nearest(void *context,int walls,int x,int z,float record[7])
{
 memset(record,0,7*sizeof *record);int found=rally_map_nearest(context,walls,x,z,record);
 if(rally_world_log)fprintf(rally_world_log,"%u,2,%d,%d,%d,%d,0,0,0,0,0,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",rally_world_frame,walls,x,z,found,record[0],record[1],record[2],record[3],record[4],record[5],record[6]);
 return found;
}
static const rally_world rally_world_service={&rally_loaded_world,rally_world_ground,rally_world_nearest};
int rally_load_race_tables(void)
{
 size_t car_size=0,dash_size=0,misc_size=0;
 char *cars=(char *)rally_read_content("build/dec/GAME/CARS.DTR",&car_size);
 char *dash=(char *)rally_read_content("build/dec/GAME/CRUSC.DTR",&dash_size);
 char *misc=(char *)rally_read_content("build/dec/GAME/MISC.DTR",&misc_size);
 int loaded=rally_race_tables_read(&rally_tables,cars,car_size,dash,dash_size,misc,misc_size);
 free(cars);
 free(dash);
 free(misc);
 return loaded;
}
static int rally_prepare_vehicle(rally_drive *drive,const os_rally_paths *paths,int track,int car,int x,int z,float heading,int controller,int mode,const rally_choice*choice,int entrant)
{
 size_t size=0;unsigned char *data;
 char file[256];snprintf(file,sizeof file,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);
 data=rally_read_content(file,&size);rally_track terrain;
 if(!data)return 0;int ok=rally_track_read((const char*)data,size,&terrain);free(data);if(!ok)return 0;
 snprintf(file,sizeof file,"%s.3DX",paths->car);data=rally_read_content(file,&size);rally_model model;
 if(!data)return 0;ok=rally_model_read(data,size,&model);free(data);if(!ok)return 0;
 int ai=controller==1;
 if(controller==0){controls_init(NULL);controls_menu_mode(0);controls_start_back(OS_KEY_SPACE,OS_KEY_ESCAPE);}
 controls_state controls;
 int player=controller==2;
 controls_read(player,&g_player[player],&controls);
 rally_car_setup setup={2,2,-1,2,2,2};rally_car_tuning tuning;int team=0;
 if(entrant>=0 && choice && rally_ui && rally_ui->dos_replay.count){
  const unsigned char *row=rally_ui->dos_replay.header+360+44*entrant;
  setup=rally_dos_entrant_setup(row);team=rally_dos_word(row);
 }
 else if(choice){
  if(!ai){setup=choice->setup;team=choice->team;}
  else if(entrant>0 && choice->mode==RALLY_CHAMPIONSHIP && !rally_ui->replaying){
   const unsigned char *prior=rally_ui->settings_initialized?rally_ui->last_settings+16:NULL;
   setup=rally_dos_ranked_setup(&rally_ui->profile,choice,entrant,prior);
  }
 }
 if((unsigned)team>=4 || (unsigned)car>=5)return 0;
 rally_car_spec selected=rally_tables.cars[team*5+car];
 rally_car_spec *spec=&selected;
 if(ai)spec->automatic=1;
 else if(choice)spec->automatic=choice->automatic;
 if(!ai && rally_ui && rally_ui->dos_replay.count)controls.steer_analog=rally_ui->dos_replay.steering_kind==RALLY_STEER_AXIS;
 if(!ai && rally_attack.active && choice==&rally_attack.info.choice && !rally_ui->private_ghost)
  controls.steer_analog=rally_ui->dos_ghost.steering_kind==RALLY_STEER_AXIS;
 if(getenv("OS_RALLY_GRID_TRACE") && choice)
  printf("Rally constructor: mode=%d entrant=%d automatic=%d setup=%d,%d,%d,%d,%d,%d team=%d\n",
         choice->mode,entrant<0?0:entrant,spec->automatic,setup.steering,setup.gearing,setup.tyre,
         setup.front_spring,setup.rear_spring,setup.brake_balance,team);
 if(!(ai?rally_car_tune_ai(&tuning,spec,&setup,track-1,terrain.gearing,mode):rally_car_tune(&tuning,spec,&setup,track-1,terrain.gearing,!controls.steer_analog)))return 0;
 if(!rally_drive_init(drive,&tuning,&terrain,&model,&rally_world_service,x,z,heading))return 0;
 drive->ai_driver=ai;
 int level=choice?choice->difficulty:getenv("OS_DIFF")?atoi(getenv("OS_DIFF")):2;
 if(level<0 || level>2)return 0;drive->damage_factor=choice && choice->disable_damage?0:rally_tables.damage[level];return 1;
}
int rally_prepare_drive(rally_drive*d,const os_rally_paths*p,int t,int c,const camera*point){return rally_prepare_vehicle(d,p,t,c,(int)point->x,(int)point->y,point->yaw+1.57079637f,rally_ui && rally_ui->attract,0,rally_ui && rally_ui->from_menu?&rally_ui->race:NULL,-1);}
rally_host_camera rally_second_camera,rally_rear_camera;
int rally_mirror_on;

int rally_host_load_cameras(rally_host_camera *camera,int track)
{
 char path[96];
 snprintf(path,sizeof path,"build/dec/MAP%d/CAMERAS%d.MCM",track,track);
 size_t bytes=0;
 unsigned char *data=rally_read_content(path,&bytes);
 rally_trackside *c=&camera->trackside;
 _Static_assert(sizeof(rally_trackside_row)==32,"Original camera row");
 int ok=0;
 if(data && bytes>=4){
  unsigned count=rally_ui_get32(data);
  if(count && count<=80 && bytes==4+count*32){
   memcpy(c->rows,data+4,count*32);
   c->count=(int)count;c->index=-1;ok=1;
   for(unsigned i=0;i<count;i++)if((unsigned)c->rows[i].kind>4)ok=0;
  }
 }
 free(data);
 return ok;
}
void rally_host_camera_update(rally_host_camera *chase,const rally_drive *drive,int snap,float step)
{
 if(rally_session_on && step>0)
  rally_easing_coefficients(rally_easing_row(step),chase->easing);
 if(rally_session_on)drive=&rally_race_session.car[chase->trackside.followed];
 const int *position=drive->using_display_pose?drive->display_pose.position:drive->body.position;
 const float *angles=drive->using_display_pose?drive->display_pose.angle:drive->body.angle;
 chase->previous=chase->current;
 if(chase->view==1){
  rally_trackside *c=&chase->trackside;
  if((rally_race_session.mode&RALLY_MODE_ATTRACT) &&
     rally_trackside_request(rally_race_session.clock,rally_race_session.time.elapsed))c->advance=1;
  int row=rally_trackside_nearest(c,position);
  if(row<0)return;
  int changed=row!=c->index;
  if(changed && c->advance){
   c->followed=(c->followed+1)%rally_race_session.count;
   drive=&rally_race_session.car[c->followed];
   position=drive->using_display_pose?drive->display_pose.position:drive->body.position;
   angles=drive->using_display_pose?drive->display_pose.angle:drive->body.angle;
   c->index=-1;row=rally_trackside_nearest(c,position);c->advance=0;
   if(row<0)return;
  }
  c->index=row;
  rally_trackside_pose(&chase->current,&c->rows[row],position,drive->body.speed,step,changed,c->orbit);
  if(changed)chase->previous=chase->current;
 }else if(chase->view==2 || chase->view==4 || chase->view==5) {
  rally_camera_input input={.height_offset=drive->suspension.mean_length+drive->model.body_height,
   .along=drive->tuning.spec.camera_back,.up=drive->tuning.spec.camera_height,
   .lean={drive->lean.pitch,0,drive->lean.roll}};
  memcpy(input.position,position,sizeof input.position);
  memcpy(input.angle,angles,sizeof input.angle);
  rally_camera_pose pose={.angle={chase->current.pitch,chase->current.yaw,chase->current.roll}};
  memcpy(pose.position,chase->current.position,sizeof pose.position);
  if(chase->view!=4)rally_camera_in_car(&pose,&input,chase->view==5);
  else rally_camera_attached(&pose,&input,chase->easing,snap,0);
  memcpy(chase->current.position,pose.position,sizeof pose.position);
  chase->current.pitch=pose.angle[0];chase->current.yaw=pose.angle[1];chase->current.roll=pose.angle[2];
 } else {
  rally_body target=drive->body;
  memcpy(target.position,position,sizeof target.position);
  memcpy(target.angle,angles,sizeof target.angle);
  rally_chase_step(&chase->current,&target,drive->tuning.spec.top_speed,chase->easing,chase->far_view,snap);
 }
 /* 0x12b01..0x12b47 runs on each camera, including both Battle views. */
 if(chase->view!=chase->previous_view || chase->trackside.followed!=chase->previous_target ||
    (chase->view==1 && chase->trackside.index!=chase->previous_row))
  rally_audio_reset_distances();
 chase->previous_view=chase->view;
 chase->previous_target=chase->trackside.followed;
 chase->previous_row=chase->trackside.index;
 if(snap)chase->previous=chase->current;
 if(getenv("OS_RALLY_CAMERA_LOG")){fprintf(stdout,"Rally camera: view=%d snap=%d eye=%d,%d,%d angle=%.9g,%.9g,%.9g body=%d,%d,%d height=%d lean=%.9g,%.9g bodyangle=%.9g,%.9g,%.9g offset=%d,%d target=%d row=%d\n",
  chase->view,snap,chase->current.position[0],chase->current.position[1],chase->current.position[2],chase->current.pitch,chase->current.yaw,chase->current.roll,
  position[0],position[1],position[2],drive->suspension.mean_length+drive->model.body_height,drive->lean.pitch,drive->lean.roll,
  angles[0],angles[1],angles[2],drive->tuning.spec.camera_back,drive->tuning.spec.camera_height,chase->trackside.followed,chase->trackside.index);
  fflush(stdout);
 }
}
int rally_host_tick(rally_drive *drive,rally_host_camera *chase,int automatic,FILE *trace,unsigned ticks,int defer_camera,uint32_t effect_ticks)
{
 controls_state c={0};controls_read(0,&g_player[0],&c);
 if(automatic){c.throttle=1;c.steer=0;}
 if(getenv("OS_RALLY_STEER"))c.steer=(float)atof(getenv("OS_RALLY_STEER"));
 if(getenv("OS_RALLY_BRAKE"))c.brake=(float)atof(getenv("OS_RALLY_BRAKE"));
 rally_car_input input={c.throttle,c.brake,c.up_held,c.down_held};
 int pilot=(rally_session_on && (rally_race_session.mode&RALLY_MODE_ATTRACT)) || automatic || getenv("OS_RALLY_AUTOPILOT")!=NULL;
 if(rally_session_on && getenv("OS_RALLY_REPLAY")) {
  if(!rally_input_replay)rally_input_replay=fopen(getenv("OS_RALLY_REPLAY"),"r");
  unsigned frame;int up,down;
  if(!rally_input_replay || fscanf(rally_input_replay,"%u,%f,%f,%f,%d,%d,%d,%d\n",&frame,&input.accelerator,&input.brake,&c.steer,&c.steer_analog,&up,&down,&pilot)!=8 || frame!=rally_race_session.frames)return 0;
  input.gear_up=up;input.gear_down=down;
  if(!c.steer_analog){
   c.steer_switches[0]=c.steer>.3f;
   c.steer_switches[1]=c.steer<-.3f;

  }
 }
 if(rally_session_on && getenv("OS_RALLY_RECORD")) {
  if(!rally_input_record)rally_input_record=fopen(getenv("OS_RALLY_RECORD"),"w");
  if(!rally_input_record)return 0;
  fprintf(rally_input_record,"%u,%.9g,%.9g,%.9g,%d,%d,%d,%d\n",rally_race_session.frames,input.accelerator,input.brake,c.steer,c.steer_analog,input.gear_up,input.gear_down,pilot);
 }

 if(rally_session_on && !rally_ui_input(&input,&c.steer,&c.steer_analog,&pilot,rally_race_session.frames,&ticks))return 0;
 rally_world_frame=drive->frames;
 int ok;
 int free_driving=rally_session_on && (rally_race_session.rules.mode&RALLY_RACE_FREE);
 float previous_records[5];
 if(free_driving)memcpy(previous_records,rally_race_session.rules.split_record,sizeof previous_records);
 if(rally_session_on){
  /* 0x1ce96 and 0x1cfa6 read the first camera slot even in Battle. */
  for(int i=0;i<rally_race_session.count;i++){
   rally_drive *car=&rally_race_session.car[i];
   car->smoke_carried=chase->view==3 && chase->trackside.followed==i;
   car->effect_ticks=effect_ticks;
   car->effect_ticks_valid=1;
  }
  rally_attack_rank();
  rally_local_input players[2]={{input,c.steer,c.steer_analog,0}};
  int count=1;
  if(rally_race_session.mode&RALLY_RACE_SPLIT_SCREEN){
   controls_state p2;controls_read(1,&g_player[1],&p2);
   players[1]=(rally_local_input){{p2.throttle,p2.brake,p2.up_held,p2.down_held},p2.steer,p2.steer_analog,0};
   count=2;
  }
  const int32_t *recorded=NULL;
  if(!pilot && !(rally_ui && rally_ui->replaying) && !rally_input_replay &&
     !getenv("OS_RALLY_STEER") && !getenv("OS_RALLY_BRAKE")){
   for(int player=0;player<count;player++){
    int kind=g_player[player].sampled_kind_plus_one-1;
    if((unsigned)kind>RALLY_STEER_BUTTONS)continue;
    players[player].sampled_kind_plus_one=kind+1;
    if(kind!=RALLY_STEER_AXIS)players[player].steer=-players[player].steer;
    if(player==0)recorded=g_player[player].words;
   }
  }
  if(rally_ui && rally_ui->replaying && rally_ui->dos_replay.count)
   ok=rally_session_replay_tick(&rally_race_session,&rally_world_service,players,rally_ranked_cursor.sample.clock,rally_ui->dos_replay.steering_kind);
  else ok=rally_session_tick_players(&rally_race_session,&rally_world_service,players,count,pilot,ticks);
  if(ok)rally_ui_record_controls(&c,&input,pilot,rally_race_session.time,recorded);
  if(ok && rally_attack.ready && rally_attack.active){
   rally_attack.session.seed=rally_race_session.seed;
   ok=rally_attack_tick(&rally_world_service);
   if(ok)rally_race_session.seed=rally_attack.session.seed;
  }
  if(ok){
   if(rally_ui)rally_ui->random_state=rally_race_session.seed;
   *drive=rally_race_session.car[0];
   if(getenv("OS_RALLY_COMPETITION_TRACE")) {
    if(!rally_competition_trace)rally_competition_trace=fopen(getenv("OS_RALLY_COMPETITION_TRACE"),"w");
    if(!rally_competition_trace)return 0;
    for(int i=0;i<rally_race_session.count;i++) {
     const rally_competitor*c=rally_race_session.competitor+i;
     const rally_competitor*before=rally_race_session.competition_before+i;
     fprintf(rally_competition_trace,"%u,%.9g,%d,%.9g,%.9g,%u,%d,%.9g,%d,%.9g,%d\n",rally_race_session.frames,rally_race_session.clock,i,c->progress,c->distance,c->flags,c->controlled,c->handicap,c->place,before->handicap,before->place);
    }
   }
   if(getenv("OS_RALLY_SESSION_TRACE")) {
    if(!rally_session_trace){
     rally_session_trace=fopen(getenv("OS_RALLY_SESSION_TRACE"),"w");
#ifndef _WIN32
     struct stat st;
     if(rally_session_trace && fstat(fileno(rally_session_trace),&st)==0 && S_ISFIFO(st.st_mode))
      setvbuf(rally_session_trace,NULL,_IOLBF,0);
#endif
    }
    if(rally_session_trace)for(int i=0;i<rally_race_session.count;i++) {
     const rally_drive*d=rally_race_session.car+i;const rally_path_cursor*c=rally_race_session.cursor+i;
     fprintf(rally_session_trace,"%u,%d,%d,%d,%.8g,%.8g,%.8g,%d,%d,%.8g,%d,%d,%d\n",rally_race_session.frames,i,d->body.position[0],d->body.position[2],d->body.angle[1],d->steering.requested,d->body.speed,c->node,c->half,c->share,c->point[0],c->point[2],d->collisions);
    }
   }
  }}
 else ok=rally_drive_step(drive,&rally_world_service,&input,c.steer,c.steer_analog,.04f,.04f);
 if(!ok) {
  fprintf(stderr,"Rally physics: rejected frame %u at %d,%d speed %.6f\n",drive->frames,drive->body.position[0],drive->body.position[2],drive->body.speed);return 0;
 }
 /* 0x1575c publishes one rate for the whole scene from the followed
  * driver's third wheel, before the cameras advance to the next target. */
 const rally_drive *followed=rally_session_on?&rally_race_session.car[chase->trackside.followed]:drive;
 chase->reflection_rate=followed->contact[2].kind==11?.03f:.002f;
 if(rally_session_on){
  if(free_driving)rally_sector_event(&rally_split_times,rally_race_session.event,rally_race_session.timing,previous_records);
  for(int i=0;i<rally_race_session.count;i++)
   rally_timing_event(&rally_split_times,&rally_race_session.event[i],i);
 }
 /* STARTL 0x1ccf1..0x1cd6b switches each local finisher to the
  * trackside camera attached to that same car. */
 int split=rally_session_on && (rally_race_session.mode&RALLY_RACE_SPLIT_SCREEN);
 if(rally_session_on)rally_audio_tick(&chase->current,&rally_second_camera.current);
 for(int player=0;player<1+split;player++){
  rally_host_camera *cam=player?&rally_second_camera:chase;
  int finished=rally_session_on && (rally_race_session.event[player].events&RALLY_EVENT_FINISH);
  if(finished){
   cam->view=1;cam->far_view=0;cam->trackside.index=-1;cam->trackside.followed=player;
   if(g_s2_cond==1){g_fade_near=0;g_fade_far=27000;}
  }
  if(defer_camera)cam->snap_pending|=finished;
  else rally_host_camera_update(cam,player?&rally_race_session.car[player]:drive,finished,rally_race_session.time.step);
  if(finished && getenv("OS_RALLY_NAME_TRACE"))
   printf("Rally finish camera: frame=%u player=%d view=%d target=%d\n",
          rally_race_session.frames,player,cam->view,cam->trackside.followed);
 }
 /* Publish on the simulation tick that finished, so the recording and its
  * checksum cover the same inputs regardless of how often we present. */
 if(rally_session_on && !split && rally_ui && !rally_ui->attract && !rally_ui->replaying &&
    (rally_race_session.event[0].events & RALLY_EVENT_FINISH))
  rally_ui_finish(&rally_race_session);
 if(!defer_camera && rally_mirror_on && !split)rally_host_camera_update(&rally_rear_camera,drive,0,rally_race_session.time.step);
 if(trace)fprintf(trace,"%u,%d,%d,%d,%.9g,%.9g,%.9g,%d,%.9g,%d\n",drive->frames,drive->body.position[0],drive->body.position[1],drive->body.position[2],drive->body.angle[1],drive->body.speed,drive->engine.rpm,drive->engine.gear,drive->suspension.grounded,drive->collisions);
 return 1;
}
int rally_host_report(void)
{
 if(!rally_session_on)return 1;
 if(getenv("OS_RALLY_METRICS")) {
  FILE*f=fopen(getenv("OS_RALLY_METRICS"),"w");if(!f)return 0;int puffs[2]={0},walls=0;
  for(int car=0;car<rally_race_session.count;car++)for(int i=0;i<16;i++)if(rally_race_session.car[car].smoke.puff[i].active)puffs[i>=8]++;
  for(int i=0;i<rally_race_session.count;i++)walls+=rally_race_session.car[i].collisions;
  fprintf(f,"{\"frames\":%u,\"entrants\":%d,\"active_smoke\":%d,\"active_dust\":%d,\"pair_collisions\":%u,\"wall_contacts\":%d}\n",rally_race_session.frames,rally_race_session.count,puffs[0],puffs[1],rally_race_session.collisions,walls);
  if(fclose(f))return 0;
 }
 if(!getenv("OS_RALLY_STATE"))return 1;
 FILE*f=fopen(getenv("OS_RALLY_STATE"),"wb");if(!f)return 0;int ok=fwrite("RLYR3V02",1,8,f)==8;
 /* Developer fingerprint, not a public save format: omit borrowed path pointers. */
#define RALLY_REPORT(field) ok=ok && fwrite(&rally_race_session.field,sizeof rally_race_session.field,1,f)==1
 RALLY_REPORT(car);RALLY_REPORT(timing);RALLY_REPORT(cursor);RALLY_REPORT(rules);RALLY_REPORT(event);RALLY_REPORT(place);RALLY_REPORT(finish_place);RALLY_REPORT(finish_count);RALLY_REPORT(leader);RALLY_REPORT(seed);RALLY_REPORT(frames);RALLY_REPORT(collisions);RALLY_REPORT(count);RALLY_REPORT(clock);
 RALLY_REPORT(competition_on);RALLY_REPORT(difficulty);RALLY_REPORT(mode);RALLY_REPORT(competition_config);RALLY_REPORT(competitor);RALLY_REPORT(traffic_flags);RALLY_REPORT(impact);RALLY_REPORT(spark);
#undef RALLY_REPORT
 if(fclose(f))ok=0;return ok;
}
void rally_host_close(void)
{
 if(rally_public_record){
  fclose(rally_public_record);rally_public_record=NULL;
  char temporary[1200];rally_ui_replay_path(temporary,sizeof temporary,rally_ui->race.track,1);
  remove(temporary);
 }
 free(rally_attack.private_inputs);rally_attack.private_inputs=NULL;rally_attack.inputs=NULL;
 free(rally_record_storage);rally_record_storage=NULL;rally_storage_slots=0;
 rally_recording=(rally_dos_recording){0};rally_record_usable=0;
 rally_ranked_cursor=(rally_dos_cursor){0};
 if(rally_public_replay){fclose(rally_public_replay);rally_public_replay=NULL;}
 if(rally_ai_trace){fclose(rally_ai_trace);rally_ai_trace=NULL;}
 if(rally_input_record){fclose(rally_input_record);rally_input_record=NULL;}
 if(rally_input_replay){fclose(rally_input_replay);rally_input_replay=NULL;}
 if(rally_session_trace){fclose(rally_session_trace);rally_session_trace=NULL;}
 if(rally_track_trace){fclose(rally_track_trace);rally_track_trace=NULL;}
 if(rally_competition_trace){fclose(rally_competition_trace);rally_competition_trace=NULL;}
 if(rally_session_on){snd_close();rally_sound_on=0;}
}
