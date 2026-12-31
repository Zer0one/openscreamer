#ifndef OPENSCREAMER_SR_SAVE_HOST_H
#define OPENSCREAMER_SR_SAVE_HOST_H

#include <stdint.h>
#include <stdio.h>
#include "engine/content_profile.h"
#include "engine/state.h"
#include "engine/player_input.h"
#include "common/sound.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_link.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_race_order.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"

typedef struct {
 sr_profile profile;sr_race_order order; /* the race the menu asked for (sr_race_order.h) */
 uint32_t random_state;
 sr_dos_playback dos_replay;
 sr_dos_playback dos_ghost;
 uint32_t dos_ghost_crc;
 int private_ghost;
 unsigned char last_settings[380];
 int settings_initialized,last_difficulty,invalid_dos_ghost;
 sr_battle_start battle;
 sr_link link;                           /* the network game, from the list of its players to the end of its race */
 int battle_active,return_to_multiplayer,return_to_circuit,return_to_garage,volume[2],cd_tray_open;
 rally_cd_toc cd_toc;
 uint32_t cd_clock,cd_last_poll;
 int cd_repeat_track,menu_cd_track;
 sr_champ_standings champ_table;
 int champ_saved,score_group,score_rank,score_ready,score_replay,replay_from_score;
 int race_side,roster_fifth,name_needed;int loaded,profile_error,result,reported,league,champ_status,continuing;
 /* which ghost the time attack in hand found in the player's files (0 none, 1 one of the game's
  * records, 2 one of the port's own) and what its file said of it: a state's race that is
  * begun again takes them from here, not from the files as they are by then (sr_race_attack.c) */
 int ghost_found;sr_replay_info ghost_info;
 int ghost_present;int places[SR_ENTRANTS];float times[SR_ENTRANTS],best_lap;unsigned frames;
 int variant_set,renderer,highcolor;
 int startup_seen,attract,name_player_after_demo;
 /* STRT3FX keeps the Glide backdrop's clear colour in the word at 0x81e1c:
  * 0xffff in the program image, then whatever the last circuit left. */
 int glide_clear_set;uint16_t glide_clear;
 float reflection_rate;   /* 0xaa448, as the last race left it; 0: no race yet, the program's .008 */
 float race_mesh_phase;
 /* the view of the race in hand; whether Default View named it, and the profile's stays as it was;
  * whether the profile has a view, volumes or a next attract circuit its file has not */
 int view,view_named,unsaved;
 size_t script_at;char message[128];
} sr_ui_state;

extern sr_ui_state*sr_ui;
extern int sr_public_record,sr_public_replay;   /* 1: the race in hand is being kept / is one seen again (sr_save_host.c) */
extern uint32_t sr_public_crc,sr_public_content,sr_public_frames,sr_public_expected_state;
extern sr_dos_cursor sr_ranked_cursor;
extern sr_dos_recording sr_recording;
extern unsigned char *sr_record_storage;
extern unsigned sr_storage_slots;
extern int sr_record_usable;

sr_ui_state*sr_ui_state_get(void);
void sr_ui_replay_close(void);              /* a race's controls in the port's own form let go */
/* the state (engine/state.h): the kept record; a race's controls as they are kept */
void sr_kept_state_list(os_state *io);
void sr_save_state_list(os_state *io);
/* the menu orders a race: this choice, to drive or (replay) to see again; in force from now on (sr_race_order.h) */
void sr_race_order_give(sr_ui_state*k,const sr_choice*choice,int replay);
int sr_ui_save(void);
const sr_championship *sr_ui_championship(const sr_ui_state *k);   /* the one in hand: the linked players', or the player's own */
int sr_ui_launch(sr_choice choice,int replay);
int sr_ui_launch_private(const sr_replay_info *info);
int sr_ui_launch_ranked(int length,int category,int circuit,const sr_score_row *score);
void sr_ui_reserve_replay(void);
int sr_read_dos_records(const sr_dos_playback *dos,unsigned char *records,unsigned limit);
int sr_ui_battle_launch(sr_ui_state *ui);
unsigned sr_ui_attract_index(const sr_ui_state *ui);
int sr_ui_attract_launch(sr_ui_state *ui);
uint32_t sr_ui_content_crc(const os_rally_paths*p,int track);
void sr_ui_replay_path(char*out,size_t n,int track,int temporary);
void sr_ui_put32(unsigned char*p,uint32_t x);
uint32_t sr_ui_get32(const unsigned char*p);
uint32_t sr_ui_session_crc(const sr_session*s);
int sr_ui_replay_read(const char*name,sr_replay_info*info,uint32_t*state);
int sr_ui_replay_inspect(int track,sr_replay_info*info);
int sr_ui_replay_begin(const os_rally_paths*p,int track,sr_session *session);
int sr_ui_input(sr_car_input*input,float*steer,int*analog,int*pilot,unsigned frame,unsigned*ticks);
void sr_ui_record_race(const sr_session *s,const int models[6]);
void sr_ui_record_controls(const controls_state *c,const sr_car_input *input, int pilot,sr_clock_sample clock,const int32_t *recorded_words);
void sr_ui_save_attack(const sr_session *session);
void sr_ui_race_score(const sr_session *s);
void sr_ui_finish(sr_session*s);
void sr_ui_leave_championship(const sr_session *session);
void sr_cd_volume(int slider);
int sr_cd_request(int track,int loop);
/* the game's own request, by the number the track has on its own disc (common/cdaudio.c) */
int sr_cd_song(int song,int loop);
void sr_cd_changed(void);       /* another disc in the drive, or none (engine/engine.h, disc) */
void sr_cd_poll(uint32_t now);
int sr_ui_music_start(int track);

#endif
