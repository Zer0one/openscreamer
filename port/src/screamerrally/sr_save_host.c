#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "engine/content_profile.h"
#include "engine/flow.h"
#include "engine/player_input.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/port.h"
#include "common/sound.h"
#include "common/own_texts.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_replay_dos.h"
#include "common/replay_mark.h"
#include "common/detail.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_sim_tables.h"

/* Standalone files/UI adapter. Frontend-neutral state and codecs live in
 * sr_menu_state.c; no original executable or S2 menu runtime is used here. */
sr_ui_state*sr_ui;
/* A race's controls in the port's own form, 24 bytes a frame of the race: the race in hand as
 * it is driven (sr_public_record), or the one seen again (sr_public_replay).  They are held in
 * memory while the race goes, so that a state holds them (engine/state.h), and the file is
 * written whole when the race is over. */
enum { SR_PUBLIC_FRAMES=100000, SR_PUBLIC_ROOM=SR_PUBLIC_FRAMES*24 };
int sr_public_record,sr_public_replay;
static unsigned char *sr_public_bytes;      /* SR_PUBLIC_ROOM of them, the part's: sr_ui_replay_begin */
static unsigned sr_public_at;               /* seen again: the next frame to take */
uint32_t sr_public_crc,sr_public_content,sr_public_frames,sr_public_expected_state;
static int sr_public_error;
sr_dos_cursor sr_ranked_cursor;
sr_dos_recording sr_recording;
unsigned char *sr_record_storage;
unsigned sr_storage_slots;
static unsigned char sr_record_header[SR_DOS_HEADER];
int sr_record_usable;
sr_ui_state*sr_ui_state_get(void)
{
 sr_ui_state*k=os_slot_kept(12,sizeof *k);if(!k)return NULL;sr_ui=k;
 if(!k->loaded){
  k->random_state=1;
  k->menu_cd_track=3;
  k->cd_toc=cd_audio_rally_toc(k->cd_toc);
  k->cd_tray_open=k->cd_toc.status==RALLY_CD_DATA_ONLY || k->cd_toc.status==RALLY_CD_ABSENT;
  sr_profile_init(&k->profile);
  unsigned char bytes[SR_PROFILE_BYTES+1];
  FILE *file=fopen("openscreamer.rally.profile","rb");
  if(file){
   size_t n=fread(bytes,1,sizeof bytes,file);
   int ok=!ferror(file) && sr_profile_decode(&k->profile,bytes,n);
   fclose(file);
   if(!ok){
    k->profile_error=1;
    snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_SAVES_DAMAGED));
   }
  }else{
   k->name_needed=1;
   file=os_config_open("CHOICE.DAT");
   if(file){
    size_t n=fread(bytes,1,SR_CHOICE_DISK_BYTES+1,file);
    if(!ferror(file) && sr_profile_from_dos(&k->profile,bytes,n))k->name_needed=0;
    else fprintf(stderr,"Rally: cannot import CONFIG/CHOICE.DAT; using fresh standalone settings\n");
    fclose(file);
   }
  }
  /* STARTL 0x2af3a reads separate CD and FX words from CHOICE. */
  for(int channel=0;channel<2;channel++){
   int gain=sr_dos_word(k->profile.scores.data+(channel?0x74:0x6c));
   k->volume[channel]=(unsigned)gain<=32767?gain:(channel?24575:32767);
  }
  k->loaded=1;
  os_flow_found();                           /* (a state's part begun again takes the profile from the record, not from the file) */
 }
 return k;
}
int sr_ui_save(void)
{
 unsigned char bytes[SR_PROFILE_BYTES];
 if(!sr_ui || sr_ui->profile_error || !sr_profile_valid(&sr_ui->profile))return 0;
 sr_profile_sync_dos(&sr_ui->profile);
 if(!sr_profile_encode(&sr_ui->profile,bytes,sizeof bytes))return 0;
 char temporary[1200],destination[1200];snprintf(temporary,sizeof temporary,"%s.%ld",os_path("openscreamer.rally.profile.tmp"),(long)getpid());snprintf(destination,sizeof destination,"%s",os_path("openscreamer.rally.profile"));
 FILE*f=fopen(temporary,"wb");if(!f)return 0;int ok=fwrite(bytes,1,sizeof bytes,f)==sizeof bytes;if(fflush(f) || fsync(fileno(f)))ok=0;if(fclose(f))ok=0;if(ok && rename(temporary,destination)==0)return 1;snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_NOT_SAVED));return 0;
}
const sr_championship *sr_ui_championship(const sr_ui_state *k)
{
 return k->link.championship?&k->link.league.now:&k->profile.championship;
}
int sr_ui_launch(sr_choice choice,int replay)
{
 if(!sr_choice_valid(&choice))return 0;
 sr_ui->roster_fifth=sr_ui->profile.fifth[choice.team];
 /* 0x2b07d clears every entrant's team. Only the model unlock is read
  * from the active garage. Saved races already carry their own setup, and their
  * own detail; a race that is driven has the one chosen now (common/detail.h). */
 if(!replay && !sr_ui->battle_active && !sr_ui->attract){
  choice.team=0;
  choice.detail=detail_own(detail_level());
  if(sr_ui->link.championship)
   choice.condition=sr_ui->link.league.now.condition=sr_link_league_weather(&sr_ui->link,&sr_ui->random_state);
  else if(choice.mode==SR_CHAMPIONSHIP && sr_ui->profile.championship.active)
   choice.condition=sr_championship_weather(&sr_ui->profile.championship,&sr_ui->random_state);
  if(choice.mode==SR_ARCADE)choice.setup=(sr_car_setup){2,2,-1,2,2,2};
  /* 0x2c2bb fixes the Time Attack distance at three laps. The selected
   * Options length independently chooses the total record at race entry. */
  if(choice.mode==SR_TIME_ATTACK){
   sr_ui->invalid_dos_ghost=0;
   sr_ui->private_ghost=0;
   choice.laps=3;
   choice.difficulty=sr_ui->last_difficulty;
   sr_attack_select(&choice);
  }
 }
 sr_ui->race_side=0;sr_race_order_give(sr_ui,&choice,replay);if(!replay){sr_ui->result=0;sr_ui->reported=0;sr_ui->champ_saved=0;sr_ui->score_ready=0;sr_ui->score_replay=0;sr_ui->replay_from_score=0;}
 /* GRAF2 menu artwork is RGB565 in every original variant. Restore the
  * selected race path before the fresh race session, including indexed Rally. */
 if(sr_ui->variant_set)os_select_renderer(sr_ui->renderer,sr_ui->highcolor);
 char dir[32],num[8];snprintf(dir,sizeof dir,"build/dec/MAP%d",choice.track);snprintf(num,sizeof num,"%d",choice.track);os_next(3,dir,num);return 1;
}
int sr_ui_launch_private(const sr_replay_info *info)
{
 if(!sr_ui_launch(info->choice,1))return 0;
 if(info->version>=9)sr_ui->roster_fifth=info->fifth;
 return 1;
}
/* The score identifies the local generation of a DOS replay. Writing the
 * new generation first keeps an evicted rank playable until the profile
 * replacement succeeds. Imported CD/install files are always read-only. */
