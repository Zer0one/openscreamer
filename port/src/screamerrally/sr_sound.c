#include "engine/state.h"
#include "common/maths.h"
#include <stddef.h>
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
#include "common/series/sound_position.h"

/* Standalone sound adapter; native simulation emits state/events, never audio calls. */
struct sr_sound sr_sound[128];
int sr_engine_voice[SR_ENTRANTS];
static sr_ambient sr_ambient_state;
/* Road voices start at 7 and ambient emitters at 9. In a six-car Battle
 * the original dispatchers can address the same logical slot. */
typedef struct {int handle,sample;float distance;} sr_effect_voice;
static sr_effect_voice sr_effects[9+SR_AMBIENT_MAX];
int sr_sound_on,sr_trace_contacts;
static int sr_trace_ambient;
int sr_fx_master;
void sr_set_fx_master(int level)
{
 sr_fx_master=level;
 snd_masters(level/32767.f,1);
}

static int sr_engine_sample[SR_ENTRANTS];
static float sr_engine_distance[SR_ENTRANTS];

/* 0xa956c clears the distance history for all 64 logical slots. */
void sr_audio_reset_distances(void)
{
 for(int i=0;i<SR_ENTRANTS;i++)sr_engine_distance[i]=-1;
 for(size_t i=0;i<sizeof sr_effects/sizeof *sr_effects;i++)sr_effects[i].distance=-1;
}
static int sr_engine_id(int entrant)
{
 int model=sr_entrant_model[entrant];
 if(model==4 && sr_ui && sr_ui->order.from_menu && sr_ui->settings_initialized){
  int team=sr_dos_word(sr_ui->last_settings+16+44*entrant);
  if((unsigned)team<4)return 4+team;
 }
 return model;
}
void sr_audio_table(const char *file)
{
 FILE*f=os_fopen(file,"r");if(!f)return;char line[256],name[64];int slot=-1;
 while(fgets(line,sizeof line,f)) {
  char*p=line;while(*p==' ' || *p=='\t')p++;
  unsigned id,loop_len,volume,loop_count;int rate;
  if(sscanf(p,"s%63s x%x x%x x%x x%x",name,&id,&loop_len,&loop_count,&volume)==5) {
   slot=id<128?(int)id:-1;if(slot<0)continue;char*dot=strrchr(name,'.');if(dot)*dot=0;
   sr_sound[slot].sample=snd_add(name,1,(int)loop_count,0,(int)loop_len);sr_sound[slot].volume=(int)volume;sr_sound[slot].rate=11025;
  } else if(slot>=0 && sscanf(p,"d%d",&rate)==1) {sr_sound[slot].rate=rate;slot=-1;}
 }
 fclose(f);
}
static int sr_audio_play(int id)
{
 int voice=id<0 || id>=128 || sr_sound[id].sample<0?-1:snd_play(sr_sound[id].sample);
 if(sr_trace_ambient && id>=0x40)printf("Rally ambient play: frame=%u sample=%d voice=%d\n",sr_race_session.frames,id,voice);
 return voice;
}
static int sr_contact_play(int sample,int trace,unsigned frame,const char *stage)
{
 int voice=sr_audio_play(sample);
 if(voice>=0){
  snd_pitch(voice,(int)(65536.*sr_sound[sample].rate/11025.));
  snd_volume(voice,sr_sound[sample].volume/32767.f);
 }
 if(trace)printf("Rally mixer contact: frame=%u stage=%s sample=%d voice=%d\n",frame,stage,sample,voice);
 return voice;
}
void sr_menu_audio_play(sr_menu_audio *audio,sr_menu_cue cue)
{
 if(!audio->enabled || cue.sample<0 || cue.sample>=128)return;
 if(cue.restart && audio->sample==cue.sample)snd_stop(audio->handle);
 audio->sample=cue.sample;
 audio->handle=sr_audio_play(cue.sample);
 if(audio->handle>=0){
  int hz=cue.hz?cue.hz:sr_sound[cue.sample].rate;
  snd_pitch(audio->handle,(int)(65536.*hz/11025.));
  snd_volume(audio->handle,sr_sound[cue.sample].volume/32767.f);
 }
}
void sr_audio_start(int track)
{
 sr_trace_ambient=getenv("OS_RALLY_AMBIENT_MIX_TRACE")!=NULL;
 sr_trace_contacts=getenv("OS_RALLY_CONTACT_TRACE")!=NULL;
 for(int i=0;i<128;i++)sr_sound[i].sample=-1;
 for(int i=0;i<SR_ENTRANTS;i++)sr_engine_voice[i]=-1;
 snd_init_rally("build/dec/SOUND");sr_audio_table("build/dec/SOUND/GAME.DTR");
 char file[128];snprintf(file,sizeof file,"build/dec/SOUND/AMBIENT%d.DTR",track-1);sr_audio_table(file);
 sr_sound_on=snd_open();
 sr_set_fx_master(sr_ui && sr_ui->order.from_menu?sr_ui->volume[1]:24575);
 for(int i=0;i<sr_race_session.count;i++){sr_engine_sample[i]=sr_engine_id(i);sr_engine_voice[i]=sr_audio_play(sr_engine_sample[i]);snd_volume(sr_engine_voice[i],0);sr_engine_distance[i]=-1;}
 size_t nt=0,np=0;char dtr[128],pth[128];snprintf(dtr,sizeof dtr,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);snprintf(pth,sizeof pth,"build/dec/MAP%d/MAP%d.PTH",track,track);
 unsigned char*text=sr_read_content(dtr,&nt),*paths=sr_read_content(pth,&np);memset(&sr_ambient_state,0,sizeof sr_ambient_state);
 if(!text || !paths || !sr_ambient_read(&sr_ambient_state,(const char*)text,nt,paths,np))fprintf(stderr,"Rally ambient: unsupported or malformed animation catalogue\n");free(text);free(paths);
 for(size_t i=0;i<sizeof sr_effects/sizeof *sr_effects;i++)sr_effects[i]=(sr_effect_voice){-1,-1,-1};
 if(getenv("OS_RALLY_AMBIENT_TRACE"))for(int i=0;i<sr_ambient_state.count;i++){
  const sr_ambient_source *s=&sr_ambient_state.source[i];
  printf("Rally ambient source: row=%d sample=%d lap=%d position=%d,%d,%d\n",
         i,s->sample,s->lap,s->position[0],s->position[1],s->position[2]);
 }
 printf("Rally ambient: %d positional sources\n",sr_ambient_state.count);
}
static void sr_road_voice(int entrant,sr_tyre_sound cue)
{
 sr_effect_voice *voice=&sr_effects[7+entrant];
 if(!cue.sample || voice->sample!=cue.sample || !snd_playing(voice->handle)){
  snd_stop(voice->handle);
  *voice=(sr_effect_voice){-1,-1,-1};
  if(!cue.sample || (unsigned)cue.sample>=128)return;
  voice->handle=sr_audio_play(cue.sample);
  voice->sample=cue.sample;
  snd_pitch(voice->handle,(int)(65536.*sr_sound[cue.sample].rate/11025.));
 }
 snd_volume(voice->handle,cue.volume/32767.f);
}
static void sr_audio_position(int voice,int sample,float *previous,int dx,int dz,
                                 float heading,int range,float octaves)
{
 voice_levels mix=positional_sound(previous,dx,dz,heading,range,octaves,
                                                 sr_sound[sample].rate,sr_sound[sample].volume);
 snd_volume(voice,mix.volume/32767.f);
 snd_pan(voice,(mix.pan-32768)/32768.f);
 int hz=mix.frequency>0?mix.frequency:sr_sound[sample].rate;
 snd_pitch(voice,(int)(65536.0*hz/11025.0));
}
void sr_audio_tick(const sr_chase_pose *eye,const sr_chase_pose *second)
{
 if(!sr_sound_on)return;
 sr_session*s=&sr_race_session;const int own=s->own;const sr_body *listener=&s->car[own].body;
 /* Ordinary chase view at the audio tick, before display interpolation. */
 int eye_x=eye->position[0],eye_z=eye->position[2];
 float pan_heading=eye->yaw-3.14159274f;
 int split=(s->mode&SR_RACE_SPLIT_SCREEN)!=0;
 int roads=split?s->count:(s->mode&SR_MODE_ATTRACT)?0:1;
 for(int i=0;i<roads;i++)sr_road_voice(i,s->surface_audio[own+i].tyre);
 /* STARTL 0x23e6f..0x23fdb: three physics stages, the swept pair,
  * the wall-only retry pass, then each affected car's stages. Motors
  * are updated by the subsequent car callback. Wall and landing
  * samples belong to the primary local car. */
 int sample=sr_session_pair_sample(s);
 int compound=sr_trace_contacts && sample>=0 && s->wall_sample_count>0;
 int wall_at=0;
 for(;wall_at<s->wall_samples_before_pair;wall_at++)
  sr_contact_play(s->wall_sample[wall_at],compound,s->frames,"wall");
 if(!(s->mode&SR_MODE_ATTRACT) && s->surface_audio[own].landed)
  sr_contact_play(18,0,s->frames,"landing");
 int pair_voice=sample>=0?sr_contact_play(sample,compound,s->frames,"pair"):-1;
 for(;wall_at<s->wall_samples_before_car_retry;wall_at++)
  sr_contact_play(s->wall_sample[wall_at],compound,s->frames,"retry-wall");
 for(int i=0;i<roads;i++)if(s->audio_retry_mask&(1u<<(own+i))){
  sr_road_voice(i,s->retry_audio[own+i].tyre);
  if(i==0){
   for(;wall_at<s->wall_sample_count;wall_at++)
    sr_contact_play(s->wall_sample[wall_at],compound,s->frames,"retry-wall");
   if(s->retry_audio[own].landed)sr_contact_play(18,0,s->frames,"landing");
  }
 }
 for(int i=0;i<s->count;i++) {
  const sr_drive*d=s->car+i;int voice=sr_engine_voice[i];if(voice<0)continue;
  int kind=d->contact[2].kind,tunnel=kind==7 || kind==13 || kind==34 || kind==43;
  int sample=sr_engine_id(i)+(tunnel?25:0);
  if(sample!=sr_engine_sample[i] && sr_sound[sample].sample>=0){
   snd_stop(voice);
   sr_engine_voice[i]=voice=sr_audio_play(sample);
   sr_engine_sample[i]=sample;
   sr_engine_distance[i]=-1;
  }
  float octaves=(float)(2.0*d->engine.rpm/d->tuning.spec.max_rpm);
  const sr_chase_pose *ear=(split && i!=0)?second:eye;
  const int *source=d->using_display_pose?d->display_pose.position:d->body.position;
  sr_audio_position(voice,sr_engine_sample[i],&sr_engine_distance[i],
      sr_sub_i32(source[0],ear->position[0]),sr_sub_i32(source[2],ear->position[2]),ear->yaw-3.14159274f,50000,octaves);
 }
 if(sr_trace_contacts && s->impact.affected){
  float body=0,wheel=0,engine=0;
  for(int i=0;i<s->count;i++){
   const sr_damage *damage=&s->car[i].damage_state;
   engine=fmaxf(engine,damage->engine);
   for(int j=0;j<4;j++){body=fmaxf(body,damage->body[j]);wheel=fmaxf(wheel,damage->wheel[j]);}
  }
  printf("Rally contact: frame=%u mode=%x pair=%d,%d sample=%d voice=%d spark_life=%.8g damage=%.8g,%.8g,%.8g\n",
         s->frames,s->mode,s->impact.a,s->impact.b,sample,pair_voice,s->spark[0].life,engine,body,wheel);
 }
 unsigned long long previous=0;
 for(int i=0;i<sr_ambient_state.count;i++)if(sr_ambient_state.source[i].active)previous|=1ull<<i;
 if(sr_ambient_step(&sr_ambient_state,listener->position,s->timing[own].laps,g_detail>=2?2:g_detail))for(int i=0;i<sr_ambient_state.count;i++){
  const sr_ambient_source*p=sr_ambient_state.source+i;sr_effect_voice *voice=&sr_effects[9+i];
  if(!p->sample)continue;
  if(p->active && !(previous&(1ull<<i))){
   if(voice->sample==p->sample)snd_stop(voice->handle);
   *voice=(sr_effect_voice){sr_audio_play(p->sample),p->sample,-1};
   snd_volume(voice->handle,0);
  }else if(!p->active && (previous&(1ull<<i))){snd_stop(voice->handle);*voice=(sr_effect_voice){-1,-1,-1};}
  else if(p->active && voice->handle>=0)sr_audio_position(voice->handle,voice->sample,&voice->distance,
      sr_sub_i32(p->position[0],eye_x),sr_sub_i32(p->position[2],eye_z),pan_heading,80000,0);
 }
 if(sr_trace_ambient){
  unsigned long long active=0;
  for(int i=0;i<sr_ambient_state.count;i++)if(sr_ambient_state.source[i].active && snd_playing(sr_effects[9+i].handle))active|=1ull<<i;
  printf("Rally ambient frame: %u %d %d %d %d %llx %u\n",s->frames,listener->position[0],listener->position[2],
         s->timing[own].laps,g_detail,active,s->event[own].events);
 }
 snd_render(s->time.elapsed);
}
void sr_audio_pause(int paused)
{
 if(!sr_sound_on)return;
 int gain=sr_ui && sr_ui->order.from_menu?sr_ui->volume[1]:24575;
 sr_set_fx_master(paused?0:gain);
}

/* THE STATE (engine/state.h) of Rally's sounds: which samples the table names, the cars' and the
 * road's voices with how far each was heard from, the circuit's own sounds, the effects'
 * level.  The voices themselves are the mixer's (common/sound.c). */
void sr_sound_state_list(os_state *io)
{
 os_state_var(io,sr_sound);os_state_var(io,sr_engine_voice);os_state_var(io,sr_ambient_state);
 os_state_var(io,sr_effects);os_state_var(io,sr_sound_on);os_state_var(io,sr_fx_master);
 os_state_var(io,sr_engine_sample);os_state_var(io,sr_engine_distance);
}
