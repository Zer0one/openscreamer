#ifndef OS_RALLY_FRONTEND_H
#define OS_RALLY_FRONTEND_H
#include <stddef.h>
#include <stdint.h>
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_save_choice.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {SR_ARCADE,SR_CHAMPIONSHIP,SR_TIME_ATTACK,SR_FREE_DRIVING};
enum {SR_PROFILE_LEGACY_BYTES=3072,SR_PROFILE_V6_BYTES=6144,SR_PROFILE_BYTES=SR_PROFILE_V6_BYTES+SR_CHOICE_DISK_BYTES,SR_REPLAY_FRAME_BYTES=24,SR_REPLAY_HEADER_BYTES=80};
typedef struct {
 int mode,track,car,team,condition,laps,difficulty,automatic,music;
 sr_car_setup setup;
 int detail,disable_damage,hide_ghost;
} sr_choice;
typedef struct {
 int active,league,round,team,car,weather_left,condition;
 uint32_t seed;int points[6];sr_choice choice;int prize_pending;
} sr_championship;
typedef struct {
 uint32_t lap,total;char name[16];
} sr_record;
typedef struct {
 char name[16];sr_choice choice;int open_league,open_tracks,fifth[4];
 sr_car_setup setups[4][5][4];int selected_setup[4][5];
 sr_championship championship;
 sr_record legacy_record[3][7][4]; /* Preserve older standalone scores when saving the sidecar. */
 char second_name[4];
 int manual[2], battle_car[2], circuit_slot, battle_opponents;
 sr_choice_disk scores;
} sr_profile;
typedef struct {
 int count,mode,track,laps,detail,damage_enabled,music;
 int models[6],automatic[2];
 char names[2][4];
 sr_car_setup standard;
} sr_battle_start;
int sr_battle_prepare(const sr_profile *,sr_battle_start *);
enum { SR_PRIVATE_REPLAY_VERSION=14 };
static inline sr_physics sr_private_physics(unsigned version)
{
 if(version<8)return SR_PHYSICS_OSR_5_7;
 if(version<10)return SR_PHYSICS_OSR_8_9;
 if(version==10)return SR_PHYSICS_OSR_10;
 if(version==11)return SR_PHYSICS_OSR_11;
 if(version==12)return SR_PHYSICS_OSR_12;
 return SR_PHYSICS_DOS;
}
typedef struct {sr_choice choice;uint32_t frames,content_crc,input_crc;int start_side;unsigned version;int fifth;int damage_fix;} sr_replay_info;
typedef struct {sr_car_input pedals;float steer;int analog,pilot;unsigned ticks;} sr_replay_frame;
extern const int sr_league[4][7],sr_track_order[7];
enum {SR_GARAGE_CAR,SR_GARAGE_SLOT,SR_GARAGE_ACTION};
enum {SR_NAV_LEFT,SR_NAV_RIGHT,SR_NAV_UP,SR_NAV_DOWN,SR_NAV_ENTER,SR_NAV_ESCAPE};
enum {SR_GARAGE_STAY,SR_GARAGE_BACK,SR_GARAGE_RACE,SR_GARAGE_CONFIGURE};
typedef struct {int stage,car,slot,action;} sr_garage;
typedef struct {int sample,hz,restart;} sr_menu_cue;
int sr_garage_input(sr_garage *,int mode,int fifth,int event,sr_menu_cue *);
int sr_garage_event(sr_garage *,int mode,int fifth,int event);
int sr_profile_setup_select(sr_profile *,int slot);
int sr_profile_setup_store(sr_profile *,int slot);

typedef struct {sr_car_setup draft;int selected,editing,candidate;float phase,left,right;unsigned blink_origin;sr_menu_cue cue;} sr_setup_editor;
/* 0x333dc: two-column component selection, edit/accept/cancel, Save/Exit. */
void sr_setup_editor_init(sr_setup_editor *,const sr_car_setup *);
enum {SR_SETUP_SPRITE,SR_SETUP_CENTRE,SR_SETUP_TEXT};
typedef void (*sr_setup_draw_fn)(int kind,int id,int x,int y);
void sr_setup_editor_draw(sr_setup_editor *,int scale,unsigned ticks,float step,sr_setup_draw_fn draw);
void sr_setup_editor_tick(sr_setup_editor *,float step);
int sr_setup_editor_event(sr_setup_editor *,int event);
typedef struct {int selected,length,quit,answer;char name[4];} sr_name_entry;
void sr_name_init(sr_name_entry *,const char *);
/* Returns 1 commit, 2 quit, 0 editing. Character is A..Z or zero. */
int sr_name_input(sr_name_entry *,int event,int character,sr_menu_cue *);
int sr_name_event(sr_name_entry *,int event,int character);
void sr_profile_init(sr_profile *);
void sr_profile_sync_dos(sr_profile *);
int sr_profile_from_dos(sr_profile *,const unsigned char *file,size_t size);
int sr_lap_slot(int laps);
int sr_choice_valid(const sr_choice *);
int sr_profile_valid(const sr_profile *);
int sr_profile_encode(const sr_profile *,unsigned char *,size_t);
int sr_profile_decode(sr_profile *,const unsigned char *,size_t);
int sr_championship_start(sr_profile *,int league,uint32_t seed);
int sr_championship_weather(const sr_championship *,uint32_t *state);
int sr_championship_draw(const sr_championship *,uint32_t seed,uint32_t *state);   /* ... by another seed */
int sr_championship_next(sr_profile *,sr_choice *);
/* Unique places 1..6. Advances once only while active. Returns 1 continuing,
 * 2 won, 3 lost, 0 rejected. Host commits it only when leaving results. */
int sr_championship_result(sr_profile *,const int places[6]);
int sr_championship_collect_prize(sr_profile *);
int sr_championship_abandon(sr_profile *,const int places[6]);
uint32_t sr_crc32(uint32_t crc,const void *,size_t);
int sr_replay_header_encode(const sr_replay_info *,unsigned char *,size_t);
int sr_replay_header_decode(sr_replay_info *,const unsigned char *,size_t);
int sr_replay_frame_encode(const sr_replay_frame *,unsigned char *,size_t);
int sr_replay_frame_decode(sr_replay_frame *,const unsigned char *,size_t);
#ifdef __cplusplus
}
#endif
#endif