static int sr_score_paths(char *directory,size_t dir_size,char *file,size_t file_size,
                             const char *name,const sr_score_row *score)
{
 uint32_t time;
 memcpy(&time,&score->time,sizeof time);
 int n=snprintf(directory,dir_size,"%s/openscreamer.rally.replays/%08x-%02x%02x%02x-%u-%u",
                os_release_dir(),(unsigned)time,(unsigned char)score->name[0],(unsigned char)score->name[1],
                (unsigned char)score->name[2],score->team,score->model);
 if(n<0 || (size_t)n>=dir_size)return 0;
 n=snprintf(file,file_size,"%s/%s",directory,name);
 return n>=0 && (size_t)n<file_size;
}

/* Imported score tables may repeat a replay association. Keep a private
 * generation for as long as any remaining row resolves to its filename. */
static int sr_score_still_referenced(const sr_choice_disk *disk,int group,const sr_score_row *old)
{
 for(int i=0;i<SR_SCORE_SLOTS;i++){
  sr_score_row row;
  if(sr_score_read(disk,group,i,&row) && row.replay==old->replay && row.time==old->time &&
     row.team==old->team && row.model==old->model && !memcmp(row.name,old->name,3))return 1;
 }
 return 0;
}

static FILE *sr_score_open(const sr_dos_playback *dos)
{
 FILE *file=fopen(dos->local_file,"rb");
 return file?file:os_replay_open(dos->filename);
}

int sr_ui_launch_ranked(int length,int category,int circuit,const sr_score_row *score)
{
 unsigned id=score->replay;
 if(id<1 || id>SR_SCORE_SLOTS)return 0;
 char name[16],directory[1100],local[1200];
 snprintf(name,sizeof name,"REP%d%d%d%c.RPL",length,category,circuit,'A'+(int)id);
 if(!sr_score_paths(directory,sizeof directory,local,sizeof local,name,score))return 0;
 FILE *file=fopen(local,"rb");
 if(!file)file=os_replay_open(name);
 unsigned char header[SR_DOS_HEADER];
 sr_dos_playback metadata;
 int ok=file && fread(header,1,sizeof header,file)==sizeof header &&
        sr_dos_header(&metadata,header,&sr_ui->profile.choice,0) &&
        fseek(file,0,SEEK_END)==0 && ftell(file)>=(long)(SR_DOS_HEADER+metadata.count*SR_DOS_FRAME);
 if(ok && !fseek(file,(long)(SR_DOS_HEADER+metadata.count*SR_DOS_FRAME),SEEK_SET))metadata.damage_fix=replay_mark_read(file);
 if(file)fclose(file);
 if(!ok || metadata.race.track!=circuit+1)return 0;
 snprintf(metadata.filename,sizeof metadata.filename,"%s",name);
 snprintf(metadata.local_file,sizeof metadata.local_file,"%s",local);
 sr_ui->dos_replay=metadata;
 sr_ui->result=0;
 return sr_ui_launch(metadata.race,1);
}

void sr_ui_reserve_replay(void)
{
 if(!sr_ui || !sr_ui->order.from_menu || sr_ui->battle_active || sr_ui->link.racing || sr_ui->attract ||
    sr_ui->order.choice.mode==SR_FREE_DRIVING || (sr_ui->order.replay && !sr_ui->dos_replay.count))return;
 unsigned slots=sr_dos_slots(3000000);
 if(slots<200)return;
 sr_record_storage=malloc((size_t)slots*SR_DOS_FRAME);
 if(sr_record_storage)sr_storage_slots=slots;
}

