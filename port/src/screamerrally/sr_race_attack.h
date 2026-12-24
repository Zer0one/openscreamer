#ifndef OPENSCREAMER_SR_RACE_ATTACK_H
#define OPENSCREAMER_SR_RACE_ATTACK_H

#include <stdint.h>
#include "engine/content_profile.h"
#include "common/scene.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_drive.h"

extern struct rally_attack {
 rally_session session;rally_replay_info info;unsigned char *inputs,*private_inputs;
 int active,ready,place,verified,preserve_existing;uint32_t content,expected_state;
 int kept_private;uint32_t winner_inputs,winner_state;
 float best_time;scene_object *vehicle,*shadow;car_pose pose;
} rally_attack;

void rally_attack_prefer_native(void);
void rally_attack_select(rally_choice *choice);
int rally_attack_plan(int track,const os_rally_paths*paths);
void rally_attack_rank(void);
int rally_attack_tick(const rally_world*w);
void rally_attack_keep(const rally_session*s);
int rally_attack_validate(const rally_world*w);
void rally_attack_result(void);

#endif
