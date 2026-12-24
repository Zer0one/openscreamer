/* Standalone files/UI adapter. Frontend-neutral state and codecs live in
 * sr_menu_state.c; no original executable or S2 menu runtime is used here. */
#include <errno.h>
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_hud_champ_result.h"
typedef struct {
 rally_profile profile;rally_choice race;
 uint32_t random_state;
 rally_dos_playback dos_replay;
 rally_dos_playback dos_ghost;
 uint32_t dos_ghost_crc;
 int private_ghost;
 unsigned char last_settings[380];
 int settings_initialized,last_difficulty,invalid_dos_ghost;
 rally_battle_start battle;
 int battle_active,return_to_multiplayer,return_to_circuit,return_to_garage,volume[2],cd_tray_open;
 rally_cd_toc cd_toc;
 uint32_t cd_clock,cd_last_poll;
 int cd_repeat_track,menu_cd_track;
 rally_champ_standings champ_table;
 int champ_saved,score_group,score_rank,score_ready,score_replay,replay_from_score;
 int race_side,roster_fifth,name_needed;int loaded,profile_error,from_menu,replaying,result,reported,league,champ_status,continuing;
 int ghost_present;int places[RALLY_ENTRANTS];float times[RALLY_ENTRANTS],best_lap;unsigned frames;
 int variant_set,renderer,highcolor;
 int startup_seen,attract,name_player_after_demo;
 /* STRT3FX keeps the Glide backdrop's clear colour in the word at 0x81e1c:
  * 0xffff in the program image, then whatever the last circuit left. */
 int glide_clear_set;uint16_t glide_clear;
 float race_mesh_phase;
 size_t script_at;char message[128];
} rally_ui_state;
static rally_ui_state*rally_ui;
static FILE*rally_public_record,*rally_public_replay;
static uint32_t rally_public_crc,rally_public_content,rally_public_frames,rally_public_expected_state;
static int rally_public_error;
static rally_dos_cursor rally_ranked_cursor;
static rally_dos_recording rally_recording;
static unsigned char *rally_record_storage;
static unsigned rally_storage_slots;
static unsigned char rally_record_header[RALLY_DOS_HEADER];
static int rally_record_usable;
static int rally_menu(void);
static void rally_attack_keep(const rally_session *);
static void rally_attack_result(void);
static void rally_attack_select(rally_choice *choice);
static void rally_attack_prefer_native(void);
static rally_ui_state*rally_ui_state_get(void)
{
 rally_ui_state*k=os_slot(12);if(!k){k=os_keep_calloc(1,sizeof *k);if(!k)return NULL;os_slot_set(12,k);}rally_ui=k;
 if(!k->loaded){
  k->random_state=1;
  k->menu_cd_track=3;
  k->cd_toc=cd_audio_rally_toc(k->cd_toc);
  k->cd_tray_open=k->cd_toc.status==RALLY_CD_DATA_ONLY || k->cd_toc.status==RALLY_CD_ABSENT;
  rally_profile_init(&k->profile);
  unsigned char bytes[RALLY_PROFILE_BYTES+1];
  FILE *file=fopen("openscreamer.rally.profile","rb");
  if(file){
   size_t n=fread(bytes,1,sizeof bytes,file);
   int ok=!ferror(file) && rally_profile_decode(&k->profile,bytes,n);
   fclose(file);
   if(!ok){
    k->profile_error=1;
    snprintf(k->message,sizeof k->message,"PROFILE NON VALIDO: ORIGINALE CONSERVATO");
   }
  }else{
   k->name_needed=1;
   file=os_config_open("CHOICE.DAT");
   if(file){
    size_t n=fread(bytes,1,RALLY_CHOICE_DISK_BYTES+1,file);
    if(!ferror(file) && rally_profile_from_dos(&k->profile,bytes,n))k->name_needed=0;
    else fprintf(stderr,"Rally: cannot import CONFIG/CHOICE.DAT; using fresh standalone settings\n");
    fclose(file);
   }
  }
  /* STARTL 0x2af3a reads separate CD and FX words from CHOICE. */
  for(int channel=0;channel<2;channel++){
   int gain=rally_dos_word(k->profile.scores.data+(channel?0x74:0x6c));
   k->volume[channel]=(unsigned)gain<=32767?gain:(channel?24575:32767);
  }
  k->loaded=1;
 }
 return k;
}
static int rally_ui_save(void)
{
 unsigned char bytes[RALLY_PROFILE_BYTES];
 if(!rally_ui || rally_ui->profile_error || !rally_profile_valid(&rally_ui->profile))return 0;
 rally_profile_sync_dos(&rally_ui->profile);
 if(!rally_profile_encode(&rally_ui->profile,bytes,sizeof bytes))return 0;
 char temporary[1200],destination[1200];snprintf(temporary,sizeof temporary,"%s.%ld",os_path("openscreamer.rally.profile.tmp"),(long)getpid());snprintf(destination,sizeof destination,"%s",os_path("openscreamer.rally.profile"));
 FILE*f=fopen(temporary,"wb");if(!f)return 0;int ok=fwrite(bytes,1,sizeof bytes,f)==sizeof bytes;if(fflush(f) || fsync(fileno(f)))ok=0;if(fclose(f))ok=0;if(ok && rename(temporary,destination)==0)return 1;snprintf(rally_ui->message,sizeof rally_ui->message,"SALVATAGGIO FALLITO: DATI PRECEDENTI CONSERVATI");return 0;
}
static void rally_ui_env(const rally_choice*c)
{
 char b[64];snprintf(b,sizeof b,"%d",c->track);setenv("OS_TRACK",b,1);snprintf(b,sizeof b,"%d",c->car);setenv("OS_CAR",b,1);snprintf(b,sizeof b,"%d",c->condition);setenv("OS_COND",b,1);snprintf(b,sizeof b,"%d",c->laps);setenv("OS_RALLY_LAPS",b,1);snprintf(b,sizeof b,"%d",c->difficulty);setenv("OS_DIFF",b,1);snprintf(b,sizeof b,"%d",rally_ui->battle_active?rally_ui->battle.count:c->mode>=RALLY_TIME_ATTACK?1:6);setenv("OS_RALLY_ENTRANTS",b,1);
}
static int rally_ui_launch(rally_choice choice,int replay)
{
 if(!rally_choice_valid(&choice))return 0;
 rally_ui->roster_fifth=rally_ui->profile.fifth[choice.team];
 /* 0x2b07d clears every entrant's team. Only the model unlock is read
  * from the active garage. Saved races already carry their own setup. */
 if(!replay && !rally_ui->battle_active && !rally_ui->attract){
  choice.team=0;
  if(choice.mode==RALLY_CHAMPIONSHIP && rally_ui->profile.championship.active)
   choice.condition=rally_championship_weather(&rally_ui->profile.championship,&rally_ui->random_state);
  if(choice.mode==RALLY_ARCADE)choice.setup=(rally_car_setup){2,2,-1,2,2,2};
  /* 0x2c2bb fixes the Time Attack distance at three laps. The selected
   * Options length independently chooses the total record at race entry. */
  if(choice.mode==RALLY_TIME_ATTACK){
   rally_ui->invalid_dos_ghost=0;
   rally_ui->private_ghost=0;
   choice.laps=3;
   choice.difficulty=rally_ui->last_difficulty;
   rally_attack_select(&choice);
  }
 }
 rally_ui->race_side=0;rally_ui->from_menu=1;rally_ui->replaying=replay;rally_ui->race=choice;if(!replay){rally_ui->result=0;rally_ui->reported=0;rally_ui->champ_saved=0;rally_ui->score_ready=0;rally_ui->score_replay=0;rally_ui->replay_from_score=0;}rally_ui_env(&choice);
 /* GRAF2 menu artwork is RGB565 in every original variant. Restore the
  * selected race path before the fresh race session, including indexed Rally. */
 if(rally_ui->variant_set)os_select_renderer(rally_ui->renderer,rally_ui->highcolor);
 char dir[32],num[8];snprintf(dir,sizeof dir,"build/dec/MAP%d",choice.track);snprintf(num,sizeof num,"%d",choice.track);os_next(3,dir,num);return 1;
}
static int rally_ui_launch_private(const rally_replay_info *info)
{
 if(!rally_ui_launch(info->choice,1))return 0;
 if(info->version>=9)rally_ui->roster_fifth=info->fifth;
 return 1;
}
/* The score identifies the local generation of a DOS replay. Writing the
 * new generation first keeps an evicted rank playable until the profile
 * replacement succeeds. Imported CD/install files are always read-only. */