int sr_read_dos_records(const sr_dos_playback *dos,unsigned char *records,unsigned limit)
{
 if(!records || dos->count>=limit)return 0;
 if(os_flow_loading())return 1;             /* a state's race begun again: the records come with the state */
 FILE *file=sr_score_open(dos);
 unsigned char header[SR_DOS_HEADER];
 size_t size=(size_t)dos->count*SR_DOS_FRAME;
 int ok=file && fread(header,1,sizeof header,file)==sizeof header &&
        !memcmp(header,dos->header,sizeof header) && fread(records,1,size,file)==size;
 if(file)fclose(file);
 for(unsigned i=0;ok && i+1<dos->count;i++){
  sr_dos_sample sample;
  sr_dos_unpack(records+i*SR_DOS_FRAME,&sample);
  ok=sr_dos_sample_valid(&sample,dos->header+8+168*dos->pilot);
 }
 return ok;
}

static int sr_ui_open_ranked(void)
{
 const sr_dos_playback *dos=&sr_ui->dos_replay;
 if(!sr_read_dos_records(dos,sr_record_storage,sr_storage_slots)){
  snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_REPLAY_MISSING));
  return 0;
 }
 sr_ranked_cursor=(sr_dos_cursor){.records=sr_record_storage,.count=dos->count};
 sr_public_frames=dos->count-1;
 return 1;
}

int sr_ui_battle_launch(sr_ui_state *ui)
{
 sr_choice race=ui->profile.choice;
 const sr_battle_start *battle=&ui->battle;
 race.mode=SR_ARCADE;
 race.track=battle->track+1;
 race.team=0;
 race.car=battle->models[0];
 race.automatic=battle->automatic[0];
 race.setup=battle->standard;
 race.condition=0;
 ui->battle_active=1;
 if(sr_ui_launch(race,0))return 1;
 ui->battle_active=0;
 return 0;
}
/* STARTL 0x31e7e and 0x31f77 keep the next demo circuit in word 0x68 of the
 * CHOICE block, so the rotation continues from the previous session. */
unsigned sr_ui_attract_index(const sr_ui_state *ui)
{
 unsigned index = (unsigned)sr_dos_word(ui->profile.scores.data + 0x68);
 return index < 3 ? index : 0;
}
/* STARTL 0x31e44 prepares a separate race description. Player profile and
 * championship state must survive every iteration of the attract loop. */
