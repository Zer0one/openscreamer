#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "engine/state.h"
#include "engine/content_profile.h"
#include "engine/flow.h"
#include "engine/keys.h"
#include "engine/player_input.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/port.h"
#include "common/raster.h"
#include "common/rumble.h"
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
#include "host/settings.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_sim_angles.h"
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
sr_race_tables sr_tables;
sr_timing_hud sr_split_times;
float sr_wrong_way_time[SR_ENTRANTS];
static sr_world_map sr_loaded_world;
sr_instruments sr_dials[2];
sr_text_line sr_game_text[64];
FILE *sr_world_log;
static const sr_world sr_world_service;
sr_session sr_race_session;
int sr_session_on,sr_entrant_model[SR_ENTRANTS];
static int sr_prepare_vehicle(sr_drive*,const os_rally_paths*,int,int,int,int,float,int,int,const sr_choice*,int);
static FILE *sr_ai_trace;static unsigned sr_ai_trace_count;
static void sr_host_ai_observe(void*,const sr_drive*,const sr_ai_input*,const sr_ai_vehicle*,const sr_ai_vehicle*,int,const sr_ai_output*,const sr_drive*,const sr_race_car*);
static FILE *sr_session_trace,*sr_input_record,*sr_input_replay;
static FILE *sr_competition_trace,*sr_track_trace;
static void sr_host_track_observe(void *file,unsigned frame,int car,const float position[3],
                                     float heading,float previous,int height,int split,const sr_path_cursor *c)
{
 fprintf((FILE *)file,"%u,%d,%.0f,%.0f,%.0f,%.9g,%.9g,%d,%d,%d,%d,%d,%.9g,%.9g,%.9g,%d,%d,%d,%d\n",
         frame,car,position[0],position[1],position[2],heading,previous,height,split,c->laps,
         c->node,c->half,c->share,c->progress,c->lateral,c->point[0],c->point[1],c->point[2],c->lap_delta);
}
static unsigned char *sr_path_bytes;
static sr_path_metrics sr_route_metrics;
static unsigned char *sr_sign_bytes;
sr_path sr_signs;
sr_direction sr_direction_state[2];
int sr_host_session(sr_drive *player,int track,int selected,const os_rally_paths*graphics)
{
 sr_path path;char name[128];size_t size;
 snprintf(name,sizeof name,"build/dec/MAP%d/MAP%dOPP.SPL",track,track);
 free(sr_path_bytes);sr_path_bytes=sr_read_content(name,&size);
 if(!sr_path_bytes || !sr_path_read(sr_path_bytes,size,&path) || !sr_path_measure(&path,&sr_route_metrics))return 0;
 snprintf(name,sizeof name,"build/dec/MAP%d/MAP%dDIR.SPL",track,track);
 free(sr_sign_bytes);sr_sign_bytes=sr_read_content(name,&size);
 if(!sr_sign_bytes || !sr_path_read(sr_sign_bytes,size,&sr_signs))return 0;
 memset(sr_direction_state,0,sizeof sr_direction_state);
 sr_split_times=(sr_timing_hud){0};
 memset(sr_wrong_way_time,0,sizeof sr_wrong_way_time);
 sr_drive cars[SR_ENTRANTS];int count=sr_race_order_now()->entrants;
 if(count<1 || count>SR_ENTRANTS)return 0;
 int ui=sr_ui && sr_ui->order.from_menu;
 int mode=ui && sr_ui->order.choice.mode==SR_CHAMPIONSHIP?0:ui && sr_ui->order.choice.mode>=SR_TIME_ATTACK?2:1;
 const int linked=ui && sr_ui->link.racing,drivers=linked?sr_ui->link.players:1,own=linked?sr_ui->link.me:0;
 int league=ui?sr_ui_championship(sr_ui)->league:0;
 int fifth=ui?sr_ui->roster_fifth:0;
 int difficulty=sr_race_order_now()->choice.difficulty;
 if(ui && sr_ui->dos_replay.count)memcpy(sr_entrant_model,sr_ui->dos_replay.models,sizeof sr_entrant_model);
 else if(ui && sr_ui->battle_active)memcpy(sr_entrant_model,sr_ui->battle.models,sizeof sr_ui->battle.models);
 else if(linked)sr_link_roster(&sr_ui->link,sr_entrant_model);
 else if(ui && sr_ui->attract){for(int i=0;i<count;i++)sr_entrant_model[i]=i%4;}
 else {
  /* 0x2b137 reads the menu difficulty for the optional fifth model. The
   * Time Attack race difficulty can still belong to the preceding mode. */
  int roster_difficulty=ui && mode==2?2-sr_ui->profile.choice.difficulty:2-difficulty;
  if(!sr_roster_models(sr_entrant_model,selected,mode,league,fifth,roster_difficulty))return 0;
 }
 sr_ui_reserve_replay();
 if(!sr_attack_plan(track,graphics))return 0;
 float x=(float)(int32_t)sr_ui_get32(path.bytes+12),z=(float)(int32_t)sr_ui_get32(path.bytes+16),road[7]={0};
 /* 0x272a8 samples the road direction at the first OPP anchor. The
  * cinematic camera spline does not determine the starting grid heading. */
 if(!sr_world_service.nearest(sr_world_service.user,0,(int)x,(int)z,road))return 0;float yaw=road[0];
 int laps=sr_race_order_now()->choice.laps;
 if(sr_attack.active){
  sr_drive ghost;os_rally_paths content=*graphics;int position[2];const sr_choice*c=&sr_attack.info.choice;
  snprintf(content.car,sizeof content.car,"%s/AUTO%d",graphics->cars,c->car+1);
  if(!sr_attack_position(position,x,z,yaw,sr_attack.info.start_side))return 0;
  if(!sr_prepare_vehicle(&ghost,&content,track,c->car,position[0],position[1],yaw,0,0,c,-1) || !sr_session_init(&sr_attack.session,&ghost,1,&path,&path,laps,&sr_world_service) || !sr_session_competition(&sr_attack.session,&sr_route_metrics,&sr_route_metrics,&sr_tables.competition,c->difficulty,4))return 0;
  sr_attack.session.car[0].physics=sr_private_physics(sr_attack.info.version);
  sr_attack.session.car[0].damage_fix=sr_attack.info.damage_fix;
  sr_attack.session.rules.entrants=2;
  if(os_flow_loading() || sr_attack_validate(&sr_world_service)){     /* (a state's race begun again: proved when it was found) */
   sr_attack.ready=1;
  }else{
   fprintf(stderr,"Rally ghost: incompatible state, file preserved\n");
   sr_attack.active=0;
   sr_attack.preserve_existing=1;
   sr_ui->race_side=1;
  }
 }
 for(int i=0;i<count;i++) {
  int position[2];if(ui && sr_ui->order.choice.mode==SR_TIME_ATTACK){if(!sr_attack_position(position,x,z,yaw,sr_ui->race_side))return 0;}else if(!sr_grid_position(position,x,z,yaw,!linked?count-1-i:sr_ui->link.championship?sr_ui->link.league.slot[i]:i))return 0;   /* (0x280de: the linked start in their order, the leader ahead) */
  if(!i && !linked) {
   if(!sr_drive_init(cars,&player->tuning,&player->track,&player->model,&sr_world_service,position[0],position[1],yaw))return 0;
   cars[0].damage_factor=player->damage_factor;
   cars[0].ai_driver=player->ai_driver;
  } else {
   os_rally_paths content=*graphics;snprintf(content.car,sizeof content.car,"%s/AUTO%d",graphics->cars,sr_entrant_model[i]+1);
   int local_second=ui && sr_ui->battle_active && i==1;
   sr_choice settings;
   if(ui){
    settings=sr_ui->order.choice;
    if(local_second){settings.car=sr_entrant_model[i];settings.automatic=sr_ui->battle.automatic[1];}
    if(linked && i<drivers){
     const sr_link_player *who=&sr_ui->link.player[i];
     settings.car=who->model;settings.team=0;settings.automatic=who->automatic;settings.setup=who->setup;
    }
   }
   int arcade_ai=mode==1 && !(ui && (sr_ui->attract || sr_ui->battle_active));
   /* 0x27806 selects the specification by team and model. 0x28514
    * passes each entrant's own six setup values to the constructor. */
   if(!sr_prepare_vehicle(cars+i,&content,track,sr_entrant_model[i],position[0],position[1],yaw,linked && i<drivers?3:local_second?2:1,
                             arcade_ai,ui?&settings:NULL,i))return 0;
  }
 }
 /* (a replay has its own race's: the DOS file's here, the native one's in sr_ui_replay_begin.  Linked cars have no damage) */
 const int damage_fix=ui && sr_ui->dos_replay.count?sr_ui->dos_replay.damage_fix:damaged_car_fix();
 for(int i=0;i<count;i++){cars[i].smoke_detail=g_detail>=2?2:g_detail;cars[i].damage_fix=damage_fix;}
 *player=cars[own];
 unsigned split=ui && sr_ui->battle_active?SR_RACE_SPLIT_SCREEN:0;
 sr_session_on=sr_session_init_mode(&sr_race_session,cars,count,&path,&path,laps,split,&sr_world_service);
 if(sr_session_on) {
  if(linked){sr_race_session.players=drivers;sr_race_session.own=own;}
  if(sr_ui)sr_race_session.seed=sr_ui->random_state;
  unsigned flags=ui?sr_ui->order.choice.mode==SR_ARCADE?1:sr_ui->order.choice.mode==SR_CHAMPIONSHIP?2:sr_ui->order.choice.mode==SR_TIME_ATTACK?4:8:1;
  if(split)flags=split;
  if(linked)flags|=SR_RACE_LINKED;
  if(ui && sr_ui->attract)flags=SR_MODE_ATTRACT;
  sr_session_on=sr_session_competition(&sr_race_session,&sr_route_metrics,&sr_route_metrics ,&sr_tables.competition,difficulty,flags);
  if(flags==4)sr_race_session.rules.entrants=2;
 }
 /* The DOS race descriptor takes the selected length even in Time Attack.
  * The loading screen and the results page have their own total-time rule. */
 if(sr_session_on && ui && !split && !sr_ui->attract && sr_ui->order.choice.mode!=SR_FREE_DRIVING){
  int length=sr_lap_slot(linked?laps:sr_ui->profile.choice.laps);
  sr_score_row best_lap,best_total;
  if(sr_score_read(&sr_ui->profile.scores,sr_score_group(mode,track-1,length,1),0,&best_lap))
   sr_race_session.rules.lap_record=best_lap.time;
  if(sr_score_read(&sr_ui->profile.scores,sr_score_length_group(mode,track-1,length),0,&best_total))
   sr_race_session.rules.race_record=best_total.time;
 }
 if(sr_session_on && ui && sr_ui->dos_replay.count){
  sr_race_session.rules.lap_record=sr_ui->dos_replay.lap_record;
  sr_race_session.rules.race_record=sr_ui->dos_replay.race_record;
  memcpy(sr_race_session.rules.split_record,sr_ui->dos_replay.split_record,sizeof sr_race_session.rules.split_record);
 }
 if(sr_session_on)sr_ui_record_race(&sr_race_session,sr_entrant_model);
 if(sr_session_on && (sr_race_session.rules.mode&SR_RACE_FREE))
  sr_sector_reset(&sr_split_times,sr_race_session.rules.split_record[0]);
 if(sr_session_on && getenv("OS_RALLY_GRID_TRACE")){
  printf("Rally race distance: laps=%d\n",sr_race_session.rules.target_laps);
  int ghost=sr_attack.active && sr_attack.ready;
  for(int i=0;i<count+ghost;i++){
   const sr_body *body=i<count?&sr_race_session.car[i].body:&sr_attack.session.car[0].body;
   int model=i==count?sr_attack.info.choice.car:sr_entrant_model[i];
   printf("Rally grid: track=%d mode=%u entrant=%d ghost=%d x=%d z=%d heading=%.9g model=%d skill=%d damage=%.6g\n",
          track,sr_race_session.mode,i,i==count,body->position[0],body->position[2],body->angle[1],model,difficulty,
          i<count?sr_race_session.car[i].damage_factor:sr_attack.session.car[0].damage_factor);
  }
 }
 if(sr_session_on && getenv("OS_RALLY_TRACK_TRACE")){
  sr_track_trace=fopen(getenv("OS_RALLY_TRACK_TRACE"),"w");
  if(!sr_track_trace)return 0;
  sr_race_session.track_observer=sr_host_track_observe;
  sr_race_session.track_observer_user=sr_track_trace;
 }
 if(sr_session_on && getenv("OS_RALLY_AI_TRACE")){
  sr_ai_trace=fopen(getenv("OS_RALLY_AI_TRACE"),"wb");if(!sr_ai_trace)return 0;sr_ai_trace_count=0;
  uint32_t sizes[4]={sizeof(sr_drive),sizeof(sr_ai_input),sizeof(sr_ai_vehicle),sizeof(sr_ai_output)+2*sizeof(float)+sizeof(uint32_t)};
  if(fwrite("RLYAI003",1,8,sr_ai_trace)!=8 || fwrite(sizes,4,4,sr_ai_trace)!=4)return 0;
  sr_race_session.ai_observer=sr_host_ai_observe;
 }
 return sr_session_on;
}