static int rally_score_paths(char *directory,size_t dir_size,char *file,size_t file_size,
                             const char *name,const rally_score_row *score)
{
 uint32_t time;
 memcpy(&time,&score->time,sizeof time);
 int n=snprintf(directory,dir_size,"%s/openscreamer.rally.replays/%08x-%02x%02x%02x-%u-%u",
                os_home_dir(),(unsigned)time,(unsigned char)score->name[0],(unsigned char)score->name[1],
                (unsigned char)score->name[2],score->team,score->model);
 if(n<0 || (size_t)n>=dir_size)return 0;
 n=snprintf(file,file_size,"%s/%s",directory,name);
 return n>=0 && (size_t)n<file_size;
}

/* Imported score tables may repeat a replay association. Keep a private
 * generation for as long as any remaining row resolves to its filename. */
static int rally_score_still_referenced(const rally_choice_disk *disk,int group,const rally_score_row *old)
{
 for(int i=0;i<RALLY_SCORE_SLOTS;i++){
  rally_score_row row;
  if(rally_score_read(disk,group,i,&row) && row.replay==old->replay && row.time==old->time &&
     row.team==old->team && row.model==old->model && !memcmp(row.name,old->name,3))return 1;
 }
 return 0;
}

static FILE *rally_score_open(const rally_dos_playback *dos)
{
 FILE *file=fopen(dos->local_file,"rb");
 return file?file:os_replay_open(dos->filename);
}