int sr_ui_attract_launch(sr_ui_state *ui)
{
 static const int tracks[] = {3, 4, 5};
 sr_choice race = ui->profile.choice;
 race.mode = SR_ARCADE;
 race.track = tracks[sr_ui_attract_index(ui)];
 /* 0x31ea5 selects the first SKILLS row regardless of the player profile. */
 race.difficulty = 0;
 race.team = race.car = race.condition = 0;
 race.setup = (sr_car_setup){2, 2, -1, 2, 2, 2};
 ui->attract = 1;
 ui->startup_seen = 1;
 if (!sr_ui_launch(race, 0)) { ui->attract = 0; return 0; }
 return 1;
}
uint32_t sr_ui_content_crc(const os_rally_paths*p,int track)
{
 char files[12][128];snprintf(files[0],128,"build/dec/GAME/CARS.DTR");snprintf(files[1],128,"build/dec/GAME/MISC.DTR");snprintf(files[2],128,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);snprintf(files[3],128,"build/dec/MAP%d/MAP%dOPP.SPL",track,track);snprintf(files[4],128,"%s/%s.UNR",p->graphics,p->geometry);snprintf(files[5],128,"%s",p->materials);snprintf(files[6],128,"%s/%s.MMP",p->graphics,p->geometry);
 /* Existing input replays fingerprint the clear-weather meshes. The original
  * alternate meshes change the artwork while retaining the same physics.
  * Keep the existing signature only when the decoded simulation data agrees. */
 for(int i=0;i<5;i++){
  char base[128];snprintf(base,sizeof base,"build/dec/CARS10%d/AUTO%d.3DX",os_highcolor()?2:1,i+1);
  snprintf(files[7+i],128,"%s/AUTO%d.3DX",p->cars,i+1);
  if(strcmp(base,files[7+i])){
   sr_model a,b;size_t na=0,nb=0;
   unsigned char *clear=sr_read_content(base,&na),*actual=sr_read_content(files[7+i],&nb);
   if(sr_model_read(clear,na,&a) && sr_model_read(actual,nb,&b) && !memcmp(&a,&b,sizeof a))
    snprintf(files[7+i],128,"%s",base);
   free(clear);free(actual);
  }
 }
 uint32_t crc=0;for(int i=0;i<12;i++){FILE*f=fopen(files[i],"rb");if(!f){fprintf(stderr,"Rally replay: missing content identity input %s\n",files[i]);return 0;}unsigned char b[8192];size_t n;while((n=fread(b,1,sizeof b,f)))crc=sr_crc32(crc,b,n);int bad=ferror(f);fclose(f);if(bad)return 0;}return crc;
}
void sr_ui_replay_path(char*out,size_t n,int track,int temporary)
{
 if(temporary)snprintf(out,n,"%s/openscreamer.rally.replay%d.tmp.%ld",os_release_dir(),track,(long)getpid());
 else snprintf(out,n,"%s/openscreamer.rally.replay%d.osr",os_release_dir(),track);
}
void sr_ui_put32(unsigned char*p,uint32_t x){for(int i=0;i<4;i++)p[i]=(unsigned char)(x>>(8*i));}
uint32_t sr_ui_get32(const unsigned char*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
uint32_t sr_ui_session_crc(const sr_session*s)
{
 uint32_t crc=0;unsigned char b[4];
 for(int i=0;i<s->count;i++){
  const sr_drive*d=s->car+i;for(int j=0;j<3;j++){sr_ui_put32(b,(uint32_t)d->body.position[j]);crc=sr_crc32(crc,b,4);uint32_t f;memcpy(&f,d->body.angle+j,4);sr_ui_put32(b,f);crc=sr_crc32(crc,b,4);}
  float values[4]={d->body.speed,d->engine.rpm,s->timing[i].race_time,s->timing[i].best_lap};for(int j=0;j<4;j++){uint32_t f;memcpy(&f,values+j,4);sr_ui_put32(b,f);crc=sr_crc32(crc,b,4);}sr_ui_put32(b,s->finish_place[i]);crc=sr_crc32(crc,b,4);
 }return crc;
}
int sr_ui_replay_read(const char*name,sr_replay_info*info,uint32_t*state)
{
 FILE*f=fopen(name,"rb");if(!f)return 0;unsigned char h[80],frame[24],tail[16];int ok=fread(h,1,80,f)==80 && sr_replay_header_decode(info,h,80);uint32_t crc=0;
 if(ok)for(unsigned i=0;i<info->frames;i++){sr_replay_frame input;if(fread(frame,1,24,f)!=24 || !sr_replay_frame_decode(&input,frame,24) || (sr_ui_get32(h+8)<7 && input.ticks)){ok=0;break;}crc=sr_crc32(crc,frame,24);}
 if(ok)ok=fread(tail,1,16,f)==16 && !memcmp(tail,"END4",4) && sr_ui_get32(tail+8)==crc && fgetc(f)==EOF && !ferror(f);
 if(ok){info->content_crc=sr_ui_get32(tail+4);info->input_crc=crc;if(state)*state=sr_ui_get32(tail+12);}fclose(f);return ok;
}
int sr_ui_replay_inspect(int track,sr_replay_info*info)
{
 char name[1200];sr_ui_replay_path(name,sizeof name,track,0);return sr_ui_replay_read(name,info,&sr_public_expected_state) && info->choice.track==track;
}
static sr_replay_frame sr_next_input;
static int sr_read_next_input(void)
{
 if(!sr_public_replay || !sr_public_bytes || sr_public_at>=sr_public_frames)return 0;
 return sr_replay_frame_decode(&sr_next_input,sr_public_bytes+(size_t)sr_public_at++*24,24);
}
static int sr_public_room(void)
{
 free(sr_public_bytes);sr_public_bytes=calloc(1,SR_PUBLIC_ROOM);sr_public_at=0;
 return sr_public_bytes!=NULL;
}
void sr_ui_replay_close(void)
{
 free(sr_public_bytes);sr_public_bytes=NULL;sr_public_record=sr_public_replay=0;sr_public_at=0;
}
int sr_ui_replay_begin(const os_rally_paths*p,int track,sr_session *session)
{
 if(sr_ui && sr_ui->order.replay && sr_ui->dos_replay.count)return sr_ui_open_ranked();
 if(!sr_ui || !sr_ui->order.from_menu || sr_ui->battle_active || sr_ui->link.racing)return 1;sr_public_crc=0;sr_public_frames=0;sr_public_error=0;sr_public_content=sr_ui_content_crc(p,track);if(!sr_public_content)return 0;
 char name[1200];
 if(sr_ui->order.replay && os_flow_loading()){   /* a state's race begun again: the frames, their count and the cars' physics come with the state */
  sr_public_replay=sr_public_room();return sr_public_replay;
 }
 if(sr_ui->order.replay){sr_replay_info info;if(!sr_ui_replay_inspect(track,&info) || info.frames>SR_PUBLIC_FRAMES || memcmp(&info.choice,&sr_ui->order.choice,sizeof info.choice) || info.content_crc!=sr_public_content){snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_REPLAY_MISSING));return 0;}
 for(int i=0;i<session->count;i++){session->car[i].physics=sr_private_physics(info.version);session->car[i].damage_fix=info.damage_fix;}
 sr_public_frames=info.frames;sr_ui_replay_path(name,sizeof name,track,0);
 FILE *file=sr_public_room()?fopen(name,"rb"):NULL;
 sr_public_replay=file && fseek(file,80,SEEK_SET)==0 && fread(sr_public_bytes,24,info.frames,file)==info.frames;
 if(file)fclose(file);
 return sr_public_replay && sr_read_next_input();}
 sr_public_record=sr_public_room();if(!sr_public_record){snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_REPLAY_NOT_SAVED));return 1;}unsigned char h[80];sr_replay_info info={sr_ui->order.choice,1,0,0,sr_ui->race_side,SR_PRIVATE_REPLAY_VERSION,sr_ui->roster_fifth,session->car[0].damage_fix};if(!sr_replay_header_encode(&info,h,80))sr_public_error=1;return 1;
}
int sr_ui_input(sr_car_input*input,float*steer,int*analog,int*pilot,unsigned frame,unsigned*ticks)
{
 if(!sr_ui || !sr_ui->order.from_menu)return 1;unsigned char bytes[24];sr_replay_frame f={*input,*steer,*analog,*pilot,*ticks};
 if(sr_ui->order.replay && sr_ui->dos_replay.count){
  unsigned flags=0;
  if(frame!=sr_ranked_cursor.index || !sr_dos_advance(&sr_ranked_cursor,&flags))return 0;
  *analog=*pilot=0;
  sr_dos_controls(&sr_ui->dos_replay,&sr_ranked_cursor.sample,input,steer);
  return 1;
 }
 if(sr_ui->order.replay){if(!sr_public_replay || frame>=sr_public_frames)return 0;f=sr_next_input;
  if(frame+1<sr_public_frames && !sr_read_next_input())return 0;
  *input=f.pedals;*steer=f.steer;*analog=f.analog;*pilot=f.pilot;*ticks=f.ticks;}
 else if(sr_public_record && !sr_public_error){if(frame>=SR_PUBLIC_FRAMES || sr_public_frames>=SR_PUBLIC_FRAMES || !sr_replay_frame_encode(&f,bytes,24))sr_public_error=1;else{memcpy(sr_public_bytes+(size_t)sr_public_frames*24,bytes,24);sr_public_crc=sr_crc32(sr_public_crc,bytes,24);sr_public_frames++;}}
 return 1;
}
static int sr_ui_replay_complete(sr_session*s)
{
 if(sr_ui->order.replay && sr_ui->dos_replay.count){
  if(sr_ranked_cursor.index!=sr_public_frames || s->frames!=sr_public_frames)return 0;
  sr_dos_advance(&sr_ranked_cursor,&s->timing[0].flags);
  s->timing[0].finish_delay=0; /* car +4 at 0x3dc92 */
  printf("Rally DOS replay: %s consumed=%u records=%u\n",sr_ui->dos_replay.filename,s->frames,sr_ui->dos_replay.count);
  return 1;
 }
 if(sr_ui->order.replay){int ok=s->frames==sr_public_frames && sr_ui_session_crc(s)==sr_public_expected_state;printf("Rally replay: verified=%d frames=%u crc=%08x expected=%08x\n",ok,s->frames,sr_ui_session_crc(s),sr_public_expected_state);return ok;}
 if(!sr_public_record)return 1;unsigned char tail[16],h[80];memcpy(tail,"END4",4);sr_ui_put32(tail+4,sr_public_content);sr_ui_put32(tail+8,sr_public_crc);sr_ui_put32(tail+12,sr_ui_session_crc(s));sr_replay_info info={sr_ui->order.choice,sr_public_frames,0,0,sr_ui->race_side,SR_PRIVATE_REPLAY_VERSION,sr_ui->roster_fifth,s->car[0].damage_fix};
 /* the file whole, under another name first: the head, the frames, the end */
 char source[1200],destination[1200];sr_ui_replay_path(source,sizeof source,sr_ui->order.choice.track,1);sr_ui_replay_path(destination,sizeof destination,sr_ui->order.choice.track,0);
 FILE *file=sr_public_error?NULL:fopen(source,"wb");
 int ok=file && sr_replay_header_encode(&info,h,80) && fwrite(h,1,80,file)==80 && fwrite(sr_public_bytes,24,sr_public_frames,file)==sr_public_frames && fwrite(tail,1,16,file)==16;
 if(file){if(fflush(file) || fsync(fileno(file)))ok=0;if(fclose(file))ok=0;}
 sr_public_record=0;
 if(ok && rename(source,destination))ok=0;
 if(!ok && file)remove(source);
 return ok;
}
void sr_ui_record_race(const sr_session *s,const int models[6])
{
 if(!sr_ui || !sr_ui->order.from_menu || sr_ui->link.racing)return;
 const sr_choice *race=&sr_ui->order.choice;
 unsigned char *rows=sr_ui->last_settings+16;
 if(sr_ui->attract)sr_ui->last_difficulty=0;
 else if(!sr_ui->battle_active && race->mode!=SR_FREE_DRIVING)
  sr_ui->last_difficulty=race->difficulty;
 if(sr_ui->order.replay){
  if(sr_ui->dos_replay.count){
   memcpy(sr_ui->last_settings,sr_ui->dos_replay.header+344,sizeof sr_ui->last_settings);
   for(int i=0;i<s->count;i++)sr_dos_store(rows+44*i+16,s->count-1-i);
   sr_ui->settings_initialized=1;
  }
  return;
 }
 int attack=race->mode==SR_TIME_ATTACK;
 if(sr_ui->attract || sr_ui->battle_active || race->mode==SR_FREE_DRIVING){
  if(!sr_ui->settings_initialized)
   for(int i=0;i<6;i++)sr_dos_store(rows+44*i+16,5-i);
  sr_ui->last_settings[0x144]=0;
  sr_dos_unrecorded_rows(rows,&sr_ui->profile,race,models,s->count,
                            sr_ui->attract,sr_ui->battle_active?&sr_ui->battle:NULL);
  sr_ui->settings_initialized=1;
  return;
 }
 if(attack?s->count!=1:s->count!=6)return;
 unsigned char bank[168];
 FILE *bindings=os_config_open("CONTROLS.CFG");
 if(!bindings)bindings=os_config_open("DEFCTRL.CFG");
 if(!bindings)return;
 int ok=fread(bank,1,sizeof bank,bindings)==sizeof bank;
 fclose(bindings);
 if(!ok)return;
 /* the bindings as the race has them: the chosen sensitivity in the two records of a steering axis */
 if(controls_rally_steering(0))for(int i=2;i<4;i++){
  unsigned char *binding=bank+28*i;
  if(sr_dos_word(binding)==1 && sr_dos_word(binding+4)==1 && sr_dos_word(binding+8)==0)
   sr_dos_store(binding+24,controls_rally_steering(0));
 }
 if(attack){
  sr_dos_attack_header(sr_record_header,bank,&sr_ui->profile,race,models,
                          s->rules.race_record,s->rules.lap_record,s->rules.split_record,
                          sr_ui->settings_initialized?sr_ui->last_settings:NULL,&sr_ui->dos_ghost);
 }else{
  sr_dos_ranked_header(sr_record_header,bank,&sr_ui->profile,race,
                          models,s->rules.race_record,s->rules.lap_record,
                          sr_ui->settings_initialized?sr_ui->last_settings:NULL);
 }
 memcpy(sr_ui->last_settings,sr_record_header+344,sizeof sr_ui->last_settings);
 sr_ui->settings_initialized=1;
 int entrants=attack?2:6;
 for(int i=0;i<entrants;i++)sr_dos_store(rows+44*i+16,entrants-i-1);
 controls_state live;
 controls_read(0,&g_player[0],&live);
 if(live.steer_analog!=(sr_dos_word(bank+64)==SR_STEER_AXIS))return;
 /* A private legacy ghost has no DOS player/control descriptor. Keep its
  * native competition recording until a DOS driver has supplied that seat. */
 if(attack && sr_ui->private_ghost)return;
 sr_recording=sr_dos_begin(sr_record_storage,sr_storage_slots,attack);
 sr_record_usable=sr_recording.active;
}

