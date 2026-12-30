#ifndef OPENSCREAMER_SR_RACE_HOST_H
#define OPENSCREAMER_SR_RACE_HOST_H

#include <stdint.h>
#include <stdio.h>
#include "engine/content_profile.h"
#include "common/view.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_timing.h"
#include "screamerrally/sr_link.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_trackside.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_tables.h"
#include "screamerrally/sr_world_path.h"

typedef struct {
 sr_chase_pose previous,current;
 float easing[100];
 float reflection_rate;
 sr_trackside trackside;
 int far_view,view,snap_pending;
 int previous_view,previous_target,previous_row;
} sr_host_camera;

extern sr_race_tables sr_tables;
extern sr_timing_hud sr_split_times;
extern float sr_wrong_way_time[SR_ENTRANTS];
extern sr_instruments sr_dials[2];
extern sr_text_line sr_game_text[64];
extern FILE *sr_world_log;
extern sr_session sr_race_session;
extern int sr_session_on,sr_entrant_model[SR_ENTRANTS];
extern sr_path sr_signs;
extern sr_direction sr_direction_state[2];
extern sr_host_camera sr_second_camera,sr_rear_camera;
extern int sr_mirror_on;
/* THE PICTURE'S TWO TURNS in this race, the launcher's options (OS_MIRROR, OS_UPDOWN; off: not given): 0x10
   mirrored, 0x20 upside down, as Screamer's option word has them.  The port's own in Rally, on the model of
   Screamer's MIRRO and UPDOW: the scene as it was drawn is turned, the race screen goes on upright, the
   wheel of whoever drives here is reversed when it is mirrored, and what the race screen draws by the scene
   -- "1ST" and the linked drivers' names, the bends' arrows -- turns with it.  Never in the attract race. */
extern int sr_turns;

int sr_host_session(sr_drive *player,int track,int selected,const os_rally_paths*graphics);
unsigned char *sr_read_content(const char *name,size_t *size);
int sr_load_local_text(const char *path, sr_text_line *lines, int capacity);
int sr_load_world(const os_rally_paths *paths);
int sr_load_race_tables(void);
int sr_prepare_drive(sr_drive*d,const os_rally_paths*p,int t,int c,const camera*point);
int sr_host_load_cameras(sr_host_camera *camera,int track);
void sr_host_camera_update(sr_host_camera *chase,const sr_drive *drive,int snap,float step);
void sr_host_link_controls(sr_link_controls *,unsigned ticks);
int sr_host_tick(sr_drive *drive,sr_host_camera *chase,int automatic,FILE *trace,unsigned ticks,int defer_camera,uint32_t effect_ticks);
void sr_rumble_show(int driving);
int sr_host_report(void);
void sr_host_close(void);

/* the state (engine/state.h) */
struct os_state;
void sr_race_host_state_list(struct os_state *io);
void sr_session_peer_state(struct os_state *io,sr_session *s);

#endif
