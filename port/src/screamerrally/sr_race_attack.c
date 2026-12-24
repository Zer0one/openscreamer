#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "engine/content_profile.h"
#include "host/port.h"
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
struct rally_attack rally_attack;
static void rally_attack_path(char*out,size_t n,int track,int temporary)
{snprintf(out,n,"%s/openscreamer.rally.ghost%d.%s",os_home_dir(),track,temporary?"tmp":"osr");}

/* A native recording can contain a mid-race switch of steering type.
 * A DOS recording has one controller bank for the driver's entire race.
 * Remember which private winner superseded this particular DOS file. */
static int rally_attack_native_winner(int track,const os_rally_paths *paths)
{
 char path[1200];
 snprintf(path,sizeof path,"%s/openscreamer.rally.ghost%d.winner",os_home_dir(),track);
 FILE *file=fopen(path,"rb");
 if(!file)return 0;
 unsigned char link[16];
 int ok=fread(link,1,sizeof link,file)==sizeof link && fgetc(file)==EOF && !ferror(file);
 fclose(file);
 if(!ok || memcmp(link,"WIN1",4) || rally_ui_get32(link+4)!=rally_ui->dos_ghost_crc)return 0;
 rally_attack_path(path,sizeof path,track,0);
 rally_replay_info info;uint32_t state;
 return rally_ui_replay_read(path,&info,&state) && info.choice.mode==RALLY_TIME_ATTACK &&
        info.choice.track==track && info.choice.laps==rally_ui->race.laps &&
        info.choice.condition==rally_ui->race.condition && info.content_crc==rally_ui_content_crc(paths,track) &&
        info.input_crc==rally_ui_get32(link+8) && state==rally_ui_get32(link+12);
}
void rally_attack_prefer_native(void)
{
 if(!rally_attack.kept_private || !rally_ui->dos_ghost.count)return;
 char path[1200],tmp[1250];
 snprintf(path,sizeof path,"%s/openscreamer.rally.ghost%d.winner",os_home_dir(),rally_ui->race.track);
 snprintf(tmp,sizeof tmp,"%s.%ld",path,(long)getpid());
 FILE *file=fopen(tmp,"wb");if(!file)return;
 unsigned char link[16]="WIN1";
 rally_dos_store(link+4,rally_ui->dos_ghost_crc);
 rally_dos_store(link+8,rally_attack.winner_inputs);
 rally_dos_store(link+12,rally_attack.winner_state);
 int ok=fwrite(link,1,sizeof link,file)==sizeof link && !fflush(file) && !fsync(fileno(file));
 if(fclose(file))ok=0;
 if(!ok || rename(tmp,path))remove(tmp);
}

/* 0x262d3 uses the zero-based physical circuit number. The reader keeps the
 * local driver's 44-byte setup and local detail/volume settings. Race-wide
 * weather, duration and difficulty come from the stored race descriptor. */