void sr_ui_record_controls(const controls_state *c,const sr_car_input *input,
                                     int pilot,sr_clock_sample clock,const int32_t *recorded_words)
{
 /* 0x3b843 / 0x3c00f save when the results table opens. Keep the
  * recorded clocks and inputs during the preceding finish-camera interval. */
 if(!sr_record_usable || (sr_ui->score_ready && sr_ui->order.choice.mode!=SR_TIME_ATTACK))return;
 sr_dos_sample sample={.clock=clock};
 const unsigned char *bank=sr_record_header+8+168*sr_dos_word(sr_record_header+4);
 if(recorded_words)memcpy(sample.controls,recorded_words,sizeof sample.controls);
 if(pilot || (!recorded_words && !sr_dos_encode_controls(sample.controls,bank,input,c->steer,c->steer_analog,
                                       c->steer_switches[0],c->steer_switches[1]))){
  sr_record_usable=0;
  return;
 }
 sr_dos_append(&sr_recording,&sample);
}

static int sr_score_write(const char *directory,const char *path)
{
 char stage[1400];
 if(mkdir(os_path("openscreamer.rally.replays"),0755) && errno!=EEXIST)return 0;
 if(mkdir(directory,0755) && errno!=EEXIST)return 0;
 if(snprintf(stage,sizeof stage,"%s.tmp.%ld",path,(long)getpid())>=(int)sizeof stage)return 0;
 FILE *f=fopen(stage,"wb");
 if(!f)return 0;
 sr_dos_store(sr_record_header,sr_recording.count);
 int ok=fwrite(sr_record_header,1,sizeof sr_record_header,f)==sizeof sr_record_header &&
        fwrite(sr_recording.records,SR_DOS_FRAME,sr_recording.count,f)==sr_recording.count &&
        replay_mark_write(f,sr_race_session.car[0].damage_fix);
 if(fflush(f) || fsync(fileno(f)))ok=0;
 if(fclose(f))ok=0;
 if(ok && !rename(stage,path))return 1;
 remove(stage);
 return 0;
}