static void sr_host_ai_observe(void*user,const sr_drive*d,const sr_ai_input*input,const sr_ai_vehicle*before,const sr_ai_vehicle*after,int count,const sr_ai_output*out,const sr_drive*driven,const sr_race_car*race)
{
 (void)user;if(!sr_ai_trace || sr_ai_trace_count>=6000 || sr_race_session.frames%25)return;
 uint32_t n=(uint32_t)count;
 /* the pedals the car is driven by and its finish, which takes them from the AI's (0x18174) */
 const uint32_t finished=race->flags&1;const float wheel=driven->steering.angle;
 sr_ai_output pedals=*out;pedals.accelerator=driven->engine.accelerator;pedals.handbrake=driven->engine.rear_brake;
 if(fwrite(&n,4,1,sr_ai_trace)!=1 || fwrite(d,sizeof *d,1,sr_ai_trace)!=1 || fwrite(input,sizeof *input,1,sr_ai_trace)!=1 || fwrite(before,sizeof *before,SR_ENTRANTS,sr_ai_trace)!=SR_ENTRANTS || fwrite(after,sizeof *after,SR_ENTRANTS,sr_ai_trace)!=SR_ENTRANTS || fwrite(&pedals,sizeof pedals,1,sr_ai_trace)!=1 || fwrite(&wheel,sizeof wheel,1,sr_ai_trace)!=1 ||
    fwrite(&finished,sizeof finished,1,sr_ai_trace)!=1 || fwrite(&race->finish_delay,sizeof race->finish_delay,1,sr_ai_trace)!=1){fprintf(stderr,"Rally AI trace: write failed\n");return;}
 sr_ai_trace_count++;
}
static unsigned sr_world_frame;
static unsigned char *sr_read_bytes(const char *name,size_t *size,size_t limit)
{
 FILE *f=os_fopen(name,"rb");if(!f)return NULL;
 if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long n=ftell(f);
 if(n<1 || (uintmax_t)n>limit || fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
 unsigned char *p=malloc((size_t)n+1);
 if(!p){fclose(f);return NULL;}
 if(fread(p,1,(size_t)n,f)!=(size_t)n){free(p);fclose(f);return NULL;}
 fclose(f);p[n]=0;*size=(size_t)n;return p;
}
unsigned char *sr_read_content(const char *name,size_t *size)
{
 return sr_read_bytes(name,size,1024*1024);
}
int sr_load_local_text(const char *path, sr_text_line *lines, int capacity)
{
 FILE *stream=fopen(path,"rb");
 if(!stream)return 0;
 int count=sr_read_local_lines(stream,lines,capacity);
 fclose(stream);
 return count;
}
int sr_load_world(const os_rally_paths *paths)
{
 char path[256];
 size_t mmp_size=0,unr_size=0;
 snprintf(path,sizeof path,"%s/%s.MMP",paths->graphics,paths->geometry);
 unsigned char *mmp=sr_read_bytes(path,&mmp_size,SIZE_MAX-1);
 snprintf(path,sizeof path,"%s/%s.UNR",paths->graphics,paths->geometry);
 unsigned char *unr=sr_read_bytes(path,&unr_size,SIZE_MAX-1);
 if(sr_world_map_init(&sr_loaded_world,(sr_world_bytes){mmp,mmp_size},
                         (sr_world_bytes){unr,unr_size}))return 1;
 free(mmp);free(unr);
 return 0;
}
static int sr_world_ground(void *context,int only,int x,int z,int *height,int normal[3],int *kind)
{
 *height=0;normal[0]=normal[1]=normal[2]=0;*kind=0;
 int found=sr_map_ground(context,only,x,z,height,normal,kind);
 if(sr_world_log)fprintf(sr_world_log,"%u,1,%d,%d,%d,%d,%d,%d,%d,%d,%d,0,0,0,0,0,0,0\n",sr_world_frame,only,x,z,found,*height,normal[0],normal[1],normal[2],*kind);
 return found;
}
static int sr_world_nearest(void *context,int walls,int x,int z,float record[7])
{
 memset(record,0,7*sizeof *record);int found=sr_map_nearest(context,walls,x,z,record);
 if(sr_world_log)fprintf(sr_world_log,"%u,2,%d,%d,%d,%d,0,0,0,0,0,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",sr_world_frame,walls,x,z,found,record[0],record[1],record[2],record[3],record[4],record[5],record[6]);
 return found;
}
static const sr_world sr_world_service={&sr_loaded_world,sr_world_ground,sr_world_nearest};
int sr_load_race_tables(void)
{
 size_t car_size=0,dash_size=0,misc_size=0;
 char *cars=(char *)sr_read_content("build/dec/GAME/CARS.DTR",&car_size);
 char *dash=(char *)sr_read_content("build/dec/GAME/CRUSC.DTR",&dash_size);
 char *misc=(char *)sr_read_content("build/dec/GAME/MISC.DTR",&misc_size);
 int loaded=sr_race_tables_read(&sr_tables,cars,car_size,dash,dash_size,misc,misc_size);
 free(cars);
 free(dash);
 free(misc);
 return loaded;
}
static int sr_prepare_vehicle(sr_drive *drive,const os_rally_paths *paths,int track,int car,int x,int z,float heading,int controller,int mode,const sr_choice*choice,int entrant)
{
 size_t size=0;unsigned char *data;
 char file[256];snprintf(file,sizeof file,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);
 data=sr_read_content(file,&size);sr_track terrain;
 if(!data)return 0;int ok=sr_track_read((const char*)data,size,&terrain);free(data);if(!ok)return 0;
 snprintf(file,sizeof file,"%s.3DX",paths->car);data=sr_read_content(file,&size);sr_model model;
 if(!data)return 0;ok=sr_model_read(data,size,&model);free(data);if(!ok)return 0;
 int ai=controller==1;
 if(controller==0){controls_init(NULL);controls_menu_mode(0);controls_start_back(OS_KEY_SPACE,OS_KEY_ESCAPE);}
 controls_state controls;
 int player=controller==2;
 controls_read(player,&g_player[player],&controls);
 if(controller==3)controls.steer_analog=sr_ui->link.player[entrant].steering;   /* (a player of the linked, this machine's too: all make the same car) */
 sr_car_setup setup={2,2,-1,2,2,2};sr_car_tuning tuning;int team=0;
 if(entrant>=0 && choice && sr_ui && sr_ui->dos_replay.count){
  const unsigned char *row=sr_ui->dos_replay.header+360+44*entrant;
  setup=sr_dos_entrant_setup(row);team=sr_dos_word(row);
 }
 else if(choice){
  if(!ai){setup=choice->setup;team=choice->team;}
  else if(entrant>0 && choice->mode==SR_CHAMPIONSHIP && !sr_ui->order.replay && !sr_ui->link.racing){
   const unsigned char *prior=sr_ui->settings_initialized?sr_ui->last_settings+16:NULL;
   setup=sr_dos_ranked_setup(&sr_ui->profile,choice,entrant,prior);
  }
 }
 if((unsigned)team>=4 || (unsigned)car>=5)return 0;
 sr_car_spec selected=sr_tables.cars[team*5+car];
 sr_car_spec *spec=&selected;
 if(ai)spec->automatic=1;
 else if(choice)spec->automatic=choice->automatic;
 if(!ai && sr_ui && sr_ui->dos_replay.count)controls.steer_analog=sr_ui->dos_replay.steering_kind==SR_STEER_AXIS;
 if(!ai && sr_attack.active && choice==&sr_attack.info.choice && !sr_ui->private_ghost)
  controls.steer_analog=sr_ui->dos_ghost.steering_kind==SR_STEER_AXIS;
 if(getenv("OS_RALLY_GRID_TRACE") && choice)
  printf("Rally constructor: mode=%d entrant=%d automatic=%d setup=%d,%d,%d,%d,%d,%d team=%d\n",
         choice->mode,entrant<0?0:entrant,spec->automatic,setup.steering,setup.gearing,setup.tyre,
         setup.front_spring,setup.rear_spring,setup.brake_balance,team);
 if(!(ai?sr_car_tune_ai(&tuning,spec,&setup,track-1,terrain.gearing,mode):sr_car_tune(&tuning,spec,&setup,track-1,terrain.gearing,!controls.steer_analog)))return 0;
 if(!sr_drive_init(drive,&tuning,&terrain,&model,&sr_world_service,x,z,heading))return 0;
 drive->ai_driver=ai;
 int level=choice?choice->difficulty:sr_race_order_now()->choice.difficulty;
 if(level<0 || level>2)return 0;drive->damage_factor=choice && choice->disable_damage?0:sr_tables.damage[level];return 1;
}
int sr_prepare_drive(sr_drive*d,const os_rally_paths*p,int t,int c,const camera*point){return sr_prepare_vehicle(d,p,t,c,(int)point->x,(int)point->y,point->yaw+1.57079637f,sr_ui && sr_ui->attract,0,sr_ui && sr_ui->order.from_menu?&sr_ui->order.choice:NULL,-1);}
sr_host_camera sr_second_camera,sr_rear_camera;
int sr_mirror_on;
int sr_turns;

int sr_host_load_cameras(sr_host_camera *camera,int track)
{
 char path[96];
 snprintf(path,sizeof path,"build/dec/MAP%d/CAMERAS%d.MCM",track,track);
 size_t bytes=0;
 unsigned char *data=sr_read_content(path,&bytes);
 sr_trackside *c=&camera->trackside;
 _Static_assert(sizeof(sr_trackside_row)==32,"Original camera row");
 int ok=0;
 if(data && bytes>=4){
  unsigned count=sr_ui_get32(data);
  if(count && count<=80 && bytes==4+count*32){
   memcpy(c->rows,data+4,count*32);
   c->count=(int)count;c->index=-1;ok=1;
   for(unsigned i=0;i<count;i++)if((unsigned)c->rows[i].kind>4)ok=0;
  }
 }
 free(data);
 return ok;
}
void sr_host_camera_update(sr_host_camera *chase,const sr_drive *drive,int snap,float step)
{
 if(sr_session_on && step>0)
  sr_easing_coefficients(sr_easing_row(step),chase->easing);
 if(sr_session_on)drive=&sr_race_session.car[chase->trackside.followed];
 const int *position=drive->using_display_pose?drive->display_pose.position:drive->body.position;
 const float *angles=drive->using_display_pose?drive->display_pose.angle:drive->body.angle;
 chase->previous=chase->current;
 if(chase->view==1){
  sr_trackside *c=&chase->trackside;
  if((sr_race_session.mode&SR_MODE_ATTRACT) &&
     sr_trackside_request(sr_race_session.clock,sr_race_session.time.elapsed))c->advance=1;
  int row=sr_trackside_nearest(c,position);
  if(row<0)return;
  int changed=row!=c->index;
  if(changed && c->advance){
   c->followed=(c->followed+1)%sr_race_session.count;
   drive=&sr_race_session.car[c->followed];
   position=drive->using_display_pose?drive->display_pose.position:drive->body.position;
   angles=drive->using_display_pose?drive->display_pose.angle:drive->body.angle;
   c->index=-1;row=sr_trackside_nearest(c,position);c->advance=0;
   if(row<0)return;
  }
  c->index=row;
  sr_trackside_pose(&chase->current,&c->rows[row],position,drive->body.speed,step,changed,c->orbit);
  if(changed)chase->previous=chase->current;
 }else if(chase->view==2 || chase->view==4 || chase->view==5) {
  sr_camera_input input={.height_offset=drive->suspension.mean_length+drive->model.body_height,
   .along=drive->tuning.spec.camera_back,.up=drive->tuning.spec.camera_height,
   .lean={drive->lean.pitch,0,drive->lean.roll}};
  memcpy(input.position,position,sizeof input.position);
  memcpy(input.angle,angles,sizeof input.angle);
  sr_camera_pose pose={.angle={chase->current.pitch,chase->current.yaw,chase->current.roll}};
  memcpy(pose.position,chase->current.position,sizeof pose.position);
  if(chase->view!=4)sr_camera_in_car(&pose,&input,chase->view==5);
  else sr_camera_attached(&pose,&input,chase->easing,snap,0);
  memcpy(chase->current.position,pose.position,sizeof pose.position);
  chase->current.pitch=pose.angle[0];chase->current.yaw=pose.angle[1];chase->current.roll=pose.angle[2];
 } else {
  sr_body target=drive->body;
  memcpy(target.position,position,sizeof target.position);
  memcpy(target.angle,angles,sizeof target.angle);
  sr_chase_step(&chase->current,&target,drive->tuning.spec.top_speed,chase->easing,chase->far_view,snap);
 }
 /* 0x12b01..0x12b47 runs on each camera, including both Battle views. */
 if(chase->view!=chase->previous_view || chase->trackside.followed!=chase->previous_target ||
    (chase->view==1 && chase->trackside.index!=chase->previous_row))
  sr_audio_reset_distances();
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
/* a player's controls; a mirrored picture (sr_turns) reverses the wheel here, so that the race and what
 * a replay or a linked machine is told of it are as with any other driving */
static void sr_host_controls(int player,controls_state *c)
{
 controls_read(player,&g_player[player],c);
 if(sr_turns&0x10)player_wheel_reversed(&g_player[player],c);
}
/* A check's driver: with OS_RALLY_ROBOT=<gas, 0..1>[,<frame>] this machine's player of a linked race
 * keeps to the road by itself, by the controls a player has, and leaves the race at that frame. */
static void sr_host_link_robot(sr_link_controls *out)
{
 const char *gas=getenv("OS_RALLY_ROBOT");
 if(!gas)return;
 const sr_session *s=&sr_race_session;
 const char *leave=strchr(gas,',');
 if(leave && s->frames==(unsigned)atoi(leave+1))host_post_key(OS_KEY_ESCAPE);
 const sr_drive *d=&s->car[s->own];
 sr_path_cursor target=s->cursor[s->own];
 out->accelerator=(float)atof(gas);out->brake=0;out->analog=1;out->kind=0;out->up=out->down=0;
 float pace;
 if(!sr_ai_lookahead(&pace,d->body.speed,s->clock,1) || !sr_path_forward(&s->path[0],&target,pace))return;
 const float x=(float)(target.point[0]-d->body.position[0]),z=(float)(target.point[2]-d->body.position[2]);
 const float turn=sr_physics_difference(d->physics,(float)atan2(x,-z),d->body.angle[1])*2.f/d->tuning.spec.max_steer;
 out->steer=turn>1.f?1.f:turn<-1.f?-1.f:turn;
 if(fabsf(turn)>1.5f && d->body.speed>35.f)out->accelerator=0;
}
/* This machine's player's controls for a frame of a linked race, as sr_host_tick takes them for a
 * race of one (the sign of a sampled axis, 0x16334, included). */
void sr_host_link_controls(sr_link_controls *out,unsigned ticks)
{
 controls_state c={0};
 sr_host_controls(0,&c);
 *out=(sr_link_controls){.frames=(int32_t)sr_race_session.frames,.ticks=(int32_t)ticks,.accelerator=c.throttle,.brake=c.brake,
                         .steer=c.steer,.up=c.up_held,.down=c.down_held,.analog=c.steer_analog};
 const int kind=g_player[0].sampled_kind_plus_one-1;
 if((unsigned)kind<=SR_STEER_BUTTONS){
  out->kind=kind+1;
  if(kind!=SR_STEER_AXIS)out->steer=-out->steer;
 }
 sr_host_link_robot(out);
}

/* THE RUMBLE (the port's own: common/rumble.c), after every step of the race, of each player's car. */
static int sr_player_car(int player){return player?player:sr_race_session.own;}
static void sr_rumble_step(void)
{
 const int split=(sr_race_session.mode&SR_RACE_SPLIT_SCREEN)!=0;
 for(int p=0;p<1+split;p++){
  const int n=sr_player_car(p);
  const sr_drive *car=&sr_race_session.car[n];
  rumble_feel f={.knock=sr_race_session.knock[n],.slip=car->grip,.speed=car->body.speed,
                 .x=car->body.position[0],.y=car->body.position[2]};
  for(int w=0;w<4;w++)if(car->contact[w].touching){
   f.down++;
   const sr_surface *ground=&car->track.surface[car->contact[w].kind];
   f.off+=rumble_off_road(ground->smoke,ground->rolling_sound);
  }
  rumble_car(p,&f,sr_race_session.time.elapsed);
 }
}
/* ... and once a picture: `driving` is 0 in a replay, the attract race and the pause */
void sr_rumble_show(int driving)
{
 const int split=sr_session_on && (sr_race_session.mode&SR_RACE_SPLIT_SCREEN);
 driving=driving && sr_session_on;
 rumble_show(driving && !(sr_race_session.timing[sr_player_car(0)].flags&3),
             driving && split && !(sr_race_session.timing[1].flags&3));
}
int sr_host_tick(sr_drive *drive,sr_host_camera *chase,int automatic,FILE *trace,unsigned ticks,int defer_camera,uint32_t effect_ticks)
{
 const int linked=sr_session_on && sr_race_session.players;
 controls_state c={0};if(!linked)sr_host_controls(0,&c);
 if(automatic){c.throttle=1;c.steer=0;}
 if(getenv("OS_RALLY_STEER"))c.steer=(float)atof(getenv("OS_RALLY_STEER"));
 if(getenv("OS_RALLY_BRAKE"))c.brake=(float)atof(getenv("OS_RALLY_BRAKE"));
 sr_car_input input={c.throttle,c.brake,c.up_held,c.down_held};
 int pilot=(sr_session_on && (sr_race_session.mode&SR_MODE_ATTRACT)) || automatic || getenv("OS_RALLY_AUTOPILOT")!=NULL;
 if(sr_session_on && getenv("OS_RALLY_REPLAY")) {
  if(!sr_input_replay)sr_input_replay=fopen(getenv("OS_RALLY_REPLAY"),"r");
  unsigned frame;int up,down;
  if(!sr_input_replay || fscanf(sr_input_replay,"%u,%f,%f,%f,%d,%d,%d,%d\n",&frame,&input.accelerator,&input.brake,&c.steer,&c.steer_analog,&up,&down,&pilot)!=8 || frame!=sr_race_session.frames)return 0;
  input.gear_up=up;input.gear_down=down;
  if(!c.steer_analog){
   c.steer_switches[0]=c.steer>.3f;
   c.steer_switches[1]=c.steer<-.3f;

  }
 }
 if(sr_session_on && getenv("OS_RALLY_RECORD")) {
  if(!sr_input_record)sr_input_record=fopen(getenv("OS_RALLY_RECORD"),"w");
  if(!sr_input_record)return 0;
  fprintf(sr_input_record,"%u,%.9g,%.9g,%.9g,%d,%d,%d,%d\n",sr_race_session.frames,input.accelerator,input.brake,c.steer,c.steer_analog,input.gear_up,input.gear_down,pilot);
 }

 if(sr_session_on && !sr_ui_input(&input,&c.steer,&c.steer_analog,&pilot,sr_race_session.frames,&ticks))return 0;
 sr_world_frame=drive->frames;
 int ok;
 int free_driving=sr_session_on && (sr_race_session.rules.mode&SR_RACE_FREE);
 float previous_records[5];
 if(free_driving)memcpy(previous_records,sr_race_session.rules.split_record,sizeof previous_records);
 if(sr_session_on){
  /* 0x1ce96 and 0x1cfa6 read the first camera slot even in Battle. */
  for(int i=0;i<sr_race_session.count;i++){
   sr_drive *car=&sr_race_session.car[i];
   car->smoke_carried=chase->view==3 && chase->trackside.followed==i;
   car->effect_ticks=effect_ticks;
   car->effect_ticks_valid=1;
  }
  sr_attack_rank();
  sr_local_input players[SR_ENTRANTS]={{input,c.steer,c.steer_analog,0}};
  int count=1;
  if(linked){
   const sr_link *l=&sr_ui->link;
   count=l->players;
   for(int i=0;i<count;i++){
    const sr_link_controls *now=&l->now[i];
    players[i]=(sr_local_input){{now->accelerator,now->brake,now->up,now->down},now->steer,now->analog,now->kind};
    if(l->gone>>i&1){players[i]=(sr_local_input){.pedals={0,1,0,0}};sr_race_session.timing[i].flags|=SR_CAR_LEFT;}
   }
  }
  if(sr_race_session.mode&SR_RACE_SPLIT_SCREEN){
   controls_state p2;sr_host_controls(1,&p2);
   players[1]=(sr_local_input){{p2.throttle,p2.brake,p2.up_held,p2.down_held},p2.steer,p2.steer_analog,0};
   count=2;
  }
  const int32_t *recorded=NULL;
  if(!linked && !pilot && !(sr_ui && sr_ui->order.replay) && !sr_input_replay &&
     !getenv("OS_RALLY_STEER") && !getenv("OS_RALLY_BRAKE")){
   for(int player=0;player<count;player++){
    int kind=g_player[player].sampled_kind_plus_one-1;
    if((unsigned)kind>SR_STEER_BUTTONS)continue;
    players[player].sampled_kind_plus_one=kind+1;
    if(kind!=SR_STEER_AXIS)players[player].steer=-players[player].steer;
    if(player==0)recorded=g_player[player].words;
   }
  }
  if(sr_ui && sr_ui->order.replay && sr_ui->dos_replay.count)
   ok=sr_session_replay_tick(&sr_race_session,&sr_world_service,players,sr_ranked_cursor.sample.clock,sr_ui->dos_replay.steering_kind);
  else ok=sr_session_tick_players(&sr_race_session,&sr_world_service,players,count,pilot,ticks);
  if(ok)sr_rumble_step();
  if(ok)sr_ui_record_controls(&c,&input,pilot,sr_race_session.time,recorded);
  if(ok && sr_attack.ready && sr_attack.active){
   sr_attack.session.seed=sr_race_session.seed;
   ok=sr_attack_tick(&sr_world_service);
   if(ok)sr_race_session.seed=sr_attack.session.seed;
  }
  if(ok){
   if(sr_ui)sr_ui->random_state=sr_race_session.seed;
   *drive=sr_race_session.car[sr_race_session.own];
   if(getenv("OS_RALLY_COMPETITION_TRACE")) {
    if(!sr_competition_trace)sr_competition_trace=fopen(getenv("OS_RALLY_COMPETITION_TRACE"),"w");
    if(!sr_competition_trace)return 0;
    for(int i=0;i<sr_race_session.count;i++) {
     const sr_competitor*c=sr_race_session.competitor+i;
     const sr_competitor*before=sr_race_session.competition_before+i;
     fprintf(sr_competition_trace,"%u,%.9g,%d,%.9g,%.9g,%u,%d,%.9g,%d,%.9g,%d\n",sr_race_session.frames,sr_race_session.clock,i,c->progress,c->distance,c->flags,c->controlled,c->handicap,c->place,before->handicap,before->place);
    }
   }
   if(getenv("OS_RALLY_SESSION_TRACE")) {
    if(!sr_session_trace){
     sr_session_trace=fopen(getenv("OS_RALLY_SESSION_TRACE"),"w");
#ifndef _WIN32
     struct stat st;
     if(sr_session_trace && fstat(fileno(sr_session_trace),&st)==0 && S_ISFIFO(st.st_mode))
      setvbuf(sr_session_trace,NULL,_IOLBF,0);
#endif
    }
    if(sr_session_trace)for(int i=0;i<sr_race_session.count;i++) {
     const sr_drive*d=sr_race_session.car+i;const sr_path_cursor*c=sr_race_session.cursor+i;
     fprintf(sr_session_trace,"%u,%d,%d,%d,%.8g,%.8g,%.8g,%d,%d,%.8g,%d,%d,%d\n",sr_race_session.frames,i,d->body.position[0],d->body.position[2],d->body.angle[1],d->steering.requested,d->body.speed,c->node,c->half,c->share,c->point[0],c->point[2],d->collisions);
    }
   }
  }}
 else ok=sr_drive_step(drive,&sr_world_service,&input,c.steer,c.steer_analog,.04f,.04f);
 if(!ok) {
  fprintf(stderr,"Rally physics: rejected frame %u at %d,%d speed %.6f\n",drive->frames,drive->body.position[0],drive->body.position[2],drive->body.speed);return 0;
 }
 /* 0x1575c publishes one rate for the whole scene from the followed
  * driver's third wheel, before the cameras advance to the next target. */
 const sr_drive *followed=sr_session_on?&sr_race_session.car[chase->trackside.followed]:drive;
 chase->reflection_rate=followed->contact[2].kind==11?.03f:.002f;
 if(sr_ui)sr_ui->reflection_rate=chase->reflection_rate;
 if(sr_session_on){
  if(free_driving)sr_sector_event(&sr_split_times,sr_race_session.event,sr_race_session.timing,previous_records);
  for(int i=0;i<sr_race_session.count;i++)
   if(!linked)sr_timing_event(&sr_split_times,&sr_race_session.event[i],i);
   else if(i==sr_race_session.own)sr_timing_event(&sr_split_times,&sr_race_session.event[i],0);
 }
 /* STARTL 0x1ccf1..0x1cd6b switches each local finisher to the
  * trackside camera attached to that same car. */
 int split=sr_session_on && (sr_race_session.mode&SR_RACE_SPLIT_SCREEN);
 if(sr_session_on)sr_audio_tick(&chase->current,&sr_second_camera.current);
 for(int player=0;player<1+split;player++){
  sr_host_camera *cam=player?&sr_second_camera:chase;
  const int driven=player?player:sr_session_on?sr_race_session.own:0;
  int finished=sr_session_on && (sr_race_session.event[driven].events&SR_EVENT_FINISH);
  if(finished){
   cam->view=1;cam->far_view=0;cam->trackside.index=-1;cam->trackside.followed=driven;
   if(g_s2_cond==1){g_fade_near=0;g_fade_far=27000;}
  }
  if(defer_camera)cam->snap_pending|=finished;
  else sr_host_camera_update(cam,player?&sr_race_session.car[player]:drive,finished,sr_race_session.time.step);
  if(finished && getenv("OS_RALLY_NAME_TRACE"))
   printf("Rally finish camera: frame=%u player=%d view=%d target=%d\n",
          sr_race_session.frames,player,cam->view,cam->trackside.followed);
 }
 /* Publish on the simulation tick that finished, so the recording and its
  * checksum cover the same inputs regardless of how often we present. */
 if(sr_session_on && !split && sr_ui && !sr_ui->attract && !sr_ui->order.replay &&
    (sr_race_session.event[sr_race_session.own].events & SR_EVENT_FINISH))
  sr_ui_finish(&sr_race_session);
 if(!defer_camera && sr_mirror_on && !split)sr_host_camera_update(&sr_rear_camera,drive,0,sr_race_session.time.step);
 if(trace)fprintf(trace,"%u,%d,%d,%d,%.9g,%.9g,%.9g,%d,%.9g,%d\n",drive->frames,drive->body.position[0],drive->body.position[1],drive->body.position[2],drive->body.angle[1],drive->body.speed,drive->engine.rpm,drive->engine.gear,drive->suspension.grounded,drive->collisions);
 return 1;
}
int sr_host_report(void)
{
 if(!sr_session_on)return 1;
 if(getenv("OS_RALLY_METRICS")) {
  FILE*f=fopen(getenv("OS_RALLY_METRICS"),"w");if(!f)return 0;int puffs[2]={0},walls=0;
  for(int car=0;car<sr_race_session.count;car++)for(int i=0;i<16;i++)if(sr_race_session.car[car].smoke.puff[i].active)puffs[i>=8]++;
  for(int i=0;i<sr_race_session.count;i++)walls+=sr_race_session.car[i].collisions;
  fprintf(f,"{\"frames\":%u,\"entrants\":%d,\"active_smoke\":%d,\"active_dust\":%d,\"pair_collisions\":%u,\"wall_contacts\":%d}\n",sr_race_session.frames,sr_race_session.count,puffs[0],puffs[1],sr_race_session.collisions,walls);
  if(fclose(f))return 0;
 }
 if(!getenv("OS_RALLY_STATE"))return 1;
 FILE*f=fopen(getenv("OS_RALLY_STATE"),"wb");if(!f)return 0;int ok=fwrite("RLYR3V02",1,8,f)==8;
 /* Developer fingerprint, not a public save format: omit borrowed path pointers. */
#define SR_REPORT(field) ok=ok && fwrite(&sr_race_session.field,sizeof sr_race_session.field,1,f)==1
 SR_REPORT(car);SR_REPORT(timing);SR_REPORT(cursor);SR_REPORT(rules);SR_REPORT(event);SR_REPORT(place);SR_REPORT(finish_place);SR_REPORT(finish_count);SR_REPORT(leader);SR_REPORT(seed);SR_REPORT(frames);SR_REPORT(collisions);SR_REPORT(count);SR_REPORT(clock);
 SR_REPORT(competition_on);SR_REPORT(difficulty);SR_REPORT(mode);SR_REPORT(competition_config);SR_REPORT(competitor);SR_REPORT(traffic_flags);SR_REPORT(impact);SR_REPORT(spark);
#undef SR_REPORT
 if(fclose(f))ok=0;return ok;
}
void sr_host_close(void)
{
 sr_ui_replay_close();
 free(sr_attack.private_inputs);sr_attack.private_inputs=NULL;sr_attack.inputs=NULL;
 free(sr_record_storage);sr_record_storage=NULL;sr_storage_slots=0;
 sr_recording=(sr_dos_recording){0};sr_record_usable=0;
 sr_ranked_cursor=(sr_dos_cursor){0};
 if(sr_ai_trace){fclose(sr_ai_trace);sr_ai_trace=NULL;}
 if(sr_input_record){fclose(sr_input_record);sr_input_record=NULL;}
 if(sr_input_replay){fclose(sr_input_replay);sr_input_replay=NULL;}
 if(sr_session_trace){fclose(sr_session_trace);sr_session_trace=NULL;}
 if(sr_track_trace){fclose(sr_track_trace);sr_track_trace=NULL;}
 if(sr_competition_trace){fclose(sr_competition_trace);sr_competition_trace=NULL;}
 if(sr_session_on){snd_close();sr_sound_on=0;}
}

/* THE STATE (engine/state.h) of a race as this file holds it: the race itself with its cars,
 * what the race screen is told, the second player's camera and the mirror's.  The road's files,
 * its measures and whoever looks on are the beginning's to give; whose race a time attack's
 * driver is held against is one of two, kept as its number. */
void sr_session_peer_state(os_state *io,sr_session *s)
{
 int32_t which=s->attack_peer==&sr_race_session?1:s->attack_peer==&sr_attack.session?2:0;
 os_state_number(io,&which);
 if(os_state_reading(io))s->attack_peer=which==1?&sr_race_session:which==2?&sr_attack.session:NULL;
}

void sr_race_host_state_list(os_state *io)
{
 static const size_t outside[]={
  offsetof(sr_session,path)+offsetof(sr_path,bytes),
  offsetof(sr_session,path)+sizeof(sr_path)+offsetof(sr_path,bytes),
  offsetof(sr_session,metrics),offsetof(sr_session,metrics)+sizeof(void*),
  offsetof(sr_session,attack_peer),
  offsetof(sr_session,track_observer),offsetof(sr_session,track_observer_user),
  offsetof(sr_session,ai_observer),offsetof(sr_session,ai_observer_user)};
 os_state_outside(io,&sr_race_session,sizeof sr_race_session,outside,sizeof outside/sizeof *outside);
 sr_session_peer_state(io,&sr_race_session);
 os_state_var(io,sr_session_on);os_state_var(io,sr_entrant_model);
 os_state_var(io,sr_split_times);os_state_var(io,sr_wrong_way_time);
 os_state_var(io,sr_dials);os_state_var(io,sr_direction_state);
 os_state_var(io,sr_second_camera);os_state_var(io,sr_rear_camera);os_state_var(io,sr_mirror_on);
 os_state_var(io,sr_turns);
 os_state_var(io,sr_world_frame);
 /* the road piece and the wall last found near a car: places in the circuit's file */
 os_state_place(io,&sr_loaded_world.last_direction,sr_loaded_world.mmp.data,sr_loaded_world.mmp.size);
 os_state_place(io,&sr_loaded_world.last_wall,sr_loaded_world.mmp.data,sr_loaded_world.mmp.size);
}
