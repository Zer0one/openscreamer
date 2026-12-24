#ifndef OPENSCREAMER_SR_RACE_HOST_H
#define OPENSCREAMER_SR_RACE_HOST_H

#include <stdint.h>
#include <stdio.h>
#include "engine/content_profile.h"
#include "common/view.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_timing.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_trackside.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_tables.h"
#include "screamerrally/sr_world_path.h"

typedef struct {
 rally_chase_pose previous,current;
 float easing[100];
 float reflection_rate;
 rally_trackside trackside;
 int far_view,view,snap_pending;
 int previous_view,previous_target,previous_row;
} rally_host_camera;

extern rally_race_tables rally_tables;
extern rally_timing_hud rally_split_times;
extern float rally_wrong_way_time[RALLY_ENTRANTS];
extern rally_instruments rally_dials[2];
extern rally_text_line rally_game_text[64];
extern FILE *rally_world_log;
extern rally_session rally_race_session;
extern int rally_session_on,rally_entrant_model[RALLY_ENTRANTS];
extern rally_path rally_signs;
extern rally_direction rally_direction_state[2];
extern rally_host_camera rally_second_camera,rally_rear_camera;
extern int rally_mirror_on;

int rally_host_session(rally_drive *player,int track,int selected,const os_rally_paths*graphics);
unsigned char *rally_read_content(const char *name,size_t *size);
int rally_load_local_text(const char *path, rally_text_line *lines, int capacity);
int rally_load_world(const os_rally_paths *paths);
int rally_load_race_tables(void);
int rally_prepare_drive(rally_drive*d,const os_rally_paths*p,int t,int c,const camera*point);
int rally_host_load_cameras(rally_host_camera *camera,int track);
void rally_host_camera_update(rally_host_camera *chase,const rally_drive *drive,int snap,float step);
int rally_host_tick(rally_drive *drive,rally_host_camera *chase,int automatic,FILE *trace,unsigned ticks,int defer_camera,uint32_t effect_ticks);
int rally_host_report(void);
void rally_host_close(void);

#endif