/* 0x23743 writes the winning Time Attack driver on leaving the race. */
void sr_ui_save_attack(const sr_session *session)
{
 if(sr_ui->order.choice.mode!=SR_TIME_ATTACK || sr_ui->order.replay || sr_ui->invalid_dos_ghost ||
    !(session->timing[0].flags&1) || sr_ui->places[0]!=1)return;
 if(!sr_record_usable || !sr_recording.active || !sr_recording.count){
  sr_attack_prefer_native();
  return;
 }
 const char *directory=os_path("openscreamer.rally.replays");
 char path[1200];
 int n=snprintf(path,sizeof path,"%s/ATTACK%d.RPL",directory,sr_ui->order.choice.track-1);
 if(n<0 || (size_t)n>=sizeof path || !sr_score_write(directory,path)){
  snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_REPLAY_NOT_SAVED));
  return;
 }
 if(getenv("OS_RALLY_NAME_TRACE"))
  printf("Rally DOS ghost: saved track=%d pilot=%d records=%u\n",sr_ui->order.choice.track,
         (int)sr_dos_word(sr_record_header+4),sr_recording.count);
}

/* STARTL 0x3c7e7 calls 0x2ce80 once when the opening gives way to the table. */
/* 0x2ce80 enters the time of everyone who drove and has finished: of a linked race's players each
 * one, with its own name and car, and the board stands where this machine's player came in. */