static int rally_ui_launch_ranked(int length,int category,int circuit,const rally_score_row *score)
{
 unsigned id=score->replay;
 if(id<1 || id>RALLY_SCORE_SLOTS)return 0;
 char name[16],directory[1100],local[1200];
 snprintf(name,sizeof name,"REP%d%d%d%c.RPL",length,category,circuit,'A'+(int)id);
 if(!rally_score_paths(directory,sizeof directory,local,sizeof local,name,score))return 0;
 FILE *file=fopen(local,"rb");
 if(!file)file=os_replay_open(name);
 unsigned char header[RALLY_DOS_HEADER];
 rally_dos_playback metadata;
 int ok=file && fread(header,1,sizeof header,file)==sizeof header &&
        rally_dos_header(&metadata,header,&rally_ui->profile.choice,0) &&
        fseek(file,0,SEEK_END)==0 && ftell(file)>=(long)(RALLY_DOS_HEADER+metadata.count*RALLY_DOS_FRAME);
 if(file)fclose(file);
 if(!ok || metadata.race.track!=circuit+1)return 0;
 snprintf(metadata.filename,sizeof metadata.filename,"%s",name);
 snprintf(metadata.local_file,sizeof metadata.local_file,"%s",local);
 rally_ui->dos_replay=metadata;
 rally_ui->result=0;
 return rally_ui_launch(metadata.race,1);
}

static void rally_ui_reserve_replay(void)
{
 if(!rally_ui || !rally_ui->from_menu || rally_ui->battle_active || rally_ui->attract ||
    rally_ui->race.mode==RALLY_FREE_DRIVING || (rally_ui->replaying && !rally_ui->dos_replay.count))return;
 unsigned slots=rally_dos_slots(3000000);
 if(slots<200)return;
 rally_record_storage=malloc((size_t)slots*RALLY_DOS_FRAME);
 if(rally_record_storage)rally_storage_slots=slots;
}

static int rally_read_dos_records(const rally_dos_playback *dos,unsigned char *records,unsigned limit)
{
 if(!records || dos->count>=limit)return 0;
 FILE *file=rally_score_open(dos);
 unsigned char header[RALLY_DOS_HEADER];
 size_t size=(size_t)dos->count*RALLY_DOS_FRAME;
 int ok=file && fread(header,1,sizeof header,file)==sizeof header &&
        !memcmp(header,dos->header,sizeof header) && fread(records,1,size,file)==size;
 if(file)fclose(file);
 for(unsigned i=0;ok && i+1<dos->count;i++){
  rally_dos_sample sample;
  rally_dos_unpack(records+i*RALLY_DOS_FRAME,&sample);
  ok=rally_dos_sample_valid(&sample,dos->header+8+168*dos->pilot);
 }
 return ok;
}

static int rally_ui_open_ranked(void)
{
 const rally_dos_playback *dos=&rally_ui->dos_replay;
 if(!rally_read_dos_records(dos,rally_record_storage,rally_storage_slots)){
  snprintf(rally_ui->message,sizeof rally_ui->message,"REPLAY ASSENTE O NON COMPATIBILE");
  return 0;
 }
 rally_ranked_cursor=(rally_dos_cursor){.records=rally_record_storage,.count=dos->count};
 rally_public_frames=dos->count-1;
 return 1;
}

static int rally_ui_battle_launch(rally_ui_state *ui)
{
 rally_choice race=ui->profile.choice;
 const rally_battle_start *battle=&ui->battle;
 race.mode=RALLY_ARCADE;
 race.track=battle->track+1;
 race.team=0;
 race.car=battle->models[0];
 race.automatic=battle->automatic[0];
 race.setup=battle->standard;
 race.condition=0;
 ui->battle_active=1;
 if(rally_ui_launch(race,0))return 1;
 ui->battle_active=0;
 return 0;
}
/* STARTL 0x31e7e and 0x31f77 keep the next demo circuit in word 0x68 of the
 * CHOICE block, so the rotation continues from the previous session. */
static unsigned rally_ui_attract_index(const rally_ui_state *ui)
{
 unsigned index = (unsigned)rally_dos_word(ui->profile.scores.data + 0x68);
 return index < 3 ? index : 0;
}
/* STARTL 0x31e44 prepares a separate race description. Player profile and
 * championship state must survive every iteration of the attract loop. */
