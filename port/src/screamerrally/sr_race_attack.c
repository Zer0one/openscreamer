#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "engine/content_profile.h"
#include "engine/flow.h"
#include "host/port.h"
#include "common/draw.h"
#include "common/own_texts.h"
#include "common/replay_mark.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_sim_competition.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_world_path.h"

/* Host-only files/meshes for Time Attack. Both physical actors are ordinary
 * caller-owned rally_sessions and never enter a shared collision solver.
 * Native input records carry their own timebase. */
struct sr_attack sr_attack;
static void sr_attack_path(char*out,size_t n,int track,int temporary)
{snprintf(out,n,"%s/openscreamer.rally.ghost%d.%s",os_release_dir(),track,temporary?"tmp":"osr");}

/* A native recording can contain a mid-race switch of steering type.
 * A DOS recording has one controller bank for the driver's entire race.
 * Remember which private winner superseded this particular DOS file. */
static int sr_attack_native_winner(int track,const os_rally_paths *paths)
{
 char path[1200];
 snprintf(path,sizeof path,"%s/openscreamer.rally.ghost%d.winner",os_release_dir(),track);
 FILE *file=fopen(path,"rb");
 if(!file)return 0;
 unsigned char link[16];
 int ok=fread(link,1,sizeof link,file)==sizeof link && fgetc(file)==EOF && !ferror(file);
 fclose(file);
 if(!ok || memcmp(link,"WIN1",4) || sr_ui_get32(link+4)!=sr_ui->dos_ghost_crc)return 0;
 sr_attack_path(path,sizeof path,track,0);
 sr_replay_info info;uint32_t state;
 return sr_ui_replay_read(path,&info,&state) && info.choice.mode==SR_TIME_ATTACK &&
        info.choice.track==track && info.choice.laps==sr_ui->order.choice.laps &&
        info.choice.condition==sr_ui->order.choice.condition && info.content_crc==sr_ui_content_crc(paths,track) &&
        info.input_crc==sr_ui_get32(link+8) && state==sr_ui_get32(link+12);
}
void sr_attack_prefer_native(void)
{
 if(!sr_attack.kept_private || !sr_ui->dos_ghost.count)return;
 char path[1200],tmp[1250];
 snprintf(path,sizeof path,"%s/openscreamer.rally.ghost%d.winner",os_release_dir(),sr_ui->order.choice.track);
 snprintf(tmp,sizeof tmp,"%s.%ld",path,(long)getpid());
 FILE *file=fopen(tmp,"wb");if(!file)return;
 unsigned char link[16]="WIN1";
 sr_dos_store(link+4,sr_ui->dos_ghost_crc);
 sr_dos_store(link+8,sr_attack.winner_inputs);
 sr_dos_store(link+12,sr_attack.winner_state);
 int ok=fwrite(link,1,sizeof link,file)==sizeof link && !fflush(file) && !fsync(fileno(file));
 if(fclose(file))ok=0;
 if(!ok || rename(tmp,path))remove(tmp);
}

/* 0x262d3 uses the zero-based physical circuit number. The reader keeps the
 * local driver's 44-byte setup and local detail/volume settings. Race-wide
 * weather, duration and difficulty come from the stored race descriptor. */
void sr_attack_select(sr_choice *choice)
{
 sr_dos_playback *dos=&sr_ui->dos_ghost;
 memset(dos,0,sizeof *dos);
 char name[16],local[1200];
 snprintf(name,sizeof name,"ATTACK%d.RPL",choice->track-1);
 int n=snprintf(local,sizeof local,"%s/openscreamer.rally.replays/%s",os_release_dir(),name);
 if(n<0 || (size_t)n>=sizeof local)return;
 FILE *file=fopen(local,"rb");
 if(!file)file=os_replay_open(name);
 if(!file)return;
 unsigned char header[SR_DOS_HEADER];
 sr_dos_playback candidate;
 int ok=fread(header,1,sizeof header,file)==sizeof header &&
        sr_dos_header(&candidate,header,choice,1) && candidate.race.track==choice->track;
 /* Disabled playback branches before the original body read at 0x2a27c.
  * For enabled playback, validate before applying the external race setup. */
 int over_capacity=ok && candidate.count>=SR_DOS_CAPACITY/2;
 if(ok && !choice->hide_ghost && !over_capacity){
  sr_ui->dos_ghost_crc=sr_crc32(0,header,sizeof header);
  unsigned char block[64*SR_DOS_FRAME];
  for(unsigned at=0;ok && at<candidate.count;){
   unsigned n=candidate.count-at;
   if(n>64)n=64;
   ok=fread(block,SR_DOS_FRAME,n,file)==n;
   if(ok)sr_ui->dos_ghost_crc=sr_crc32(sr_ui->dos_ghost_crc,block,n*SR_DOS_FRAME);
   for(unsigned i=0;ok && i<n && at+i+1<candidate.count;i++){
    sr_dos_sample sample;
    sr_dos_unpack(block+i*SR_DOS_FRAME,&sample);
    ok=sr_dos_sample_valid(&sample,candidate.header+8+168*candidate.pilot);
   }
   at+=n;
  }
  if(ok)candidate.damage_fix=replay_mark_read(file);
 }
 fclose(file);
 if(!ok){sr_ui->invalid_dos_ghost=1;return;}
 snprintf(candidate.filename,sizeof candidate.filename,"%s",name);
 snprintf(candidate.local_file,sizeof candidate.local_file,"%s",local);
 *dos=candidate;
 if(over_capacity)choice->hide_ghost=1;
 choice->condition=dos->race.condition;
 choice->laps=dos->race.laps;
 choice->difficulty=dos->race.difficulty;
 choice->disable_damage=dos->race.disable_damage;
 choice->music=dos->race.music;
}