static void sr_link_scores(const sr_session *s)
{
 const sr_choice *race=&sr_ui->order.choice;
 const int category=race->mode==SR_CHAMPIONSHIP?0:1,length=sr_lap_slot(race->laps);
 sr_ui->score_group=sr_score_group(category,race->track-1,length,0);
 sr_ui->score_rank=-1;
 for(int i=0;i<s->players;i++)if(s->timing[i].flags&2){
  const sr_link_player *who=&sr_ui->link.player[i];
  sr_score_row score={.time=s->timing[i].race_time,.team=0,.model=(unsigned)who->model};
  snprintf(score.name,sizeof score.name,"%.3s",who->name);
  const int rank=sr_score_insert(&sr_ui->profile.scores,sr_ui->score_group,&score);
  if(i==s->own)sr_ui->score_rank=rank;
  else if(rank>=0 && sr_ui->score_rank>=rank && ++sr_ui->score_rank>=SR_SCORE_SLOTS)sr_ui->score_rank=-1;
  score.time=s->timing[i].best_lap;
  sr_score_insert(&sr_ui->profile.scores,sr_score_group(category,race->track-1,length,1),&score);
 }
 sr_ui->score_ready=1;
 if(!sr_ui_save())snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_NOT_SAVED));
}

void sr_ui_race_score(const sr_session *s)
{
  if(s->players){sr_link_scores(s);return;}
  sr_choice *race=&sr_ui->order.choice;
  sr_score_row score={.time=s->timing[0].race_time,.team=0,.model=race->car};
  snprintf(score.name,sizeof score.name,"%.3s",sr_ui->profile.name);
  int category=race->mode==SR_CHAMPIONSHIP?0:race->mode==SR_TIME_ATTACK?2:1;
  int laps=race->mode==SR_CHAMPIONSHIP?sr_ui->profile.choice.laps:race->laps;
  int length=sr_lap_slot(laps);
  sr_ui->score_group=sr_score_group(category,race->track-1,length,0);
  sr_score_row tail;
  int has_tail=sr_score_read(&sr_ui->profile.scores,sr_ui->score_group,SR_SCORE_SLOTS-1,&tail);
  char directory[1100],path[1200],name[16];
  if(category!=2 && sr_record_usable && sr_recording.active && sr_recording.count && has_tail && score.time<=tail.time){
   unsigned id=sr_score_free_replay(&sr_ui->profile.scores,sr_ui->score_group);
   snprintf(name,sizeof name,"REP%d%d%d%c.RPL",length,category,race->track-1,'A'+(int)id);
   if(id && sr_score_paths(directory,sizeof directory,path,sizeof path,name,&score) &&
      sr_score_write(directory,path))score.replay=id;
  }
  unsigned saved_id=score.replay;
  sr_ui->score_rank=sr_score_insert(&sr_ui->profile.scores,sr_ui->score_group,&score);
  score.replay=0;
  score.time=s->timing[0].best_lap;
  sr_score_insert(&sr_ui->profile.scores,sr_score_group(category,race->track-1,length,1),&score);
  sr_ui->score_ready=1;
  if(!sr_ui_save()){
   snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_NOT_SAVED));
   return;
  }
  if(saved_id && getenv("OS_RALLY_NAME_TRACE"))
   printf("Rally DOS recording: %s rank=%d records=%u\n",name,sr_ui->score_rank+1,sr_recording.count);
  if(category!=2 && sr_ui->score_rank>=0 && has_tail && tail.replay>0 && tail.replay<=SR_SCORE_SLOTS &&
     !sr_score_still_referenced(&sr_ui->profile.scores,sr_ui->score_group,&tail)){
   char old[1200],old_dir[1100];
   snprintf(name,sizeof name,"REP%d%d%d%c.RPL",length,category,race->track-1,'A'+(int)tail.replay);
   if(sr_score_paths(old_dir,sizeof old_dir,old,sizeof old,name,&tail) &&
      (!saved_id || strcmp(path,old)) && !remove(old))rmdir(old_dir);
  }
}

void sr_ui_finish(sr_session*s)
{
 if(!sr_ui || !sr_ui->order.from_menu || (sr_ui->reported && !sr_ui->order.replay))return;
 int recorded=sr_public_record && !sr_public_error;
 int replay_ok=sr_ui_replay_complete(s);
 if(!sr_ui->order.replay)sr_ui->score_replay=recorded && replay_ok;
 if(!replay_ok)snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_REPLAY_NOT_SAVED));
 if(sr_ui->order.replay){sr_ui->order.replay=0;sr_ui->order.from_menu=0;return;}
 sr_attack_keep(s);
 for(int i=0;i<s->count;i++){sr_ui->places[i]=s->finish_place[i];sr_ui->times[i]=s->timing[i].race_time;}sr_attack_result();sr_ui->best_lap=s->timing[s->own].best_lap;sr_ui->frames=s->frames;sr_ui->result=1;sr_ui->reported=1;
 printf("Rally frontend: results track=%d mode=%d frames=%u championship=%d round=%d crc=%08x\n",sr_ui->order.choice.track,sr_ui->order.choice.mode,s->frames,sr_ui->champ_status,sr_ui->profile.championship.round,sr_ui_session_crc(s));fflush(stdout);
}
void sr_ui_leave_championship(const sr_session *session)
{
 if(session->count!=SR_ENTRANTS)return;
 int status=sr_championship_abandon(&sr_ui->profile,session->place);
 if(!status)return;
 sr_ui->champ_status=status;
 sr_ui->result=1;
 if(!sr_ui_save())
  snprintf(sr_ui->message,sizeof sr_ui->message,"%s",os_own_text_of(OS_TEXT_NOT_SAVED));
 if(getenv("OS_RALLY_NAME_TRACE"))
  printf("Rally Championship abandoned: track=%d round=%d weather_left=%d\n",
         sr_ui->order.choice.track,sr_ui->profile.championship.round,sr_ui->profile.championship.weather_left);
}
/* STARTL 0x40b00 sends at least one unit per CD channel, even with the
 * player slider at zero. Disabling music is a separate transport action. */
