#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_collision.h"
#include "screamerrally/sr_sim_frame.h"
#include "common/maths.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "host/message.h"
static int sr_reject(int line){if(getenv("OS_RALLY_DEBUG"))fprintf(stderr,"Rally session rejection at source line %d\n",line);return 0;}
static int sr_local_slots(const sr_session *s){return (s->mode&SR_RACE_SPLIT_SCREEN)?2:s->players?s->players:1;}
static int sr_competition(sr_session*s)
{
 for(int i=0;i<s->count;i++) {
  sr_competitor*c=s->competitor+i;c->progress=s->cursor[i].progress;
  if(!sr_path_distance(s->metrics[i>=sr_local_slots(s)],s->cursor+i,&c->distance))return sr_reject(__LINE__);
  c->controlled=i<sr_local_slots(s) && !(s->mode&SR_MODE_ATTRACT);c->flags=(s->timing[i].flags&1)?2:0;
  if(s->finish_place[i])c->place=s->finish_place[i];
 }
 memcpy(s->competition_before,s->competitor,sizeof s->competitor);
 if(!sr_competition_step(s->competitor,s->count,&s->competition_config,s->difficulty,s->mode,s->clock))return sr_reject(__LINE__);
 for(int i=0;i<s->count;i++){
  s->place[i]=s->competitor[i].place;
  if(s->attack_place)s->place[i]=s->attack_place;
  s->car[i].cpu_handicap=s->competitor[i].controlled?0:s->competitor[i].handicap;
 }
 return 1;
}
int sr_session_competition(sr_session*s,const sr_path_metrics*player,const sr_path_metrics*ai,const sr_competition_config*config,int difficulty,unsigned mode)
{
 if(!s || !player || !ai || !config || ((s->mode^mode)&SR_RACE_SPLIT_SCREEN) || s->count<1 || s->count>SR_ENTRANTS || player->count!=s->path[0].count || ai->count!=s->path[1].count)return sr_reject(__LINE__);
 sr_session next=*s;next.metrics[0]=player;next.metrics[1]=ai;next.competition_config=*config;next.difficulty=difficulty;next.mode=mode;next.rules.mode=mode;
 if(!sr_competition(&next))return sr_reject(__LINE__);next.competition_on=1;*s=next;return 1;
}
static int sr_track_car(sr_session*s,int i)
{
 sr_drive*d=s->car+i;float p[3];for(int k=0;k<3;k++)p[k]=(float)d->body.position[k];
 s->cursor[i].laps=s->timing[i].laps;
 const sr_path *path=s->path+(i>=sr_local_slots(s));
 sr_path_cursor *cursor=s->cursor+i;
 float previous=cursor->progress;
 int previous_height=cursor->point[1];
 if(!sr_path_track_versioned(path,cursor,p,d->road_heading,sr_physics_before_v12(d->physics)))return 0;
 if(s->track_observer)s->track_observer(s->track_observer_user,s->frames,i,p,d->road_heading,previous,
                                        previous_height,s->timing[i].split,cursor);
 return 1;
}
int sr_session_init_mode(sr_session *out,const sr_drive *cars,int count,const sr_path *player,const sr_path *ai,int laps,unsigned mode,const sr_world *w)
{
 if(!out || !cars || !player || !ai || !w || !w->nearest || !w->ground || count<1 || count>SR_ENTRANTS || ((mode&SR_RACE_SPLIT_SCREEN) && count!=2 && count!=6) || laps<1 || laps>1000)return sr_reject(__LINE__);
 float origin[3];
 if(!sr_path_sample(player,0,0,0,origin) || (ai!=player && !sr_path_sample(ai,0,0,0,origin)))return sr_reject(__LINE__);
 sr_session s={0};s.seed=1;s.count=count;s.mode=mode;s.rules.mode=mode;s.path[0]=*player;s.path[1]=*ai;s.rules.target_laps=laps;s.rules.entrants=count;s.rules.keep_records=1;s.rules.lap_record=s.rules.race_record=3599.999f;
 for(int j=0;j<5;j++)s.rules.split_record[j]=3599.999f;
 /* The first 0x146f8 call starts from the zeroed car records. It can
  * cross backwards into lap -1 from the starting grid. */
 for(int i=0;i<count;i++){
  s.car[i]=cars[i];
  sr_race_init(s.timing+i);
  s.place[i]=i+1;
 }
 *out=s;return 1;
}
int sr_session_init(sr_session *s,const sr_drive *cars,int count,const sr_path *p,const sr_path *ai,int laps,const sr_world *w)
{
 return sr_session_init_mode(s,cars,count,p,ai,laps,0,w);
}
static int sr_control(sr_session*s,int i)
{
 sr_drive*d=s->car+i;
 const sr_path*path=s->path+(i>=sr_local_slots(s));
 /* 0x1667e passes the just-updated car cursor to the look-ahead helper. */
 sr_path_cursor target=s->cursor[i];
 float pace;int arcade=(s->mode&1)!=0,hint;
 if(!sr_ai_lookahead(&pace,d->body.speed,s->clock,arcade) || !sr_path_control_hint(path,&target,&hint))return sr_reject(__LINE__);
 if(!sr_path_forward(path,&target,pace))return sr_reject(__LINE__);
 sr_ai_input input={0};for(int k=0;k<3;k++)input.target[k]=(float)target.point[k];
 if(!sr_path_heading(path,&target,&input.route_heading))return sr_reject(__LINE__);
 input.road_heading=d->road_heading;
 input.clock=s->clock;input.step=s->time.step;input.aggression=s->competition_on?s->competitor[i].handicap:1;float easing[100];if(!sr_easing_coefficients(sr_easing_row(input.step),easing))return sr_reject(__LINE__);input.easing=easing[40];input.route_speed=hint;input.arcade=arcade;input.started=s->clock>3;input.id=i;
 sr_ai_vehicle traffic[SR_ENTRANTS]={0};
 int count=s->attack_peer?2:s->count;
 if(s->attack_peer)input.id=s->attack_driver;
 for(int j=0;j<count;j++) {
  const sr_session *source=s->attack_peer && j!=input.id?s->attack_peer:s;
  int index=s->attack_peer?0:j;
  const sr_body*b=&source->car[index].body;sr_ai_vehicle*v=traffic+j;
  memcpy(v->position,b->position,sizeof v->position);v->width=b->width;v->length=b->length;v->speed=b->speed;
  v->controlled=index<sr_local_slots(source) && !(source->mode&SR_MODE_ATTRACT);
  v->flags=source->traffic_flags[index];v->lateral=source->cursor[index].lateral;
  if(source->competition_on && !sr_path_distance(source->metrics[index>=sr_local_slots(source)],source->cursor+index,&v->distance))return sr_reject(__LINE__);
 }
 /* In 0x15628 the brake reader runs before route following and AI.
  * A null controller in 0x163aa clears both brakes on every tick. */
 if(d->ai_driver && d->physics!=SR_PHYSICS_OSR_5_7)d->engine.front_brake=d->engine.rear_brake=0;
 sr_ai_vehicle before[SR_ENTRANTS];if(s->ai_observer)memcpy(before,traffic,sizeof before);
 sr_ai_output out;if(!sr_ai_traffic_step(&out,d,&input,traffic,count))return sr_reject(__LINE__);
 sr_drive observed;if(s->ai_observer)observed=*d;
 for(int j=0;j<s->count;j++){
  unsigned flags=traffic[s->attack_peer?input.id:j].flags;
  s->traffic_flags[j]=flags;s->car[j].speed_penalty=(flags&0x10)!=0;
 }
 /* Preserve policy values through the next tyre/engine stages. Original AI
  * throttle can be negative; clamping it also changes physical steering. */
 d->engine.accelerator=out.accelerator;d->engine.rear_brake=out.handbrake;d->steering.requested=out.steering;
 if(d->physics==SR_PHYSICS_OSR_5_7)d->engine.front_brake=0;
 if(d->physics!=SR_PHYSICS_OSR_5_7 && (s->timing[i].flags&1) && s->timing[i].finish_delay==0){
  d->engine.accelerator=0;d->engine.rear_brake=1;
 }
 double slip=d->body.slip,c=cos(slip),grip=pow(fabs(c),4.);
 float wheel=(float)((1.6-(double)d->engine.accelerator*.6)*(out.steering/((double)d->body.speed*4/d->tuning.spec.top_speed+2.))*grip);
 if(slip*wheel>0)wheel=(float)((1.+fabs(sin(slip))*1.5)*wheel);
 if(d->physics!=SR_PHYSICS_OSR_5_7 && !d->ai_driver && (s->timing[i].flags&1)){
  int rate=(int)(21.f-d->tuning.spring_average*5.f);
  wheel=(float)(((double)d->steering.angle-wheel)*easing[rate]+wheel);
 }
 d->steering.angle=wheel;
 if(s->ai_observer)s->ai_observer(s->ai_observer_user,&observed,&input,before,traffic,count,&out,d,s->timing+i);
 return 1;
}
int sr_session_pair_sample(const sr_session *s)
{
 if((s->mode&SR_MODE_ATTRACT) || !(s->impact.affected&1u<<s->own))return -1;
 return s->impact.sample;
}

