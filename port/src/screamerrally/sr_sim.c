#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_collision.h"
#include "screamerrally/sr_sim_frame.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
static int reject(int line){if(getenv("OS_RALLY_DEBUG"))fprintf(stderr,"Rally session rejection at source line %d\n",line);return 0;}
static int local_slots(const rally_session *s){return (s->mode&RALLY_RACE_SPLIT_SCREEN)?2:1;}
static int competition(rally_session*s)
{
 for(int i=0;i<s->count;i++) {
  rally_competitor*c=s->competitor+i;c->progress=s->cursor[i].progress;
  if(!rally_path_distance(s->metrics[i>=local_slots(s)],s->cursor+i,&c->distance))return reject(__LINE__);
  c->controlled=i<local_slots(s) && !(s->mode&RALLY_MODE_ATTRACT);c->flags=(s->timing[i].flags&1)?2:0;
  if(s->finish_place[i])c->place=s->finish_place[i];
 }
 memcpy(s->competition_before,s->competitor,sizeof s->competitor);
 if(!rally_competition_step(s->competitor,s->count,&s->competition_config,s->difficulty,s->mode,s->clock))return reject(__LINE__);
 for(int i=0;i<s->count;i++){
  s->place[i]=s->competitor[i].place;
  if(s->attack_place)s->place[i]=s->attack_place;
  s->car[i].cpu_handicap=s->competitor[i].controlled?0:s->competitor[i].handicap;
 }
 return 1;
}
int rally_session_competition(rally_session*s,const rally_path_metrics*player,const rally_path_metrics*ai,const rally_competition_config*config,int difficulty,unsigned mode)
{
 if(!s || !player || !ai || !config || ((s->mode^mode)&RALLY_RACE_SPLIT_SCREEN) || s->count<1 || s->count>RALLY_ENTRANTS || player->count!=s->path[0].count || ai->count!=s->path[1].count)return reject(__LINE__);
 rally_session next=*s;next.metrics[0]=player;next.metrics[1]=ai;next.competition_config=*config;next.difficulty=difficulty;next.mode=mode;next.rules.mode=mode;
 if(!competition(&next))return reject(__LINE__);next.competition_on=1;*s=next;return 1;
}
static int track_car(rally_session*s,int i)
{
 rally_drive*d=s->car+i;float p[3];for(int k=0;k<3;k++)p[k]=(float)d->body.position[k];
 s->cursor[i].laps=s->timing[i].laps;
 const rally_path *path=s->path+(i>=local_slots(s));
 rally_path_cursor *cursor=s->cursor+i;
 float previous=cursor->progress;
 int previous_height=cursor->point[1];
 if(!rally_path_track_versioned(path,cursor,p,d->road_heading,rally_physics_before_v12(d->physics)))return 0;
 if(s->track_observer)s->track_observer(s->track_observer_user,s->frames,i,p,d->road_heading,previous,
                                        previous_height,s->timing[i].split,cursor);
 return 1;
}
int rally_session_init_mode(rally_session *out,const rally_drive *cars,int count,const rally_path *player,const rally_path *ai,int laps,unsigned mode,const rally_world *w)
{
 if(!out || !cars || !player || !ai || !w || !w->nearest || !w->ground || count<1 || count>RALLY_ENTRANTS || ((mode&RALLY_RACE_SPLIT_SCREEN) && count!=2 && count!=6) || laps<1 || laps>1000)return reject(__LINE__);
 float origin[3];
 if(!rally_path_sample(player,0,0,0,origin) || (ai!=player && !rally_path_sample(ai,0,0,0,origin)))return reject(__LINE__);
 rally_session s={0};s.seed=1;s.count=count;s.mode=mode;s.rules.mode=mode;s.path[0]=*player;s.path[1]=*ai;s.rules.target_laps=laps;s.rules.entrants=count;s.rules.keep_records=1;s.rules.lap_record=s.rules.race_record=3599.999f;
 for(int j=0;j<5;j++)s.rules.split_record[j]=3599.999f;
 /* The first 0x146f8 call starts from the zeroed car records. It can
  * cross backwards into lap -1 from the starting grid. */
 for(int i=0;i<count;i++){
  s.car[i]=cars[i];
  rally_race_init(s.timing+i);
  s.place[i]=i+1;
 }
 *out=s;return 1;
}
int rally_session_init(rally_session *s,const rally_drive *cars,int count,const rally_path *p,const rally_path *ai,int laps,const rally_world *w)
{
 return rally_session_init_mode(s,cars,count,p,ai,laps,0,w);
}
static int control(rally_session*s,int i)
{
 rally_drive*d=s->car+i;
 const rally_path*path=s->path+(i>=local_slots(s));
 /* 0x1667e passes the just-updated car cursor to the look-ahead helper. */
 rally_path_cursor target=s->cursor[i];
 float pace;int arcade=(s->mode&1)!=0,hint;
 if(!rally_ai_lookahead(&pace,d->body.speed,s->clock,arcade) || !rally_path_control_hint(path,&target,&hint))return reject(__LINE__);
 if(!rally_path_forward(path,&target,pace))return reject(__LINE__);
 rally_ai_input input={0};for(int k=0;k<3;k++)input.target[k]=(float)target.point[k];
 if(!rally_path_heading(path,&target,&input.route_heading))return reject(__LINE__);
 input.road_heading=d->road_heading;
 input.clock=s->clock;input.step=s->time.step;input.aggression=s->competition_on?s->competitor[i].handicap:1;float easing[100];if(!rally_easing_coefficients(rally_easing_row(input.step),easing))return reject(__LINE__);input.easing=easing[40];input.route_speed=hint;input.arcade=arcade;input.started=s->clock>3;input.id=i;
 rally_ai_vehicle traffic[RALLY_ENTRANTS]={0};
 int count=s->attack_peer?2:s->count;
 if(s->attack_peer)input.id=s->attack_driver;
 for(int j=0;j<count;j++) {
  const rally_session *source=s->attack_peer && j!=input.id?s->attack_peer:s;
  int index=s->attack_peer?0:j;
  const rally_body*b=&source->car[index].body;rally_ai_vehicle*v=traffic+j;
  memcpy(v->position,b->position,sizeof v->position);v->width=b->width;v->length=b->length;v->speed=b->speed;
  v->controlled=index<local_slots(source) && !(source->mode&RALLY_MODE_ATTRACT);
  v->flags=source->traffic_flags[index];v->lateral=source->cursor[index].lateral;
  if(source->competition_on && !rally_path_distance(source->metrics[index>=local_slots(source)],source->cursor+index,&v->distance))return reject(__LINE__);
 }
 /* In 0x15628 the brake reader runs before route following and AI.
  * A null controller in 0x163aa clears both brakes on every tick. */
 if(d->ai_driver && d->physics!=RALLY_PHYSICS_OSR_5_7)d->engine.front_brake=d->engine.rear_brake=0;
 rally_ai_vehicle before[RALLY_ENTRANTS];if(s->ai_observer)memcpy(before,traffic,sizeof before);
 rally_ai_output out;if(!rally_ai_traffic_step(&out,d,&input,traffic,count))return reject(__LINE__);
 rally_drive observed;if(s->ai_observer)observed=*d;
 for(int j=0;j<s->count;j++){
  unsigned flags=traffic[s->attack_peer?input.id:j].flags;
  s->traffic_flags[j]=flags;s->car[j].speed_penalty=(flags&0x10)!=0;
 }
 /* Preserve policy values through the next tyre/engine stages. Original AI
  * throttle can be negative; clamping it also changes physical steering. */
 d->engine.accelerator=out.accelerator;d->engine.rear_brake=out.handbrake;d->steering.requested=out.steering;
 if(d->physics==RALLY_PHYSICS_OSR_5_7)d->engine.front_brake=0;
 if(d->physics!=RALLY_PHYSICS_OSR_5_7 && (s->timing[i].flags&1) && s->timing[i].finish_delay==0){
  d->engine.accelerator=0;d->engine.rear_brake=1;
 }
 double slip=d->body.slip,c=cos(slip),grip=pow(fabs(c),4.);
 float wheel=(float)((1.6-(double)d->engine.accelerator*.6)*(out.steering/((double)d->body.speed*4/d->tuning.spec.top_speed+2.))*grip);
 if(slip*wheel>0)wheel=(float)((1.+fabs(sin(slip))*1.5)*wheel);
 if(d->physics!=RALLY_PHYSICS_OSR_5_7 && !d->ai_driver && (s->timing[i].flags&1)){
  int rate=(int)(21.f-d->tuning.spring_average*5.f);
  wheel=(float)(((double)d->steering.angle-wheel)*easing[rate]+wheel);
 }
 d->steering.angle=wheel;
 if(s->ai_observer)s->ai_observer(s->ai_observer_user,&observed,&input,before,traffic,count,&out,wheel);
 return 1;
}
int rally_session_pair_sample(const rally_session *s)
{
 if((s->mode&RALLY_MODE_ATTRACT) || !(s->impact.affected&1u))return -1;
 return s->impact.sample;
}

