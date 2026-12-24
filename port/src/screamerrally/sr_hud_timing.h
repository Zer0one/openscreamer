#ifndef OPENSCREAMER_SR_HUD_TIMING_H
#define OPENSCREAMER_SR_HUD_TIMING_H

#include "screamerrally/sr_sim_laps.h"

/* STARTL 0x1c97c, 0x1cb64, 0x3a4b0. The callbacks update a single gap
 * shared by both viewports. Only the second-place driver sees it in Battle. */
typedef struct {
    char gap[32];
    float gap_time, best_time, sector_hold;
    char sector_time[5][32], sector_delta[5][32];
} rally_timing_hud;

void rally_sector_reset(rally_timing_hud *hud,float first_record);
void rally_sector_event(rally_timing_hud *hud,const rally_race_event *event, const rally_race_car *car,const float records[5]);
void rally_sector_frame(rally_timing_hud *hud,rally_race_car *car, const rally_race_rules *rules,float elapsed, const char *this_lap,const char *best_lap);
void rally_timing_event(rally_timing_hud *hud,const rally_race_event *event,int player);
void rally_draw_gap(const rally_timing_hud *hud,int split,int player,int place);
void rally_draw_best_lap(rally_timing_hud *hud,float elapsed,const char *label);
void rally_wrong_way(float *timer,float direction,float elapsed,int player, int split,int paused,int view,const char *label);

#endif