static int sr_advance_players(sr_session *state,const sr_world *w,const sr_local_input *input,int players,int autopilot,sr_clock_sample time,double elapsed_clock,int replay_steering)
{
 if(!state || !w || !input || state->count<1 || state->count>SR_ENTRANTS ||
    players!=sr_local_slots(state) || players>state->count || !isfinite(state->clock) || state->clock<0)return sr_reject(__LINE__);
 for(int i=0;i<players;i++){
  const sr_local_input *p=input+i;
  if(!isfinite(p->pedals.accelerator) || p->pedals.accelerator<0 || p->pedals.accelerator>1 ||
     !isfinite(p->pedals.brake) || p->pedals.brake<0 || p->pedals.brake>1 ||
     !isfinite(p->steer) || fabsf(p->steer)>1)return sr_reject(__LINE__);
 }
 sr_session s=*state;
 s.time=time;
 float step=s.time.step,elapsed=s.time.elapsed;
 s.clock=(float)((double)s.clock+elapsed_clock);
 memset(&s.impact,0,sizeof s.impact);s.impact.fraction=2;
 /* 0x23d34 updates rank/SKILLS/DISTANCER before advancing vehicles. */
 if(s.competition_on && !sr_competition(&s))return sr_reject(__LINE__);
 /* The original advances neutral engines and suspension during countdown;
  * only race/lap clocks wait for GO. */
 int started=s.clock>3;
 sr_frame_input controls[SR_ENTRANTS]={0};sr_car_input pedals[SR_ENTRANTS];int moving[SR_ENTRANTS];
 for(int i=0;i<s.count;i++) {
  sr_race_car*clock=s.timing+i;int finished=(clock->flags&1)!=0;
  moving[i]=1;
  int ai=i>=players || autopilot;
  if(!ai && (!finished || s.car[i].physics!=SR_PHYSICS_OSR_5_7))pedals[i]=input[i].pedals;
  else if(finished)pedals[i]=(sr_car_input){clock->finish_delay>0?1.f:0.f,clock->finish_delay>0?0.f:1.f,0,0};
  else pedals[i]=(sr_car_input){1,0,0,0};
  controls[i]=(sr_frame_input){pedals[i],ai || finished?0:input[i].steer,ai || finished?1:input[i].analog,moving[i]};
 }
 /* STARTL 0x18408 bypasses damage in attract mode. Use the existing
  * per-car damage switch for both wall and pair contacts during this tick. */
 const int attract=(s.mode&SR_MODE_ATTRACT)!=0;
 if(attract)for(int i=0;i<s.count;i++)s.car[i].damage_factor=0;
 sr_frame_result frame;
 uint32_t effect_ticks=s.car[0].effect_ticks_valid?s.car[0].effect_ticks:(uint32_t)(s.clock*100);
 if(!sr_frame_step(s.car,s.count,w,controls,step,elapsed,&frame))return sr_reject(__LINE__);
 memcpy(s.surface_audio,frame.first_audio,sizeof s.surface_audio);
 s.audio_retry_mask=frame.retried;
 for(int i=0;i<s.count;i++)if(frame.retried&(1u<<i))s.retry_audio[i]=frame.car[i].audio;
 if(attract)for(int i=0;i<s.count;i++)s.car[i].damage_factor=state->car[i].damage_factor;
 memset(s.knock,0,sizeof s.knock);
 s.wall_sample_count=0;
 s.wall_samples_before_pair=0;
 s.wall_samples_before_car_retry=0;
 for(int i=0;i<frame.wall_count;i++){
  const sr_wall_state *wall=&frame.wall[i];
  s.knock[frame.wall_car[i]]=fmaxf(s.knock[frame.wall_car[i]],wall->impact);
  if(!sr_sparks_emit_state(s.spark,wall->effect.point,wall->effect.velocity,wall->effect.impulse,0,effect_ticks,&s.seed))return sr_reject(__LINE__);
  if(!attract && frame.wall_car[i]==s.own && wall->impact>500){
   s.wall_sample[s.wall_sample_count++]=wall->impact>10000?0xe:wall->impact>4000?0xd:0xc;
   if(i<frame.walls_before_sweep)s.wall_samples_before_pair++;
   if(i<frame.walls_before_car_retry)s.wall_samples_before_car_retry++;
  }
 }
 s.impact=frame.impact;s.collisions+=frame.separations;
 if(s.impact.fraction<2) {
  for(int i=0;i<s.count;i++)if(s.impact.affected&(1u<<i))s.knock[i]=fmaxf(s.knock[i],s.impact.impulse);
  if(!sr_sparks_emit_state(s.spark,s.impact.point,s.impact.velocity,s.impact.impulse,1,effect_ticks,&s.seed))return sr_reject(__LINE__);
  s.collisions++;
 }
 /* 0x15628 is car-major: clocks, engine, route callbacks, controls. AI
  * side effects on later cars must be visible before their engine update. */
 for(int i=0;i<s.count;i++)if(moving[i]) {
  sr_race_car*clock=s.timing+i;int was_finished=(clock->flags&1)!=0;clock->finish_delay=fmaxf(0,clock->finish_delay-elapsed);
  if(started && !(clock->flags&2)){
   clock->race_time+=elapsed;
   clock->lap_time+=elapsed;
   clock->split_time[clock->furthest_split%5]+=elapsed;
  }
  int ai=i>=players || autopilot || (was_finished && s.car[i].physics==SR_PHYSICS_OSR_5_7);
  sr_steering prior_steering=s.car[i].steering;
  int advanced;
  int sampled_kind=ai?-1:replay_steering>=0?replay_steering:input[i].sampled_kind_plus_one-1;
  if(sampled_kind>=0)
   advanced=sr_drive_stage_sampled(s.car+i,w,pedals+i,input[i].steer,sampled_kind,step,elapsed,3,frame.car+i);
  else advanced=sr_drive_stage(s.car+i,w,pedals+i,controls[i].steer,controls[i].analog,step,elapsed,ai?4:3,frame.car+i);
  if(!advanced)return sr_reject(__LINE__);
  s.event[i]=(sr_race_event){0};
  {
   if(!sr_track_car(&s,i))return sr_reject(__LINE__);
   int split=(int)((double)s.cursor[i].progress*5/s.path[i>=sr_local_slots(&s)].count);if(split>=SR_SESSION_SPLITS)return sr_reject(__LINE__);
   sr_race_event event={0};
   if(split!=clock->split){int by=split-clock->split;if(!sr_race_split(clock,&s.rules,by,s.place[i],i<players,s.timing[s.players && i<players?i:0].lap_time,s.leader+(split>0?split:0),&event))return sr_reject(__LINE__);s.event[i]=event;}
   if(s.cursor[i].lap_delta){if(!sr_race_lap(clock,&s.rules,s.cursor[i].lap_delta,i<players,s.place[i],&event))return sr_reject(__LINE__);s.event[i].events|=event.events;if(event.events&SR_EVENT_FINISH){s.finish_place[i]=++s.finish_count;s.place[i]=s.finish_place[i];}}
  }
  if(clock->flags&1) {
   if(s.car[i].physics!=SR_PHYSICS_OSR_5_7){
    /* 0x17f47 updates laps before picking the human or AI steering path.
     * On the crossing frame only the AI writes the new steering state. */
    s.car[i].steering=prior_steering;
    if(!sr_control(&s,i))return sr_reject(__LINE__);
   }else if(clock->finish_delay>0){if(!sr_control(&s,i))return sr_reject(__LINE__);}
   else {s.car[i].engine.accelerator=0;s.car[i].engine.front_brake=0;s.car[i].engine.rear_brake=1;}
  }else if(ai && !sr_control(&s,i))return sr_reject(__LINE__);
  if(clock->flags&SR_CAR_LEFT){           /* 0x18261: it brakes to a stand where it is */
   s.car[i].engine.accelerator=s.car[i].engine.front_brake=0;s.car[i].engine.rear_brake=1;
   s.car[i].steering.angle=s.car[i].steering.requested=0;
  }
 }
 /* Diagnostic sessions without the competition service still need ranks. */
 for(int i=0;i<s.count;i++)if(!s.competition_on){
  if(s.finish_place[i]){s.place[i]=s.finish_place[i];continue;}
  double progress=(double)s.cursor[i].progress/s.path[i>=sr_local_slots(&s)].count;s.place[i]=1+s.finish_count;
  for(int j=0;j<s.count;j++)if(i!=j && !s.finish_place[j]){double other=(double)s.cursor[j].progress/s.path[j>=sr_local_slots(&s)].count;if(other>progress || (other==progress && j<i))s.place[i]++;}
 }
 if(!sr_sparks_step(s.spark,step,elapsed))return sr_reject(__LINE__);
 s.frames++;*state=s;return 1;
}
int sr_session_tick_players(sr_session *state,const sr_world *world,const sr_local_input *input,int players,int autopilot,unsigned ticks)
{
 if(!state)return 0;
 sr_clock_sample time=ticks?sr_race_clock(state->time.step,ticks):(sr_clock_sample){.04f,.04f};
 return sr_advance_players(state,world,input,players,autopilot,time,ticks?(double)time.elapsed:.04,-1);
}

int sr_session_replay_tick(sr_session *state,const sr_world *world,const sr_local_input *input,sr_clock_sample time,int steering_kind)
{
 if(!isfinite(time.step) || time.step<.02f || time.step>.2f ||
    !isfinite(time.elapsed) || time.elapsed<=0 || time.elapsed>.3f)return 0;
 return sr_advance_players(state,world,input,1,0,time,time.elapsed,steering_kind);
}

int sr_session_step_players(sr_session *state,const sr_world *world,const sr_local_input *input,int count,int autopilot)
{
 return sr_session_tick_players(state,world,input,count,autopilot,0);
}
int sr_session_step(sr_session *session,const sr_world *world,const sr_car_input *input,float steer,int analog,int autopilot)
{
 if(!input)return 0;
 sr_local_input player={*input,steer,analog,0};
 return sr_session_step_players(session,world,&player,1,autopilot);
}