int sr_attack_plan(int track,const os_rally_paths*paths)
{
 memset(&sr_attack,0,sizeof sr_attack);sr_attack.place=1;
 if(!sr_ui || !sr_ui->order.from_menu || sr_ui->order.choice.mode!=SR_TIME_ATTACK)return 1;
 if(os_flow_loading()){
  /* A state's race begun again: which ghost drives, if one does, and on which side the player
   * starts are as that race found them (sr_ui->ghost_found, race_side: kept with what the race
   * was begun with).  The ghost's controls come with the state. */
  if(sr_ui->order.replay || !sr_ui->ghost_found)return 1;
  sr_attack.info=sr_ui->ghost_info;
  if(sr_ui->ghost_found==2){
   sr_attack.private_inputs=sr_attack.inputs=calloc(1,SR_ATTACK_ROOM);
   if(!sr_attack.inputs)return 0;
  }else sr_attack.inputs=sr_record_storage;
  sr_attack.active=1;
  return 1;
 }
 sr_ui->ghost_found=0;
 /* 0x2c2b1 reserves both slots even without a saved lap. The fresh
  * driver is entrant zero, whose reversed grid slot is one. Replays
  * carry the side on which their input was actually recorded. */
 sr_ui->race_side=1;
 if(sr_ui->order.replay){sr_replay_info info;if(!sr_ui_replay_inspect(track,&info))return 0;sr_ui->race_side=info.start_side;return 1;}
 const sr_dos_playback *dos=&sr_ui->dos_ghost;
 if(dos->count && (sr_ui->order.choice.hide_ghost || !sr_attack_native_winner(track,paths))){
  /* 0x2810d rebuilds the grid after reading the header. Both saved rows
   * can contain slot five when the second driver wins. */
  int side=1-dos->pilot;
  sr_ui->race_side=1-side;
  if(sr_ui->order.choice.hide_ghost)return 1;
  if(!sr_record_storage ||
     (dos->count<sr_storage_slots/2 && !sr_read_dos_records(dos,sr_record_storage,sr_storage_slots/2))){
   snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_REPLAY_MISSING));
   return 0;
  }
  if(dos->count>=sr_storage_slots/2){sr_ui->order.choice.hide_ghost=1;return 1;}
  sr_attack.inputs=sr_record_storage;
  sr_attack.info=(sr_replay_info){.choice=dos->race,.frames=dos->count-1,.start_side=side,.version=SR_PRIVATE_REPLAY_VERSION,.damage_fix=dos->damage_fix};
  sr_attack.active=1;
  printf("Rally DOS ghost: loaded %s pilot=%d records=%u side=%d player_side=%d\n",
         dos->filename,dos->pilot,dos->count,side,sr_ui->race_side);
  return 1;
 }
 if(sr_ui->order.choice.hide_ghost)return 1;
 char name[1200];sr_attack_path(name,sizeof name,track,0);sr_replay_info info;uint32_t state;
 FILE*check=fopen(name,"rb");if(!check)return 1;fclose(check);
 uint32_t content=sr_ui_content_crc(paths,track);
 if(!sr_ui_replay_read(name,&info,&state) || info.choice.mode!=SR_TIME_ATTACK || info.choice.track!=track || info.content_crc!=content){sr_attack.preserve_existing=1;printf("Rally ghost: incompatible file preserved\n");return 1;}
 if(info.choice.condition!=sr_ui->order.choice.condition || info.choice.laps!=sr_ui->order.choice.laps)return 1;
 if(info.frames>SR_ATTACK_FRAMES){sr_attack.preserve_existing=1;printf("Rally ghost: incompatible file preserved\n");return 1;}
 /* (the room is always the same: a state holds it, engine/state.h) */
 unsigned char*inputs=calloc(1,SR_ATTACK_ROOM);if(!inputs)return 0;FILE*f=fopen(name,"rb");int ok=f && !fseek(f,80,SEEK_SET) && fread(inputs,24,info.frames,f)==info.frames;if(f)fclose(f);if(!ok){free(inputs);return 0;}
 sr_attack.private_inputs=sr_attack.inputs=inputs;sr_attack.info=info;sr_attack.expected_state=state;sr_attack.content=content;sr_attack.active=1;sr_ui->race_side=1-info.start_side;
 sr_ui->private_ghost=1;
 printf("Rally ghost: loaded track=%d frames=%u side=%d player_side=%d\n",track,info.frames,info.start_side,sr_ui->race_side);return 1;
}
static int sr_attack_advance(sr_session *session,const sr_world *world,const sr_replay_frame *frame)
{
 sr_local_input input={frame->pedals,frame->steer,frame->analog,0};
 return sr_session_tick_players(session,world,&input,1,frame->pilot,frame->ticks);
}

