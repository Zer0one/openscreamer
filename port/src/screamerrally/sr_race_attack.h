#ifndef OPENSCREAMER_SR_RACE_ATTACK_H
#define OPENSCREAMER_SR_RACE_ATTACK_H

#include <stdint.h>
#include "engine/content_profile.h"
#include "common/scene.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_drive.h"

extern struct sr_attack {
 sr_session session;sr_replay_info info;unsigned char *inputs,*private_inputs;
 int active,ready,place,verified,preserve_existing;uint32_t content,expected_state;
 int kept_private;uint32_t winner_inputs,winner_state;
 float best_time;scene_object *vehicle,*shadow;car_pose pose;
} sr_attack;

void sr_attack_prefer_native(void);
void sr_attack_select(sr_choice *choice);
int sr_attack_plan(int track,const os_rally_paths*paths);
void sr_attack_rank(void);
int sr_attack_tick(const sr_world*w);
void sr_attack_keep(const sr_session*s);
int sr_attack_validate(const sr_world*w);
void sr_attack_result(void);

#endif