static int advance_players(rally_session *state,const rally_world *w,const rally_local_input *input,int players,int autopilot,rally_clock_sample time,double elapsed_clock,int replay_steering)
{
 if(!state || !w || !input || state->count<1 || state->count>RALLY_ENTRANTS ||
    players!=local_slots(state) || players>state->count || !isfinite(state->clock) || state->clock<0)return reject(__LINE__);
 for(int i=0;i<players;i++){
  const rally_local_input *p=input+i;
  if(!isfinite(p->pedals.accelerator) || p->pedals.accelerator<0 || p->pedals.accelerator>1 ||
     !isfinite(p->pedals.brake) || p->pedals.brake<0 || p->pedals.brake>1 ||
     !isfinite(p->steer) || fabsf(p->steer)>1)return reject(__LINE__);
 }
 rally_session s=*state;
 s.time=time;
 float step=s.time.step,elapsed=s.time.elapsed;
 s.clock=(float)((double)s.clock+elapsed_clock);
 memset(&s.impact,0,sizeof s.impact);s.impact.fraction=2;
 /* 0x23d34 updates rank/SKILLS/DISTANCER before advancing vehicles. */
 if(s.competition_on && !competition(&s))return reject(__LINE__);
 /* The original advances neutral engines and suspension during countdown;
  * only race/lap clocks wait for GO. */
 int started=s.clock>3;
 rally_frame_input controls[RALLY_ENTRANTS]={0};rally_car_input pedals[RALLY_ENTRANTS];int moving[RALLY_ENTRANTS];
 for(int i=0;i<s.count;i++) {
  rally_race_car*clock=s.timing+i;int finished=(clock->flags&1)!=0;
  moving[i]=1;
  int ai=i>=players || autopilot;
  if(!ai && (!finished || s.car[i].physics!=RALLY_PHYSICS_OSR_5_7))pedals[i]=input[i].pedals;
  else if(finished)pedals[i]=(rally_car_input){clock->finish_delay>0?1.f:0.f,clock->finish_delay>0?0.f:1.f,0,0};
  else pedals[i]=(rally_car_input){1,0,0,0};
  controls[i]=(rally_frame_input){pedals[i],ai || finished?0:input[i].steer,ai || finished?1:input[i].analog,moving[i]};
 }
 /* STARTL 0x18408 bypasses damage in attract mode. Use the existing
  * per-car damage switch for both wall and pair contacts during this tick. */
 const int attract=(s.mode&RALLY_MODE_ATTRACT)!=0;
 if(attract)for(int i=0;i<s.count;i++)s.car[i].damage_factor=0;
 rally_frame_result frame;
 uint32_t effect_ticks=s.car[0].effect_ticks_valid?s.car[0].effect_ticks:(uint32_t)(s.clock*100);
 if(!rally_frame_step(s.car,s.count,w,controls,step,elapsed,&frame))return reject(__LINE__);
 memcpy(s.surface_audio,frame.first_audio,sizeof s.surface_audio);
 s.audio_retry_mask=frame.retried;
 for(int i=0;i<s.count;i++)if(frame.retried&(1u<<i))s.retry_audio[i]=frame.car[i].audio;
 if(attract)for(int i=0;i<s.count;i++)s.car[i].damage_factor=state->car[i].damage_factor;
 s.wall_sample_count=0;
 s.wall_samples_before_pair=0;
 s.wall_samples_before_car_retry=0;
 for(int i=0;i<frame.wall_count;i++){
  const rally_wall_state *wall=&frame.wall[i];
  if(!rally_sparks_emit_state(s.spark,wall->effect.point,wall->effect.velocity,wall->effect.impulse,0,effect_ticks,&s.seed))return reject(__LINE__);
  if(!attract && frame.wall_car[i]==0 && wall->impact>500){
   s.wall_sample[s.wall_sample_count++]=wall->impact>10000?0xe:wall->impact>4000?0xd:0xc;
   if(i<frame.walls_before_sweep)s.wall_samples_before_pair++;
   if(i<frame.walls_before_car_retry)s.wall_samples_before_car_retry++;
  }
 }
 s.impact=frame.impact;s.collisions+=frame.separations;
 if(s.impact.fraction<2) {
  if(!rally_sparks_emit_state(s.spark,s.impact.point,s.impact.velocity,s.impact.impulse,1,effect_ticks,&s.seed))return reject(__LINE__);
  s.collisions++;
 }
 /* 0x15628 is car-major: clocks, engine, route callbacks, controls. AI
  * side effects on later cars must be visible before their engine update. */
 for(int i=0;i<s.count;i++)if(moving[i]) {
  rally_race_car*clock=s.timing+i;int was_finished=(clock->flags&1)!=0;clock->finish_delay=fmaxf(0,clock->finish_delay-elapsed);
  if(started && !(clock->flags&2)){
   clock->race_time+=elapsed;
   clock->lap_time+=elapsed;
   clock->split_time[clock->furthest_split%5]+=elapsed;
  }
  int ai=i>=players || autopilot || (was_finished && s.car[i].physics==RALLY_PHYSICS_OSR_5_7);
  rally_steering prior_steering=s.car[i].steering;
  int advanced;
  int sampled_kind=ai?-1:replay_steering>=0?replay_steering:input[i].sampled_kind_plus_one-1;
  if(sampled_kind>=0)
   advanced=rally_drive_stage_sampled(s.car+i,w,pedals+i,input[i].steer,sampled_kind,step,elapsed,3,frame.car+i);
  else advanced=rally_drive_stage(s.car+i,w,pedals+i,controls[i].steer,controls[i].analog,step,elapsed,ai?4:3,frame.car+i);
  if(!advanced)return reject(__LINE__);
  s.event[i]=(rally_race_event){0};
  {
   if(!track_car(&s,i))return reject(__LINE__);
   int split=(int)((double)s.cursor[i].progress*5/s.path[i>=local_slots(&s)].count);if(split>=RALLY_SESSION_SPLITS)return reject(__LINE__);
   rally_race_event event={0};
   if(split!=clock->split){int by=split-clock->split;if(!rally_race_split(clock,&s.rules,by,s.place[i],i<players,s.timing[0].lap_time,s.leader+(split>0?split:0),&event))return reject(__LINE__);s.event[i]=event;}
   if(s.cursor[i].lap_delta){if(!rally_race_lap(clock,&s.rules,s.cursor[i].lap_delta,i<players,s.place[i],&event))return reject(__LINE__);s.event[i].events|=event.events;if(event.events&RALLY_EVENT_FINISH){s.finish_place[i]=++s.finish_count;s.place[i]=s.finish_place[i];}}
  }
  if(clock->flags&1) {
   if(s.car[i].physics!=RALLY_PHYSICS_OSR_5_7){
    /* 0x17f47 updates laps before picking the human or AI steering path.
     * On the crossing frame only the AI writes the new steering state. */
    s.car[i].steering=prior_steering;
    if(!control(&s,i))return reject(__LINE__);
   }else if(clock->finish_delay>0){if(!control(&s,i))return reject(__LINE__);}
   else {s.car[i].engine.accelerator=0;s.car[i].engine.front_brake=0;s.car[i].engine.rear_brake=1;}
  }else if(ai && !control(&s,i))return reject(__LINE__);
 }
 /* Diagnostic sessions without the competition service still need ranks. */
 for(int i=0;i<s.count;i++)if(!s.competition_on){
  if(s.finish_place[i]){s.place[i]=s.finish_place[i];continue;}
  double progress=(double)s.cursor[i].progress/s.path[i>=local_slots(&s)].count;s.place[i]=1+s.finish_count;
  for(int j=0;j<s.count;j++)if(i!=j && !s.finish_place[j]){double other=(double)s.cursor[j].progress/s.path[j>=local_slots(&s)].count;if(other>progress || (other==progress && j<i))s.place[i]++;}
 }
 if(!rally_sparks_step(s.spark,step,elapsed))return reject(__LINE__);
 s.frames++;*state=s;return 1;
}
int rally_session_tick_players(rally_session *state,const rally_world *world,const rally_local_input *input,int players,int autopilot,unsigned ticks)
{
 if(!state)return 0;
 rally_clock_sample time=ticks?rally_race_clock(state->time.step,ticks):(rally_clock_sample){.04f,.04f};
 return advance_players(state,world,input,players,autopilot,time,ticks?(double)time.elapsed:.04,-1);
}

int rally_session_replay_tick(rally_session *state,const rally_world *world,const rally_local_input *input,rally_clock_sample time,int steering_kind)
{
 if(!isfinite(time.step) || time.step<.02f || time.step>.2f ||
    !isfinite(time.elapsed) || time.elapsed<=0 || time.elapsed>.3f)return 0;
 return advance_players(state,world,input,1,0,time,time.elapsed,steering_kind);
}

int rally_session_step_players(rally_session *state,const rally_world *world,const rally_local_input *input,int count,int autopilot)
{
 return rally_session_tick_players(state,world,input,count,autopilot,0);
}
int rally_session_step(rally_session *session,const rally_world *world,const rally_car_input *input,float steer,int analog,int autopilot)
{
 if(!input)return 0;
 rally_local_input player={*input,steer,analog,0};
 return rally_session_step_players(session,world,&player,1,autopilot);
}