static int sr_attack_step(sr_session *s,const sr_world *world)
{
 const sr_dos_playback *dos=&sr_ui->dos_ghost;
 if(!sr_ui->private_ghost && dos->count){
  sr_dos_sample frame;
  sr_local_input input={0};
  sr_dos_unpack(sr_attack.inputs+s->frames*SR_DOS_FRAME,&frame);
  sr_dos_controls(dos,&frame,&input.pedals,&input.steer);
  return sr_session_replay_tick(s,world,&input,frame.clock,dos->steering_kind);
 }
 sr_replay_frame frame;
 return sr_replay_frame_decode(&frame,sr_attack.inputs+s->frames*24,24) &&
        sr_attack_advance(s,world,&frame);
}
void sr_attack_rank(void)
{
 if(!sr_attack.ready || sr_ui->private_ghost || !sr_ui->dos_ghost.count)return;
 int live=1-sr_ui->race_side;
 sr_session *drivers[2];
 drivers[live]=&sr_race_session;
 drivers[1-live]=&sr_attack.session;
 sr_competitor rows[2]={0};
 for(int i=0;i<2;i++){
  drivers[i]->attack_driver=i;
  drivers[i]->attack_peer=drivers[1-i];
  rows[i].progress=drivers[i]->cursor[0].progress;
  rows[i].flags=drivers[i]->timing[0].flags;
  rows[i].place=drivers[i]->attack_place;
 }
 sr_competition_rank(rows,2);
 for(int i=0;i<2;i++)drivers[i]->attack_place=rows[i].place;
 sr_attack.place=rows[live].place;
}
int sr_attack_tick(const sr_world*w)
{
 if(!sr_attack.ready || !sr_attack.active)return 1;sr_session*s=&sr_attack.session;
 unsigned before=s->frames;
 /* 0x243f6 tests the current ghost clock before consuming the next record. */
 while(s->clock<sr_race_session.clock && s->frames<sr_attack.info.frames){
  if(!sr_attack_step(s,w))return 0;
 }
 if(!sr_ui->private_ghost && sr_ui->dos_ghost.count){
  /* 0x24410 keeps advancing the finished ghost with neutral controls.
   * The input cursor stays on the last slot. A draw that consumed a
   * record retains its clocks until the live pair is restored at 0x244d1. */
  sr_clock_sample clock=s->frames==before?sr_race_session.time:s->time;
  while(s->clock<sr_race_session.clock){
   sr_local_input neutral={0};
   s->timing[0].flags|=1;
   s->timing[0].finish_delay=0;
   if(!sr_session_replay_tick(s,w,&neutral,clock,sr_ui->dos_ghost.steering_kind))return 0;
   if(!sr_attack.verified){
    printf("Rally ghost: verified=1 frames=%u\n",s->frames);
    sr_attack.verified=1;
   }
  }
 }else if(s->frames==sr_attack.info.frames && !sr_attack.verified){
  if(!(s->timing[0].flags&1) || sr_ui_session_crc(s)!=sr_attack.expected_state){fprintf(stderr,"Rally ghost: state verification failed\n");return 0;}
  sr_attack.best_time=s->timing[0].race_time;
  printf("Rally ghost: verified=1 frames=%u\n",s->frames);
  sr_attack.verified=1;
 }
 if(!sr_ui->private_ghost && sr_ui->dos_ghost.count)return 1;
 const sr_session*p=&sr_race_session;
 sr_attack.place=s->cursor[0].progress>p->cursor[0].progress?2:1;
 if(s->timing[0].flags&1)sr_attack.place=(p->timing[0].flags&1) && p->timing[0].race_time<s->timing[0].race_time?1:2;
 return 1;
}
void sr_attack_keep(const sr_session*s)
{
 if(!sr_ui || sr_attack.preserve_existing || sr_ui->order.replay || sr_ui->order.choice.hide_ghost || sr_ui->order.choice.mode!=SR_TIME_ATTACK || !(s->timing[0].flags&1) || (sr_attack.active && sr_attack.place!=1))return;
 char source[1200],temporary[1200],destination[1200];sr_ui_replay_path(source,sizeof source,sr_ui->order.choice.track,0);sr_attack_path(temporary,sizeof temporary,sr_ui->order.choice.track,1);sr_attack_path(destination,sizeof destination,sr_ui->order.choice.track,0);
 sr_replay_info verified;uint32_t expected;if(!sr_ui_replay_read(source,&verified,&expected) || verified.frames!=s->frames || expected!=sr_ui_session_crc(s))return;
 FILE*in=fopen(source,"rb");if(!in)return;FILE*out=fopen(temporary,"wb");if(!out){fclose(in);return;}unsigned char buffer[8192];size_t n;int ok=1;
 while((n=fread(buffer,1,sizeof buffer,in)))if(fwrite(buffer,1,n,out)!=n){ok=0;break;}
 if(ferror(in))ok=0;fclose(in);if(fflush(out) || fsync(fileno(out)))ok=0;if(fclose(out))ok=0;
 if(ok && !rename(temporary,destination)){
  sr_attack.kept_private=1;sr_attack.winner_inputs=verified.input_crc;sr_attack.winner_state=expected;
  printf("Rally ghost: kept track=%d frames=%u side=%d\n",sr_ui->order.choice.track,s->frames,sr_ui->race_side);
 }
}