void rally_attack_select(rally_choice *choice)
{
 rally_dos_playback *dos=&rally_ui->dos_ghost;
 memset(dos,0,sizeof *dos);
 char name[16],local[1200];
 snprintf(name,sizeof name,"ATTACK%d.RPL",choice->track-1);
 int n=snprintf(local,sizeof local,"%s/openscreamer.rally.replays/%s",os_home_dir(),name);
 if(n<0 || (size_t)n>=sizeof local)return;
 FILE *file=fopen(local,"rb");
 if(!file)file=os_replay_open(name);
 if(!file)return;
 unsigned char header[RALLY_DOS_HEADER];
 rally_dos_playback candidate;
 int ok=fread(header,1,sizeof header,file)==sizeof header &&
        rally_dos_header(&candidate,header,choice,1) && candidate.race.track==choice->track;
 /* Disabled playback branches before the original body read at 0x2a27c.
  * For enabled playback, validate before applying the external race setup. */
 int over_capacity=ok && candidate.count>=RALLY_DOS_CAPACITY/2;
 if(ok && !choice->hide_ghost && !over_capacity){
  rally_ui->dos_ghost_crc=rally_crc32(0,header,sizeof header);
  unsigned char block[64*RALLY_DOS_FRAME];
  for(unsigned at=0;ok && at<candidate.count;){
   unsigned n=candidate.count-at;
   if(n>64)n=64;
   ok=fread(block,RALLY_DOS_FRAME,n,file)==n;
   if(ok)rally_ui->dos_ghost_crc=rally_crc32(rally_ui->dos_ghost_crc,block,n*RALLY_DOS_FRAME);
   for(unsigned i=0;ok && i<n && at+i+1<candidate.count;i++){
    rally_dos_sample sample;
    rally_dos_unpack(block+i*RALLY_DOS_FRAME,&sample);
    ok=rally_dos_sample_valid(&sample,candidate.header+8+168*candidate.pilot);
   }
   at+=n;
  }
 }
 fclose(file);
 if(!ok){rally_ui->invalid_dos_ghost=1;return;}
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

int rally_attack_plan(int track,const os_rally_paths*paths)
{
 memset(&rally_attack,0,sizeof rally_attack);rally_attack.place=1;
 if(!rally_ui || !rally_ui->from_menu || rally_ui->race.mode!=RALLY_TIME_ATTACK)return 1;
 /* 0x2c2b1 reserves both slots even without a saved lap. The fresh
  * driver is entrant zero, whose reversed grid slot is one. Replays
  * carry the side on which their input was actually recorded. */
 rally_ui->race_side=1;
 if(rally_ui->replaying){rally_replay_info info;if(!rally_ui_replay_inspect(track,&info))return 0;rally_ui->race_side=info.start_side;return 1;}
 const rally_dos_playback *dos=&rally_ui->dos_ghost;
 if(dos->count && (rally_ui->race.hide_ghost || !rally_attack_native_winner(track,paths))){
  /* 0x2810d rebuilds the grid after reading the header. Both saved rows
   * can contain slot five when the second driver wins. */
  int side=1-dos->pilot;
  rally_ui->race_side=1-side;
  if(rally_ui->race.hide_ghost)return 1;
  if(!rally_record_storage ||
     (dos->count<rally_storage_slots/2 && !rally_read_dos_records(dos,rally_record_storage,rally_storage_slots/2))){
   snprintf(rally_ui->message,sizeof rally_ui->message,"REPLAY ASSENTE O NON COMPATIBILE");
   return 0;
  }
  if(dos->count>=rally_storage_slots/2){rally_ui->race.hide_ghost=1;return 1;}
  rally_attack.inputs=rally_record_storage;
  rally_attack.info=(rally_replay_info){.choice=dos->race,.frames=dos->count-1,.start_side=side,.version=RALLY_PRIVATE_REPLAY_VERSION};
  rally_attack.active=1;
  printf("Rally DOS ghost: loaded %s pilot=%d records=%u side=%d player_side=%d\n",
         dos->filename,dos->pilot,dos->count,side,rally_ui->race_side);
  return 1;
 }
 if(rally_ui->race.hide_ghost)return 1;
 char name[1200];rally_attack_path(name,sizeof name,track,0);rally_replay_info info;uint32_t state;
 FILE*check=fopen(name,"rb");if(!check)return 1;fclose(check);
 uint32_t content=rally_ui_content_crc(paths,track);
 if(!rally_ui_replay_read(name,&info,&state) || info.choice.mode!=RALLY_TIME_ATTACK || info.choice.track!=track || info.content_crc!=content){rally_attack.preserve_existing=1;printf("Rally ghost: incompatible file preserved\n");return 1;}
 if(info.choice.condition!=rally_ui->race.condition || info.choice.laps!=rally_ui->race.laps)return 1;
 unsigned char*inputs=malloc((size_t)info.frames*24);if(!inputs)return 0;FILE*f=fopen(name,"rb");int ok=f && !fseek(f,80,SEEK_SET) && fread(inputs,24,info.frames,f)==info.frames;if(f)fclose(f);if(!ok){free(inputs);return 0;}
 rally_attack.private_inputs=rally_attack.inputs=inputs;rally_attack.info=info;rally_attack.expected_state=state;rally_attack.content=content;rally_attack.active=1;rally_ui->race_side=1-info.start_side;
 rally_ui->private_ghost=1;
 printf("Rally ghost: loaded track=%d frames=%u side=%d player_side=%d\n",track,info.frames,info.start_side,rally_ui->race_side);return 1;
}
static int rally_attack_advance(rally_session *session,const rally_world *world,const rally_replay_frame *frame)
{
 rally_local_input input={frame->pedals,frame->steer,frame->analog,0};
 return rally_session_tick_players(session,world,&input,1,frame->pilot,frame->ticks);
}

static int rally_attack_step(rally_session *s,const rally_world *world)
{
 const rally_dos_playback *dos=&rally_ui->dos_ghost;
 if(!rally_ui->private_ghost && dos->count){
  rally_dos_sample frame;
  rally_local_input input={0};
  rally_dos_unpack(rally_attack.inputs+s->frames*RALLY_DOS_FRAME,&frame);
  rally_dos_controls(dos,&frame,&input.pedals,&input.steer);
  return rally_session_replay_tick(s,world,&input,frame.clock,dos->steering_kind);
 }
 rally_replay_frame frame;
 return rally_replay_frame_decode(&frame,rally_attack.inputs+s->frames*24,24) &&
        rally_attack_advance(s,world,&frame);
}
void rally_attack_rank(void)
{
 if(!rally_attack.ready || rally_ui->private_ghost || !rally_ui->dos_ghost.count)return;
 int live=1-rally_ui->race_side;
 rally_session *drivers[2];
 drivers[live]=&rally_race_session;
 drivers[1-live]=&rally_attack.session;
 rally_competitor rows[2]={0};
 for(int i=0;i<2;i++){
  drivers[i]->attack_driver=i;
  drivers[i]->attack_peer=drivers[1-i];
  rows[i].progress=drivers[i]->cursor[0].progress;
  rows[i].flags=drivers[i]->timing[0].flags;
  rows[i].place=drivers[i]->attack_place;
 }
 rally_competition_rank(rows,2);
 for(int i=0;i<2;i++)drivers[i]->attack_place=rows[i].place;
 rally_attack.place=rows[live].place;
}
int rally_attack_tick(const rally_world*w)
{
 if(!rally_attack.ready || !rally_attack.active)return 1;rally_session*s=&rally_attack.session;
 unsigned before=s->frames;
 /* 0x243f6 tests the current ghost clock before consuming the next record. */
 while(s->clock<rally_race_session.clock && s->frames<rally_attack.info.frames){
  if(!rally_attack_step(s,w))return 0;
 }
 if(!rally_ui->private_ghost && rally_ui->dos_ghost.count){
  /* 0x24410 keeps advancing the finished ghost with neutral controls.
   * The input cursor stays on the last slot. A draw that consumed a
   * record retains its clocks until the live pair is restored at 0x244d1. */
  rally_clock_sample clock=s->frames==before?rally_race_session.time:s->time;
  while(s->clock<rally_race_session.clock){
   rally_local_input neutral={0};
   s->timing[0].flags|=1;
   s->timing[0].finish_delay=0;
   if(!rally_session_replay_tick(s,w,&neutral,clock,rally_ui->dos_ghost.steering_kind))return 0;
   if(!rally_attack.verified){
    printf("Rally ghost: verified=1 frames=%u\n",s->frames);
    rally_attack.verified=1;
   }
  }
 }else if(s->frames==rally_attack.info.frames && !rally_attack.verified){
  if(!(s->timing[0].flags&1) || rally_ui_session_crc(s)!=rally_attack.expected_state){fprintf(stderr,"Rally ghost: state verification failed\n");return 0;}
  rally_attack.best_time=s->timing[0].race_time;
  printf("Rally ghost: verified=1 frames=%u\n",s->frames);
  rally_attack.verified=1;
 }
 if(!rally_ui->private_ghost && rally_ui->dos_ghost.count)return 1;
 const rally_session*p=&rally_race_session;
 rally_attack.place=s->cursor[0].progress>p->cursor[0].progress?2:1;
 if(s->timing[0].flags&1)rally_attack.place=(p->timing[0].flags&1) && p->timing[0].race_time<s->timing[0].race_time?1:2;
 return 1;
}
void rally_attack_keep(const rally_session*s)
{
 if(!rally_ui || rally_attack.preserve_existing || rally_ui->replaying || rally_ui->race.hide_ghost || rally_ui->race.mode!=RALLY_TIME_ATTACK || !(s->timing[0].flags&1) || (rally_attack.active && rally_attack.place!=1))return;
 char source[1200],temporary[1200],destination[1200];rally_ui_replay_path(source,sizeof source,rally_ui->race.track,0);rally_attack_path(temporary,sizeof temporary,rally_ui->race.track,1);rally_attack_path(destination,sizeof destination,rally_ui->race.track,0);
 rally_replay_info verified;uint32_t expected;if(!rally_ui_replay_read(source,&verified,&expected) || verified.frames!=s->frames || expected!=rally_ui_session_crc(s))return;
 FILE*in=fopen(source,"rb");if(!in)return;FILE*out=fopen(temporary,"wb");if(!out){fclose(in);return;}unsigned char buffer[8192];size_t n;int ok=1;
 while((n=fread(buffer,1,sizeof buffer,in)))if(fwrite(buffer,1,n,out)!=n){ok=0;break;}
 if(ferror(in))ok=0;fclose(in);if(fflush(out) || fsync(fileno(out)))ok=0;if(fclose(out))ok=0;
 if(ok && !rename(temporary,destination)){
  rally_attack.kept_private=1;rally_attack.winner_inputs=verified.input_crc;rally_attack.winner_state=expected;
  printf("Rally ghost: kept track=%d frames=%u side=%d\n",rally_ui->race.track,s->frames,rally_ui->race_side);
 }
}

int rally_attack_validate(const rally_world*w)
{
 if(!rally_attack.active || !rally_ui->private_ghost)return 1;rally_session verified=rally_attack.session;
 for(unsigned i=0;i<rally_attack.info.frames;i++){
  if(!rally_attack_step(&verified,w))return 0;
 }
 if(!(verified.timing[0].flags&1) || rally_ui_session_crc(&verified)!=rally_attack.expected_state)return 0;
 rally_attack.best_time=verified.timing[0].race_time;printf("Rally ghost: validated=1 time=%.4f\n",rally_attack.best_time);return 1;
}
void rally_attack_result(void)
{
 if(!rally_ui)return;rally_ui->ghost_present=rally_attack.active;
 if(rally_attack.active){
  if(!rally_ui->private_ghost){
   rally_ui->places[0]=rally_attack.place;
   rally_ui->places[1]=rally_attack.session.attack_place;
   rally_ui->times[1]=rally_attack.session.timing[0].race_time;
  }else{
   int won=rally_ui->times[0]<rally_attack.best_time;
   rally_ui->places[0]=won?1:2;rally_ui->places[1]=won?2:1;rally_ui->times[1]=rally_attack.best_time;
  }
 }
}