static int rally_ui_attract_launch(rally_ui_state *ui)
{
 static const int tracks[] = {3, 4, 5};
 rally_choice race = ui->profile.choice;
 race.mode = RALLY_ARCADE;
 race.track = tracks[rally_ui_attract_index(ui)];
 /* 0x31ea5 selects the first SKILLS row regardless of the player profile. */
 race.difficulty = 0;
 race.team = race.car = race.condition = 0;
 race.setup = (rally_car_setup){2, 2, -1, 2, 2, 2};
 ui->attract = 1;
 ui->startup_seen = 1;
 if (!rally_ui_launch(race, 0)) { ui->attract = 0; return 0; }
 return 1;
}
static uint32_t rally_ui_content_crc(const os_rally_paths*p,int track)
{
 char files[12][128];snprintf(files[0],128,"build/dec/GAME/CARS.DTR");snprintf(files[1],128,"build/dec/GAME/MISC.DTR");snprintf(files[2],128,"build/dec/MAP%d/MAP%dDAT.DTR",track,track);snprintf(files[3],128,"build/dec/MAP%d/MAP%dOPP.SPL",track,track);snprintf(files[4],128,"%s/%s.UNR",p->graphics,p->geometry);snprintf(files[5],128,"%s",p->materials);snprintf(files[6],128,"%s/%s.MMP",p->graphics,p->geometry);
 /* Existing input replays fingerprint the clear-weather meshes. The original
  * alternate meshes change the artwork while retaining the same physics.
  * Keep the existing signature only when the decoded simulation data agrees. */
 for(int i=0;i<5;i++){
  char base[128];snprintf(base,sizeof base,"build/dec/CARS10%d/AUTO%d.3DX",os_highcolor()?2:1,i+1);
  snprintf(files[7+i],128,"%s/AUTO%d.3DX",p->cars,i+1);
  if(strcmp(base,files[7+i])){
   rally_model a,b;size_t na=0,nb=0;
   unsigned char *clear=rally_read_content(base,&na),*actual=rally_read_content(files[7+i],&nb);
   if(rally_model_read(clear,na,&a) && rally_model_read(actual,nb,&b) && !memcmp(&a,&b,sizeof a))
    snprintf(files[7+i],128,"%s",base);
   free(clear);free(actual);
  }
 }
 uint32_t crc=0;for(int i=0;i<12;i++){FILE*f=fopen(files[i],"rb");if(!f){fprintf(stderr,"Rally replay: missing content identity input %s\n",files[i]);return 0;}unsigned char b[8192];size_t n;while((n=fread(b,1,sizeof b,f)))crc=rally_crc32(crc,b,n);int bad=ferror(f);fclose(f);if(bad)return 0;}return crc;
}
static void rally_ui_replay_path(char*out,size_t n,int track,int temporary)
{
 if(temporary)snprintf(out,n,"%s/openscreamer.rally.replay%d.tmp.%ld",os_home_dir(),track,(long)getpid());
 else snprintf(out,n,"%s/openscreamer.rally.replay%d.osr",os_home_dir(),track);
}
static void rally_ui_put32(unsigned char*p,uint32_t x){for(int i=0;i<4;i++)p[i]=(unsigned char)(x>>(8*i));}
static uint32_t rally_ui_get32(const unsigned char*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint32_t rally_ui_session_crc(const rally_session*s)
{
 uint32_t crc=0;unsigned char b[4];
 for(int i=0;i<s->count;i++){
  const rally_drive*d=s->car+i;for(int j=0;j<3;j++){rally_ui_put32(b,(uint32_t)d->body.position[j]);crc=rally_crc32(crc,b,4);uint32_t f;memcpy(&f,d->body.angle+j,4);rally_ui_put32(b,f);crc=rally_crc32(crc,b,4);}
  float values[4]={d->body.speed,d->engine.rpm,s->timing[i].race_time,s->timing[i].best_lap};for(int j=0;j<4;j++){uint32_t f;memcpy(&f,values+j,4);rally_ui_put32(b,f);crc=rally_crc32(crc,b,4);}rally_ui_put32(b,s->finish_place[i]);crc=rally_crc32(crc,b,4);
 }return crc;
}
static int rally_ui_replay_read(const char*name,rally_replay_info*info,uint32_t*state)
{
 FILE*f=fopen(name,"rb");if(!f)return 0;unsigned char h[80],frame[24],tail[16];int ok=fread(h,1,80,f)==80 && rally_replay_header_decode(info,h,80);uint32_t crc=0;
 if(ok)for(unsigned i=0;i<info->frames;i++){rally_replay_frame input;if(fread(frame,1,24,f)!=24 || !rally_replay_frame_decode(&input,frame,24) || (rally_ui_get32(h+8)<7 && input.ticks)){ok=0;break;}crc=rally_crc32(crc,frame,24);}
 if(ok)ok=fread(tail,1,16,f)==16 && !memcmp(tail,"END4",4) && rally_ui_get32(tail+8)==crc && fgetc(f)==EOF && !ferror(f);
 if(ok){info->content_crc=rally_ui_get32(tail+4);info->input_crc=crc;if(state)*state=rally_ui_get32(tail+12);}fclose(f);return ok;
}
static int rally_ui_replay_inspect(int track,rally_replay_info*info)
{
 char name[1200];rally_ui_replay_path(name,sizeof name,track,0);return rally_ui_replay_read(name,info,&rally_public_expected_state) && info->choice.track==track;
}
static rally_replay_frame rally_next_input;
static int rally_read_next_input(void)
{
 unsigned char bytes[24];
 return rally_public_replay && fread(bytes,1,sizeof bytes,rally_public_replay)==sizeof bytes
        && rally_replay_frame_decode(&rally_next_input,bytes,sizeof bytes);
}
static int rally_ui_replay_begin(const os_rally_paths*p,int track,rally_session *session)
{
 if(rally_ui && rally_ui->replaying && rally_ui->dos_replay.count)return rally_ui_open_ranked();
 if(!rally_ui || !rally_ui->from_menu || rally_ui->battle_active)return 1;rally_public_crc=0;rally_public_frames=0;rally_public_error=0;rally_public_content=rally_ui_content_crc(p,track);if(!rally_public_content)return 0;
 char name[1200];if(rally_ui->replaying){rally_replay_info info;if(!rally_ui_replay_inspect(track,&info) || memcmp(&info.choice,&rally_ui->race,sizeof info.choice) || info.content_crc!=rally_public_content){snprintf(rally_ui->message,sizeof rally_ui->message,"REPLAY INCOMPATIBILE O DANNEGGIATO");return 0;}
 for(int i=0;i<session->count;i++)session->car[i].physics=rally_private_physics(info.version);
 rally_public_frames=info.frames;rally_ui_replay_path(name,sizeof name,track,0);rally_public_replay=fopen(name,"rb");return rally_public_replay && fseek(rally_public_replay,80,SEEK_SET)==0 && rally_read_next_input();}
 rally_ui_replay_path(name,sizeof name,track,1);rally_public_record=fopen(name,"wb");if(!rally_public_record){snprintf(rally_ui->message,sizeof rally_ui->message,"REGISTRAZIONE REPLAY NON DISPONIBILE");return 1;}unsigned char h[80];rally_replay_info info={rally_ui->race,1,0,0,rally_ui->race_side,RALLY_PRIVATE_REPLAY_VERSION,rally_ui->roster_fifth};if(!rally_replay_header_encode(&info,h,80) || fwrite(h,1,80,rally_public_record)!=80)rally_public_error=1;return 1;
}
static int rally_ui_input(rally_car_input*input,float*steer,int*analog,int*pilot,unsigned frame,unsigned*ticks)
{
 if(!rally_ui || !rally_ui->from_menu)return 1;unsigned char bytes[24];rally_replay_frame f={*input,*steer,*analog,*pilot,*ticks};
 if(rally_ui->replaying && rally_ui->dos_replay.count){
  unsigned flags=0;
  if(frame!=rally_ranked_cursor.index || !rally_dos_advance(&rally_ranked_cursor,&flags))return 0;
  *analog=*pilot=0;
  rally_dos_controls(&rally_ui->dos_replay,&rally_ranked_cursor.sample,input,steer);
  return 1;
 }
 if(rally_ui->replaying){if(!rally_public_replay || frame>=rally_public_frames)return 0;f=rally_next_input;
  if(frame+1<rally_public_frames && !rally_read_next_input())return 0;
  *input=f.pedals;*steer=f.steer;*analog=f.analog;*pilot=f.pilot;*ticks=f.ticks;}
 else if(rally_public_record && !rally_public_error){if(frame>=100000 || !rally_replay_frame_encode(&f,bytes,24) || fwrite(bytes,1,24,rally_public_record)!=24)rally_public_error=1;else{rally_public_crc=rally_crc32(rally_public_crc,bytes,24);rally_public_frames++;}}
 return 1;
}
static int rally_ui_replay_complete(rally_session*s)
{
 if(rally_ui->replaying && rally_ui->dos_replay.count){
  if(rally_ranked_cursor.index!=rally_public_frames || s->frames!=rally_public_frames)return 0;
  rally_dos_advance(&rally_ranked_cursor,&s->timing[0].flags);
  s->timing[0].finish_delay=0; /* car +4 at 0x3dc92 */
  printf("Rally DOS replay: %s consumed=%u records=%u\n",rally_ui->dos_replay.filename,s->frames,rally_ui->dos_replay.count);
  return 1;
 }
 if(rally_ui->replaying){int ok=s->frames==rally_public_frames && rally_ui_session_crc(s)==rally_public_expected_state;printf("Rally replay: verified=%d frames=%u crc=%08x expected=%08x\n",ok,s->frames,rally_ui_session_crc(s),rally_public_expected_state);return ok;}
 if(!rally_public_record)return 1;unsigned char tail[16],h[80];memcpy(tail,"END4",4);rally_ui_put32(tail+4,rally_public_content);rally_ui_put32(tail+8,rally_public_crc);rally_ui_put32(tail+12,rally_ui_session_crc(s));rally_replay_info info={rally_ui->race,rally_public_frames,0,0,rally_ui->race_side,RALLY_PRIVATE_REPLAY_VERSION,rally_ui->roster_fifth};int ok=!rally_public_error && fwrite(tail,1,16,rally_public_record)==16 && rally_replay_header_encode(&info,h,80) && fseek(rally_public_record,0,SEEK_SET)==0 && fwrite(h,1,80,rally_public_record)==80;
 if(fflush(rally_public_record) || fsync(fileno(rally_public_record)))ok=0;if(fclose(rally_public_record))ok=0;rally_public_record=NULL;char source[1200],destination[1200];rally_ui_replay_path(source,sizeof source,rally_ui->race.track,1);rally_ui_replay_path(destination,sizeof destination,rally_ui->race.track,0);if(ok && rename(source,destination))ok=0;return ok;
}
static void rally_ui_record_race(const rally_session *s,const int models[6])
{
 if(!rally_ui || !rally_ui->from_menu)return;
 const rally_choice *race=&rally_ui->race;
 unsigned char *rows=rally_ui->last_settings+16;
 if(rally_ui->attract)rally_ui->last_difficulty=0;
 else if(!rally_ui->battle_active && race->mode!=RALLY_FREE_DRIVING)
  rally_ui->last_difficulty=race->difficulty;
 if(rally_ui->replaying){
  if(rally_ui->dos_replay.count){
   memcpy(rally_ui->last_settings,rally_ui->dos_replay.header+344,sizeof rally_ui->last_settings);
   for(int i=0;i<s->count;i++)rally_dos_store(rows+44*i+16,s->count-1-i);
   rally_ui->settings_initialized=1;
  }
  return;
 }
 int attack=race->mode==RALLY_TIME_ATTACK;
 if(rally_ui->attract || rally_ui->battle_active || race->mode==RALLY_FREE_DRIVING){
  if(!rally_ui->settings_initialized)
   for(int i=0;i<6;i++)rally_dos_store(rows+44*i+16,5-i);
  rally_ui->last_settings[0x144]=0;
  rally_dos_unrecorded_rows(rows,&rally_ui->profile,race,models,s->count,
                            rally_ui->attract,rally_ui->battle_active?&rally_ui->battle:NULL);
  rally_ui->settings_initialized=1;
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
 if(attack){
  rally_dos_attack_header(rally_record_header,bank,&rally_ui->profile,race,models,
                          s->rules.race_record,s->rules.lap_record,s->rules.split_record,
                          rally_ui->settings_initialized?rally_ui->last_settings:NULL,&rally_ui->dos_ghost);
 }else{
  rally_dos_ranked_header(rally_record_header,bank,&rally_ui->profile,race,
                          models,s->rules.race_record,s->rules.lap_record,
                          rally_ui->settings_initialized?rally_ui->last_settings:NULL);
 }
 memcpy(rally_ui->last_settings,rally_record_header+344,sizeof rally_ui->last_settings);
 rally_ui->settings_initialized=1;
 int entrants=attack?2:6;
 for(int i=0;i<entrants;i++)rally_dos_store(rows+44*i+16,entrants-i-1);
 controls_state live;
 controls_read(0,&g_player[0],&live);
 if(live.steer_analog!=(rally_dos_word(bank+64)==RALLY_STEER_AXIS))return;
 /* A private legacy ghost has no DOS player/control descriptor. Keep its
  * native competition recording until a DOS driver has supplied that seat. */
 if(attack && rally_ui->private_ghost)return;
 rally_recording=rally_dos_begin(rally_record_storage,rally_storage_slots,attack);
 rally_record_usable=rally_recording.active;
}

static void rally_ui_record_controls(const controls_state *c,const rally_car_input *input,
                                     int pilot,rally_clock_sample clock,const int32_t *recorded_words)
{
 /* 0x3b843 / 0x3c00f save when the results table opens. Keep the
  * recorded clocks and inputs during the preceding finish-camera interval. */
 if(!rally_record_usable || (rally_ui->score_ready && rally_ui->race.mode!=RALLY_TIME_ATTACK))return;
 rally_dos_sample sample={.clock=clock};
 const unsigned char *bank=rally_record_header+8+168*rally_dos_word(rally_record_header+4);
 if(recorded_words)memcpy(sample.controls,recorded_words,sizeof sample.controls);
 if(pilot || (!recorded_words && !rally_dos_encode_controls(sample.controls,bank,input,c->steer,c->steer_analog,
                                       c->steer_switches[0],c->steer_switches[1]))){
  rally_record_usable=0;
  return;
 }
 rally_dos_append(&rally_recording,&sample);
}

static int rally_score_write(const char *directory,const char *path)
{
 char stage[1400];
 if(mkdir(os_path("openscreamer.rally.replays"),0755) && errno!=EEXIST)return 0;
 if(mkdir(directory,0755) && errno!=EEXIST)return 0;
 if(snprintf(stage,sizeof stage,"%s.tmp.%ld",path,(long)getpid())>=(int)sizeof stage)return 0;
 FILE *f=fopen(stage,"wb");
 if(!f)return 0;
 rally_dos_store(rally_record_header,rally_recording.count);
 int ok=fwrite(rally_record_header,1,sizeof rally_record_header,f)==sizeof rally_record_header &&
        fwrite(rally_recording.records,RALLY_DOS_FRAME,rally_recording.count,f)==rally_recording.count;
 if(fflush(f) || fsync(fileno(f)))ok=0;
 if(fclose(f))ok=0;
 if(ok && !rename(stage,path))return 1;
 remove(stage);
 return 0;
}

/* 0x23743 writes the winning Time Attack driver on leaving the race. */
static void rally_ui_save_attack(const rally_session *session)
{
 if(rally_ui->race.mode!=RALLY_TIME_ATTACK || rally_ui->replaying || rally_ui->invalid_dos_ghost ||
    !(session->timing[0].flags&1) || rally_ui->places[0]!=1)return;
 if(!rally_record_usable || !rally_recording.active || !rally_recording.count){
  rally_attack_prefer_native();
  return;
 }
 const char *directory=os_path("openscreamer.rally.replays");
 char path[1200];
 int n=snprintf(path,sizeof path,"%s/ATTACK%d.RPL",directory,rally_ui->race.track-1);
 if(n<0 || (size_t)n>=sizeof path || !rally_score_write(directory,path)){
  snprintf(rally_ui->message,sizeof rally_ui->message,"SCRITTURA REPLAY FALLITA");
  return;
 }
 if(getenv("OS_RALLY_NAME_TRACE"))
  printf("Rally DOS ghost: saved track=%d pilot=%d records=%u\n",rally_ui->race.track,
         (int)rally_dos_word(rally_record_header+4),rally_recording.count);
}

/* STARTL 0x3c7e7 calls 0x2ce80 once when the opening gives way to the table. */
static void rally_ui_race_score(const rally_session *s)
{
  rally_choice *race=&rally_ui->race;
  rally_score_row score={.time=s->timing[0].race_time,.team=0,.model=race->car};
  snprintf(score.name,sizeof score.name,"%.3s",rally_ui->profile.name);
  int category=race->mode==RALLY_CHAMPIONSHIP?0:race->mode==RALLY_TIME_ATTACK?2:1;
  int laps=race->mode==RALLY_CHAMPIONSHIP?rally_ui->profile.choice.laps:race->laps;
  int length=rally_lap_slot(laps);
  rally_ui->score_group=rally_score_group(category,race->track-1,length,0);
  rally_score_row tail;
  int has_tail=rally_score_read(&rally_ui->profile.scores,rally_ui->score_group,RALLY_SCORE_SLOTS-1,&tail);
  char directory[1100],path[1200],name[16];
  if(category!=2 && rally_record_usable && rally_recording.active && rally_recording.count && has_tail && score.time<=tail.time){
   unsigned id=rally_score_free_replay(&rally_ui->profile.scores,rally_ui->score_group);
   snprintf(name,sizeof name,"REP%d%d%d%c.RPL",length,category,race->track-1,'A'+(int)id);
   if(id && rally_score_paths(directory,sizeof directory,path,sizeof path,name,&score) &&
      rally_score_write(directory,path))score.replay=id;
  }
  unsigned saved_id=score.replay;
  rally_ui->score_rank=rally_score_insert(&rally_ui->profile.scores,rally_ui->score_group,&score);
  score.replay=0;
  score.time=s->timing[0].best_lap;
  rally_score_insert(&rally_ui->profile.scores,rally_score_group(category,race->track-1,length,1),&score);
  rally_ui->score_ready=1;
  if(!rally_ui_save()){
   snprintf(rally_ui->message,sizeof rally_ui->message,"PROGRESSI NON SALVATI: CONTROLLARE IL PROFILO");
   return;
  }
  if(saved_id && getenv("OS_RALLY_NAME_TRACE"))
   printf("Rally DOS recording: %s rank=%d records=%u\n",name,rally_ui->score_rank+1,rally_recording.count);
  if(category!=2 && rally_ui->score_rank>=0 && has_tail && tail.replay>0 && tail.replay<=RALLY_SCORE_SLOTS &&
     !rally_score_still_referenced(&rally_ui->profile.scores,rally_ui->score_group,&tail)){
   char old[1200],old_dir[1100];
   snprintf(name,sizeof name,"REP%d%d%d%c.RPL",length,category,race->track-1,'A'+(int)tail.replay);
   if(rally_score_paths(old_dir,sizeof old_dir,old,sizeof old,name,&tail) &&
      (!saved_id || strcmp(path,old)) && !remove(old))rmdir(old_dir);
  }
}

static void rally_ui_finish(rally_session*s)
{
 if(!rally_ui || !rally_ui->from_menu || (rally_ui->reported && !rally_ui->replaying))return;
 int recorded=rally_public_record && !rally_public_error;
 int replay_ok=rally_ui_replay_complete(s);
 if(!rally_ui->replaying)rally_ui->score_replay=recorded && replay_ok;
 if(!replay_ok)snprintf(rally_ui->message,sizeof rally_ui->message,"REPLAY NON VERIFICATO / SCRITTURA FALLITA");
 if(rally_ui->replaying){rally_ui->replaying=0;rally_ui->from_menu=0;return;}
 rally_attack_keep(s);
 for(int i=0;i<s->count;i++){rally_ui->places[i]=s->finish_place[i];rally_ui->times[i]=s->timing[i].race_time;}rally_attack_result();rally_ui->best_lap=s->timing[0].best_lap;rally_ui->frames=s->frames;rally_ui->result=1;rally_ui->reported=1;
 printf("Rally frontend: results track=%d mode=%d frames=%u championship=%d round=%d crc=%08x\n",rally_ui->race.track,rally_ui->race.mode,s->frames,rally_ui->champ_status,rally_ui->profile.championship.round,rally_ui_session_crc(s));fflush(stdout);
}
static void rally_ui_leave_championship(const rally_session *session)
{
 if(session->count!=RALLY_ENTRANTS)return;
 int status=rally_championship_abandon(&rally_ui->profile,session->place);
 if(!status)return;
 rally_ui->champ_status=status;
 rally_ui->result=1;
 if(!rally_ui_save())
  snprintf(rally_ui->message,sizeof rally_ui->message,"PROGRESSI NON SALVATI: CONTROLLARE IL PROFILO");
 if(getenv("OS_RALLY_NAME_TRACE"))
  printf("Rally Championship abandoned: track=%d round=%d weather_left=%d\n",
         rally_ui->race.track,rally_ui->profile.championship.round,rally_ui->profile.championship.weather_left);
}
/* STARTL 0x40b00 sends at least one unit per CD channel, even with the
 * player slider at zero. Disabling music is a separate transport action. */
static void rally_cd_volume(int slider)
{
 int level=slider>>7;
 snd_cd_volume((level?level:1)/255.f);
}

static int rally_cd_request(int track,int loop)
{
 if(track && (!rally_ui || !rally_ui->cd_toc.enabled || rally_ui->cd_tray_open))return 0;
 /* 0x408f4 remembers the request before checking the disc's track range. */
 if(rally_ui)rally_ui->cd_repeat_track=loop?track:0;
 if(track && (track<rally_ui->cd_toc.first || track>rally_ui->cd_toc.last))return 0;
 return snd_cd(track,0);
}
/* STARTL 0x40970. The drive reports EOF; the game restarts the track only
 * when its next status poll is due. A paused drive keeps its previous tick. */
static void rally_cd_poll(uint32_t now)
{
 if(!rally_ui)return;
 rally_ui->cd_clock=now;
 if(!rally_ui->cd_toc.enabled || rally_ui->cd_tray_open ||
    now-rally_ui->cd_last_poll<40 || snd_cd_paused())return;
 rally_ui->cd_last_poll=now;
 int track=rally_ui->cd_repeat_track;
 if(track && !snd_cd_track())rally_cd_request(track,1);
}
static int rally_ui_music_start(int track)
{
 if(!rally_ui || !rally_ui->from_menu || !rally_ui->race.music || rally_ui->cd_tray_open || track<1 || track>7)return 0;
 int song=rally_tables.cd_tracks[track-1];
 int ok=rally_cd_request(song,1);
 printf("Rally CD: track=%d playing=%d\n",song,ok);
 return ok;
}
