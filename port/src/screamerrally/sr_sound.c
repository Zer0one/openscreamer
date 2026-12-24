#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/sound.h"
#include "common/view.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_sim_collision.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_sim_sparks.h"
#include "screamerrally/sr_sound.h"
#include "screamerrally/sr_sound_ambient.h"
#include "screamerrally/sr_sound_position.h"

/* Standalone sound adapter; native simulation emits state/events, never audio calls. */
struct rally_sound rally_sound[128];
int rally_engine_voice[RALLY_ENTRANTS];
static rally_ambient rally_ambient_state;
/* Road voices start at 7 and ambient emitters at 9. In a six-car Battle
 * the original dispatchers can address the same logical slot. */
typedef struct {int handle,sample;float distance;} rally_effect_voice;
static rally_effect_voice rally_effects[9+RALLY_AMBIENT_MAX];
int rally_sound_on,rally_audio_registered,rally_trace_contacts;
static int rally_trace_ambient;
int rally_fx_master;
void rally_set_fx_master(int level)
{
 rally_fx_master=level;
 snd_masters(level/32767.f,1);
}

static int rally_engine_sample[RALLY_ENTRANTS];
static float rally_engine_distance[RALLY_ENTRANTS];

/* 0xa956c clears the distance history for all 64 logical slots. */
void rally_audio_reset_distances(void)
{
 for(int i=0;i<RALLY_ENTRANTS;i++)rally_engine_distance[i]=-1;
 for(size_t i=0;i<sizeof rally_effects/sizeof *rally_effects;i++)rally_effects[i].distance=-1;
}
static int rally_engine_id(int entrant)
{
 int model=rally_entrant_model[entrant];
 if(model==4 && rally_ui && rally_ui->from_menu && rally_ui->settings_initialized){
  int team=rally_dos_word(rally_ui->last_settings+16+44*entrant);
  if((unsigned)team<4)return 4+team;
 }
 return model;
}
void rally_audio_table(const char *file)
{
 FILE*f=os_fopen(file,"r");if(!f)return;char line[256],name[64];int slot=-1;
 while(fgets(line,sizeof line,f)) {
  char*p=line;while(*p==' ' || *p=='\t')p++;
  unsigned id,loop_len,volume,loop_count;int rate;
  if(sscanf(p,"s%63s x%x x%x x%x x%x",name,&id,&loop_len,&loop_count,&volume)==5) {
   slot=id<128?(int)id:-1;if(slot<0)continue;char*dot=strrchr(name,'.');if(dot)*dot=0;
   rally_sound[slot].sample=snd_add(name,1,(int)loop_count,0,(int)loop_len);rally_sound[slot].volume=(int)volume;rally_sound[slot].rate=11025;
  } else if(slot>=0 && sscanf(p,"d%d",&rate)==1) {rally_sound[slot].rate=rate;slot=-1;}
 }
 fclose(f);
}
static int rally_audio_play(int id)
{
 int voice=id<0 || id>=128 || rally_sound[id].sample<0?-1:snd_play(rally_sound[id].sample);
 if(rally_trace_ambient && id>=0x40)printf("Rally ambient play: frame=%u sample=%d voice=%d\n",rally_race_session.frames,id,voice);
 return voice;
}
static int rally_contact_play(int sample,int trace,unsigned frame,const char *stage)
{
 int voice=rally_audio_play(sample);
 if(voice>=0){
  snd_pitch(voice,(int)(65536.*rally_sound[sample].rate/11025.));
  snd_volume(voice,rally_sound[sample].volume/32767.f);
 }
 if(trace)printf("Rally mixer contact: frame=%u stage=%s sample=%d voice=%d\n",frame,stage,sample,voice);
 return voice;
}
void rally_menu_audio_play(rally_menu_audio *audio,rally_menu_cue cue)
{
 if(!audio->enabled || cue.sample<0 || cue.sample>=128)return;
 if(cue.restart && audio->sample==cue.sample)snd_stop(audio->handle);
 audio->sample=cue.sample;
 audio->handle=rally_audio_play(cue.sample);
 if(audio->handle>=0){
  int hz=cue.hz?cue.hz:rally_sound[cue.sample].rate;
  snd_pitch(audio->handle,(int)(65536.*hz/11025.));
  snd_volume(audio->handle,rally_sound[cue.sample].volume/32767.f);
 }
}
void rally_audio_start(int track)
{
 rally_trace_ambient=getenv("OS_RALLY_AMBIENT_MIX_TRACE")!=NULL;
 rally_trace_contacts=getenv("OS_RALLY_CONTACT_TRACE")!=NULL;
 for(int i=0;i<128;i++)rally_sound[i].sample=-1;
 for(int i=0;i<RALLY_ENTRANTS;i++)rally_engine_voice[i]=-1;
 if(!rally_audio_registered){atexit(snd_close);rally_audio_registered=1;}
 snd_init_rally("build/dec/SOUND");rally_audio_table("build/dec/SOUND/GAME.DTR");
 char file[128];snprintf(file,sizeof file,"build/dec/SOUND/AMBIENT%d.DTR",track-1);rally_audio_table(file);
 rally_sound_on=snd_open();
 rally_set_fx_master(rally_ui && rally_ui->from_menu?rally_ui->volume[1]:24575);
 for(int i=0;i<rally_race_session.count;i++){rally_engine_sample[i]=rally_engine_id(i);rally_engine_voice[i]=rally_audio_play(rally_engine_sample[i]);snd_volume(rally_engine_voice[i],0);rally_engine_distance[i]=-1;}
 size_t nt=0,np=0;char dtr[128],pth[128];snprintf(dtr,sizeof dtr,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);snprintf(pth,sizeof pth,"build/dec/MAP%d/MAP%d.PTH",track,track);
 unsigned char*text=rally_read_content(dtr,&nt),*paths=rally_read_content(pth,&np);memset(&rally_ambient_state,0,sizeof rally_ambient_state);
 if(!text || !paths || !rally_ambient_read(&rally_ambient_state,(const char*)text,nt,paths,np))fprintf(stderr,"Rally ambient: unsupported or malformed animation catalogue\n");free(text);free(paths);
 for(size_t i=0;i<sizeof rally_effects/sizeof *rally_effects;i++)rally_effects[i]=(rally_effect_voice){-1,-1,-1};
 if(getenv("OS_RALLY_AMBIENT_TRACE"))for(int i=0;i<rally_ambient_state.count;i++){
  const rally_ambient_source *s=&rally_ambient_state.source[i];
  printf("Rally ambient source: row=%d sample=%d lap=%d position=%d,%d,%d\n",
         i,s->sample,s->lap,s->position[0],s->position[1],s->position[2]);
 }
 printf("Rally ambient: %d positional sources\n",rally_ambient_state.count);
}
static void rally_road_voice(int entrant,rally_tyre_sound cue)
{
 rally_effect_voice *voice=&rally_effects[7+entrant];
 if(!cue.sample || voice->sample!=cue.sample || !snd_playing(voice->handle)){
  snd_stop(voice->handle);
  *voice=(rally_effect_voice){-1,-1,-1};
  if(!cue.sample || (unsigned)cue.sample>=128)return;
  voice->handle=rally_audio_play(cue.sample);
  voice->sample=cue.sample;
  snd_pitch(voice->handle,(int)(65536.*rally_sound[cue.sample].rate/11025.));
 }
 snd_volume(voice->handle,cue.volume/32767.f);
}
static void rally_audio_position(int voice,int sample,float *previous,int dx,int dz,
                                 float heading,int range,float octaves)
{
 rally_voice_levels mix=rally_positional_sound(previous,dx,dz,heading,range,octaves,
                                                 rally_sound[sample].rate,rally_sound[sample].volume);
 snd_volume(voice,mix.volume/32767.f);
 snd_pan(voice,(mix.pan-32768)/32768.f);
 int hz=mix.frequency>0?mix.frequency:rally_sound[sample].rate;
 snd_pitch(voice,(int)(65536.0*hz/11025.0));
}
void rally_audio_tick(const rally_chase_pose *eye,const rally_chase_pose *second)
{
 if(!rally_sound_on)return;
 rally_session*s=&rally_race_session;const rally_body *listener=&s->car[0].body;
 /* Ordinary chase view at the audio tick, before display interpolation. */
 int eye_x=eye->position[0],eye_z=eye->position[2];
 float pan_heading=eye->yaw-3.14159274f;
 int split=(s->mode&RALLY_RACE_SPLIT_SCREEN)!=0;
 int roads=split?s->count:(s->mode&RALLY_MODE_ATTRACT)?0:1;
 for(int i=0;i<roads;i++)rally_road_voice(i,s->surface_audio[i].tyre);
 /* STARTL 0x23e6f..0x23fdb: three physics stages, the swept pair,
  * the wall-only retry pass, then each affected car's stages. Motors
  * are updated by the subsequent car callback. Wall and landing
  * samples belong to the primary local car. */
 int sample=rally_session_pair_sample(s);
 int compound=rally_trace_contacts && sample>=0 && s->wall_sample_count>0;
 int wall_at=0;
 for(;wall_at<s->wall_samples_before_pair;wall_at++)
  rally_contact_play(s->wall_sample[wall_at],compound,s->frames,"wall");
 if(!(s->mode&RALLY_MODE_ATTRACT) && s->surface_audio[0].landed)
  rally_contact_play(18,0,s->frames,"landing");
 int pair_voice=sample>=0?rally_contact_play(sample,compound,s->frames,"pair"):-1;
 for(;wall_at<s->wall_samples_before_car_retry;wall_at++)
  rally_contact_play(s->wall_sample[wall_at],compound,s->frames,"retry-wall");
 for(int i=0;i<roads;i++)if(s->audio_retry_mask&(1u<<i)){
  rally_road_voice(i,s->retry_audio[i].tyre);
  if(i==0){
   for(;wall_at<s->wall_sample_count;wall_at++)
    rally_contact_play(s->wall_sample[wall_at],compound,s->frames,"retry-wall");
   if(s->retry_audio[0].landed)rally_contact_play(18,0,s->frames,"landing");
  }
 }
 for(int i=0;i<s->count;i++) {
  const rally_drive*d=s->car+i;int voice=rally_engine_voice[i];if(voice<0)continue;
  int kind=d->contact[2].kind,tunnel=kind==7 || kind==13 || kind==34 || kind==43;
  int sample=rally_engine_id(i)+(tunnel?25:0);
  if(sample!=rally_engine_sample[i] && rally_sound[sample].sample>=0){
   snd_stop(voice);
   rally_engine_voice[i]=voice=rally_audio_play(sample);
   rally_engine_sample[i]=sample;
   rally_engine_distance[i]=-1;
  }
  float octaves=(float)(2.0*d->engine.rpm/d->tuning.spec.max_rpm);
  const rally_chase_pose *ear=(split && i!=0)?second:eye;
  const int *source=d->using_display_pose?d->display_pose.position:d->body.position;
  rally_audio_position(voice,rally_engine_sample[i],&rally_engine_distance[i],
      rally_sub_i32(source[0],ear->position[0]),rally_sub_i32(source[2],ear->position[2]),ear->yaw-3.14159274f,50000,octaves);
 }
 if(rally_trace_contacts && s->impact.affected){
  float body=0,wheel=0,engine=0;
  for(int i=0;i<s->count;i++){
   const rally_damage *damage=&s->car[i].damage_state;
   engine=fmaxf(engine,damage->engine);
   for(int j=0;j<4;j++){body=fmaxf(body,damage->body[j]);wheel=fmaxf(wheel,damage->wheel[j]);}
  }
  printf("Rally contact: frame=%u mode=%x pair=%d,%d sample=%d voice=%d spark_life=%.8g damage=%.8g,%.8g,%.8g\n",
         s->frames,s->mode,s->impact.a,s->impact.b,sample,pair_voice,s->spark[0].life,engine,body,wheel);
 }
 unsigned long long previous=0;
 for(int i=0;i<rally_ambient_state.count;i++)if(rally_ambient_state.source[i].active)previous|=1ull<<i;
 if(rally_ambient_step(&rally_ambient_state,listener->position,s->timing[0].laps,g_detail>=2?2:g_detail))for(int i=0;i<rally_ambient_state.count;i++){
  const rally_ambient_source*p=rally_ambient_state.source+i;rally_effect_voice *voice=&rally_effects[9+i];
  if(!p->sample)continue;
  if(p->active && !(previous&(1ull<<i))){
   if(voice->sample==p->sample)snd_stop(voice->handle);
   *voice=(rally_effect_voice){rally_audio_play(p->sample),p->sample,-1};
   snd_volume(voice->handle,0);
  }else if(!p->active && (previous&(1ull<<i))){snd_stop(voice->handle);*voice=(rally_effect_voice){-1,-1,-1};}
  else if(p->active && voice->handle>=0)rally_audio_position(voice->handle,voice->sample,&voice->distance,
      rally_sub_i32(p->position[0],eye_x),rally_sub_i32(p->position[2],eye_z),pan_heading,80000,0);
 }
 if(rally_trace_ambient){
  unsigned long long active=0;
  for(int i=0;i<rally_ambient_state.count;i++)if(rally_ambient_state.source[i].active && snd_playing(rally_effects[9+i].handle))active|=1ull<<i;
  printf("Rally ambient frame: %u %d %d %d %d %llx %u\n",s->frames,listener->position[0],listener->position[2],
         s->timing[0].laps,g_detail,active,s->event[0].events);
 }
 snd_render(s->time.elapsed);
}
void rally_audio_pause(int paused)
{
 if(!rally_sound_on)return;
 int gain=rally_ui && rally_ui->from_menu?rally_ui->volume[1]:24575;
 rally_set_fx_master(paused?0:gain);
}
