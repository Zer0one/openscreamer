#ifndef OS_RALLY_FRONTEND_H
#define OS_RALLY_FRONTEND_H
#include <stddef.h>
#include <stdint.h>
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_save_choice.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {RALLY_ARCADE,RALLY_CHAMPIONSHIP,RALLY_TIME_ATTACK,RALLY_FREE_DRIVING};
enum {RALLY_PROFILE_LEGACY_BYTES=3072,RALLY_PROFILE_V6_BYTES=6144,RALLY_PROFILE_BYTES=RALLY_PROFILE_V6_BYTES+RALLY_CHOICE_DISK_BYTES,RALLY_REPLAY_FRAME_BYTES=24,RALLY_REPLAY_HEADER_BYTES=80};
typedef struct {
 int mode,track,car,team,condition,laps,difficulty,automatic,music;
 rally_car_setup setup;
 int detail,disable_damage,hide_ghost;
} rally_choice;
typedef struct {
 int active,league,round,team,car,weather_left,condition;
 uint32_t seed;int points[6];rally_choice choice;int prize_pending;
} rally_championship;
typedef struct {
 uint32_t lap,total;char name[16];
} rally_record;
typedef struct {
 char name[16];rally_choice choice;int open_league,open_tracks,fifth[4];
 rally_car_setup setups[4][5][4];int selected_setup[4][5];
 rally_championship championship;
 rally_record legacy_record[3][7][4]; /* Preserve older standalone scores when saving the sidecar. */
 char second_name[4];
 int manual[2], battle_car[2], circuit_slot, battle_opponents;
 rally_choice_disk scores;
} rally_profile;
typedef struct {
 int count,mode,track,laps,detail,damage_enabled,music;
 int models[6],automatic[2];
 char names[2][4];
 rally_car_setup standard;
} rally_battle_start;
int rally_battle_prepare(const rally_profile *,rally_battle_start *);
enum { RALLY_PRIVATE_REPLAY_VERSION=13 };
static inline rally_physics rally_private_physics(unsigned version)
{
 if(version<8)return RALLY_PHYSICS_OSR_5_7;
 if(version<10)return RALLY_PHYSICS_OSR_8_9;
 if(version==10)return RALLY_PHYSICS_OSR_10;
 if(version==11)return RALLY_PHYSICS_OSR_11;
 if(version==12)return RALLY_PHYSICS_OSR_12;
 return RALLY_PHYSICS_DOS;
}
typedef struct {rally_choice choice;uint32_t frames,content_crc,input_crc;int start_side;unsigned version;int fifth;} rally_replay_info;
typedef struct {rally_car_input pedals;float steer;int analog,pilot;unsigned ticks;} rally_replay_frame;
extern const int rally_league[4][7],rally_track_order[7];
enum {RALLY_GARAGE_CAR,RALLY_GARAGE_SLOT,RALLY_GARAGE_ACTION};
enum {RALLY_NAV_LEFT,RALLY_NAV_RIGHT,RALLY_NAV_UP,RALLY_NAV_DOWN,RALLY_NAV_ENTER,RALLY_NAV_ESCAPE};
enum {RALLY_GARAGE_STAY,RALLY_GARAGE_BACK,RALLY_GARAGE_RACE,RALLY_GARAGE_CONFIGURE};
typedef struct {int stage,car,slot,action;} rally_garage;
typedef struct {int sample,hz,restart;} rally_menu_cue;
int rally_garage_input(rally_garage *,int mode,int fifth,int event,rally_menu_cue *);
int rally_garage_event(rally_garage *,int mode,int fifth,int event);
int rally_profile_setup_select(rally_profile *,int slot);
int rally_profile_setup_store(rally_profile *,int slot);

typedef struct {rally_car_setup draft;int selected,editing,candidate;float phase,left,right;unsigned blink_origin;rally_menu_cue cue;} rally_setup_editor;
/* 0x333dc: two-column component selection, edit/accept/cancel, Save/Exit. */
void rally_setup_editor_init(rally_setup_editor *,const rally_car_setup *);
enum {RALLY_SETUP_SPRITE,RALLY_SETUP_CENTRE,RALLY_SETUP_TEXT};
typedef void (*rally_setup_draw_fn)(int kind,int id,int x,int y);
void rally_setup_editor_draw(rally_setup_editor *,int scale,unsigned ticks,float step,rally_setup_draw_fn draw);
void rally_setup_editor_tick(rally_setup_editor *,float step);
int rally_setup_editor_event(rally_setup_editor *,int event);
typedef struct {int selected,length,quit,answer;char name[4];} rally_name_entry;
void rally_name_init(rally_name_entry *,const char *);
/* Returns 1 commit, 2 quit, 0 editing. Character is A..Z or zero. */
int rally_name_input(rally_name_entry *,int event,int character,rally_menu_cue *);
int rally_name_event(rally_name_entry *,int event,int character);
void rally_profile_init(rally_profile *);
void rally_profile_sync_dos(rally_profile *);
int rally_profile_from_dos(rally_profile *,const unsigned char *file,size_t size);
int rally_lap_slot(int laps);
int rally_choice_valid(const rally_choice *);
int rally_profile_valid(const rally_profile *);
int rally_profile_encode(const rally_profile *,unsigned char *,size_t);
int rally_profile_decode(rally_profile *,const unsigned char *,size_t);
int rally_championship_start(rally_profile *,int league,uint32_t seed);
int rally_championship_weather(const rally_championship *,uint32_t *state);
int rally_championship_next(rally_profile *,rally_choice *);
/* Unique places 1..6. Advances once only while active. Returns 1 continuing,
 * 2 won, 3 lost, 0 rejected. Host commits it only when leaving results. */
int rally_championship_result(rally_profile *,const int places[6]);
int rally_championship_collect_prize(rally_profile *);
int rally_championship_abandon(rally_profile *,const int places[6]);
uint32_t rally_crc32(uint32_t crc,const void *,size_t);
int rally_replay_header_encode(const rally_replay_info *,unsigned char *,size_t);
int rally_replay_header_decode(rally_replay_info *,const unsigned char *,size_t);
int rally_replay_frame_encode(const rally_replay_frame *,unsigned char *,size_t);
int rally_replay_frame_decode(rally_replay_frame *,const unsigned char *,size_t);
#ifdef __cplusplus
}
#endif
#endif
