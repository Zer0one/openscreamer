#ifndef OPENSCREAMER_SR_SAVE_HOST_H
#define OPENSCREAMER_SR_SAVE_HOST_H

#include <stdint.h>
#include <stdio.h>
#include "engine/content_profile.h"
#include "engine/player_input.h"
#include "common/sound.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"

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

extern rally_ui_state*rally_ui;
extern FILE*rally_public_record,*rally_public_replay;
extern uint32_t rally_public_crc,rally_public_content,rally_public_frames,rally_public_expected_state;
extern rally_dos_cursor rally_ranked_cursor;
extern rally_dos_recording rally_recording;
extern unsigned char *rally_record_storage;
extern unsigned rally_storage_slots;
extern int rally_record_usable;

rally_ui_state*rally_ui_state_get(void);
int rally_ui_save(void);
void rally_ui_env(const rally_choice*c);
int rally_ui_launch(rally_choice choice,int replay);
int rally_ui_launch_private(const rally_replay_info *info);
int rally_ui_launch_ranked(int length,int category,int circuit,const rally_score_row *score);
void rally_ui_reserve_replay(void);
int rally_read_dos_records(const rally_dos_playback *dos,unsigned char *records,unsigned limit);
int rally_ui_battle_launch(rally_ui_state *ui);
unsigned rally_ui_attract_index(const rally_ui_state *ui);
int rally_ui_attract_launch(rally_ui_state *ui);
uint32_t rally_ui_content_crc(const os_rally_paths*p,int track);
void rally_ui_replay_path(char*out,size_t n,int track,int temporary);
void rally_ui_put32(unsigned char*p,uint32_t x);
uint32_t rally_ui_get32(const unsigned char*p);
uint32_t rally_ui_session_crc(const rally_session*s);
int rally_ui_replay_read(const char*name,rally_replay_info*info,uint32_t*state);
int rally_ui_replay_inspect(int track,rally_replay_info*info);
int rally_ui_replay_begin(const os_rally_paths*p,int track,rally_session *session);
int rally_ui_input(rally_car_input*input,float*steer,int*analog,int*pilot,unsigned frame,unsigned*ticks);
void rally_ui_record_race(const rally_session *s,const int models[6]);
void rally_ui_record_controls(const controls_state *c,const rally_car_input *input, int pilot,rally_clock_sample clock,const int32_t *recorded_words);
void rally_ui_save_attack(const rally_session *session);
void rally_ui_race_score(const rally_session *s);
void rally_ui_finish(rally_session*s);
void rally_ui_leave_championship(const rally_session *session);
void rally_cd_volume(int slider);
int rally_cd_request(int track,int loop);
void rally_cd_poll(uint32_t now);
int rally_ui_music_start(int track);

#endif