void sr_cd_volume(int slider)
{
 int level=slider>>7;
 snd_cd_volume((level?level:1)/255.f);
}

int sr_cd_request(int track,int loop)
{
 if(track && (!sr_ui || !sr_ui->cd_toc.enabled || sr_ui->cd_tray_open))return 0;
 /* 0x408f4 remembers the request before checking the disc's track range. */
 if(sr_ui)sr_ui->cd_repeat_track=loop?track:0;
 if(track && (track<sr_ui->cd_toc.first || track>sr_ui->cd_toc.last))return 0;
 return snd_cd(track,0);
}
int sr_cd_song(int song,int loop)
{
 snd_cd_ask(song,loop);
 int track=cd_audio_song(song);
 return sr_cd_request(track,loop) && (track || !song);
}
void sr_cd_changed(void)
{
 if(!sr_ui)return;
 rally_cd_toc disc=cd_audio_rally_toc(sr_ui->cd_toc);
 sr_ui->cd_toc=disc;
 sr_ui->cd_tray_open=disc.status==RALLY_CD_DATA_ONLY || disc.status==RALLY_CD_ABSENT;
 /* (playing it already: a state of another disc was read, whose track is not the one to go on with) */
 if(snd_cd_track())sr_ui->cd_repeat_track=snd_cd_track();
 else if(snd_cd_asked())sr_cd_song(snd_cd_asked(),1);
}
/* STARTL 0x40970. The drive reports EOF; the game restarts the track only
 * when its next status poll is due. A paused drive keeps its previous tick. */
void sr_cd_poll(uint32_t now)
{
 if(!sr_ui)return;
 sr_ui->cd_clock=now;
 if(!sr_ui->cd_toc.enabled || sr_ui->cd_tray_open ||
    now-sr_ui->cd_last_poll<40 || snd_cd_paused())return;
 sr_ui->cd_last_poll=now;
 int track=sr_ui->cd_repeat_track;
 if(track && !snd_cd_track())sr_cd_request(track,1);
}
int sr_ui_music_start(int track)
{
 if(!sr_ui || !sr_ui->order.from_menu || !sr_ui->order.choice.music || track<1 || track>7)return 0;
 int song=sr_tables.cd_tracks[track-1];
 if(sr_ui->cd_tray_open){snd_cd_ask(song,1);return 0;}
 int ok=sr_cd_song(song,1);
 printf("Rally CD: track=%d playing=%d\n",song,ok);
 return ok;
}

/* THE STATE (engine/state.h) of what Rally keeps between its parts: the record of choices, the
 * profile and what a race handed back -- or that there is none yet (a race begun without the
 * menu makes none).  Reading makes the record or lets it go, as the state says. */
void sr_kept_state_list(os_state *io)
{
 sr_ui_state *k=os_slot(12);
 int32_t there=k!=NULL;
 os_state_number(io,&there);
 if(os_state_reading(io)){
  if(there && !k){k=os_keep_calloc(1,sizeof *k);if(k)os_slot_set(12,k);}
  if(!there && k){os_slot_set(12,NULL);os_keep_free(k);k=NULL;sr_ui=NULL;}
 }
 os_state_block(io,k,sizeof *k);
}

/* ... and of a race's controls as they are kept for the player's files: the port's own form,
 * then the game's (the records seen again or the ghost's, and the race in hand as it is driven) */
void sr_save_state_list(os_state *io)
{
 os_state_var(io,sr_public_record);os_state_var(io,sr_public_replay);os_state_var(io,sr_public_at);
 os_state_var(io,sr_public_crc);os_state_var(io,sr_public_content);os_state_var(io,sr_public_frames);
 os_state_var(io,sr_public_expected_state);os_state_var(io,sr_public_error);os_state_var(io,sr_next_input);
 os_state_block(io,sr_public_bytes,SR_PUBLIC_ROOM);
 const size_t room=(size_t)SR_DOS_CAPACITY*SR_DOS_FRAME;
 os_state_block(io,sr_record_storage,room);
 os_state_var(io,sr_storage_slots);os_state_var(io,sr_record_header);os_state_var(io,sr_record_usable);
 os_state_place(io,&sr_ranked_cursor.records,sr_record_storage,room);
 os_state_var(io,sr_ranked_cursor.count);os_state_var(io,sr_ranked_cursor.index);os_state_var(io,sr_ranked_cursor.sample);
 os_state_place(io,&sr_recording.records,sr_record_storage,room);
 os_state_var(io,sr_recording.limit);os_state_var(io,sr_recording.count);os_state_var(io,sr_recording.active);
}