int sr_attack_validate(const sr_world*w)
{
 if(!sr_attack.active || !sr_ui->private_ghost)return 1;sr_session verified=sr_attack.session;
 for(unsigned i=0;i<sr_attack.info.frames;i++){
  if(!sr_attack_step(&verified,w))return 0;
 }
 if(!(verified.timing[0].flags&1) || sr_ui_session_crc(&verified)!=sr_attack.expected_state)return 0;
 sr_attack.best_time=verified.timing[0].race_time;printf("Rally ghost: validated=1 time=%.4f\n",sr_attack.best_time);return 1;
}
void sr_attack_result(void)
{
 if(!sr_ui)return;sr_ui->ghost_present=sr_attack.active;
 if(sr_attack.active){
  if(!sr_ui->private_ghost){
   sr_ui->places[0]=sr_attack.place;
   sr_ui->places[1]=sr_attack.session.attack_place;
   sr_ui->times[1]=sr_attack.session.timing[0].race_time;
  }else{
   int won=sr_ui->times[0]<sr_attack.best_time;
   sr_ui->places[0]=won?1:2;sr_ui->places[1]=won?2:1;sr_ui->times[1]=sr_attack.best_time;
  }
 }
}

/* what the race in hand found of a ghost, kept for a state's race that is begun again
 * (sr_attack_plan): said when the race is ready, the ghost proved or put aside */
void sr_attack_found(void)
{
 if(!sr_ui)return;
 sr_ui->ghost_found=sr_attack.active?(sr_ui->private_ghost?2:1):0;
 sr_ui->ghost_info=sr_attack.info;
}

/* THE TIME ATTACK'S STATE (engine/state.h): the ghost's race, where it stands against the
 * player's, and the controls of a ghost of the port's own (one of the game's is in the room of
 * the game's records, sr_save_host.c).  Which room the controls are in, the ghost's object and
 * its shadow are the beginning's to give. */
void sr_attack_state_list(os_state *io)
{
 static const size_t outside[]={
  offsetof(struct sr_attack,session)+offsetof(sr_session,path)+offsetof(sr_path,bytes),
  offsetof(struct sr_attack,session)+offsetof(sr_session,path)+sizeof(sr_path)+offsetof(sr_path,bytes),
  offsetof(struct sr_attack,session)+offsetof(sr_session,metrics),
  offsetof(struct sr_attack,session)+offsetof(sr_session,metrics)+sizeof(void*),
  offsetof(struct sr_attack,session)+offsetof(sr_session,attack_peer),
  offsetof(struct sr_attack,session)+offsetof(sr_session,track_observer),
  offsetof(struct sr_attack,session)+offsetof(sr_session,track_observer_user),
  offsetof(struct sr_attack,session)+offsetof(sr_session,ai_observer),
  offsetof(struct sr_attack,session)+offsetof(sr_session,ai_observer_user),
  offsetof(struct sr_attack,inputs),offsetof(struct sr_attack,private_inputs),
  offsetof(struct sr_attack,vehicle),offsetof(struct sr_attack,shadow),
  offsetof(struct sr_attack,pose)+offsetof(car_pose,wheel_anchor)};
 os_state_outside(io,&sr_attack,sizeof sr_attack,outside,sizeof outside/sizeof *outside);
 sr_session_peer_state(io,&sr_attack.session);
 os_state_block(io,sr_attack.private_inputs,SR_ATTACK_ROOM);
}
