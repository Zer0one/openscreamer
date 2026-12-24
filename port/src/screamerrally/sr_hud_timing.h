#ifndef OPENSCREAMER_SR_HUD_TIMING_H
#define OPENSCREAMER_SR_HUD_TIMING_H

#include "screamerrally/sr_sim_laps.h"

/* STARTL 0x1c97c, 0x1cb64, 0x3a4b0. The callbacks update a single gap
 * shared by both viewports. Only the second-place driver sees it in Battle. */
typedef struct {
    char gap[32];
    float gap_time, best_time, sector_hold;
    char sector_time[5][32], sector_delta[5][32];
} sr_timing_hud;

void sr_sector_reset(sr_timing_hud *hud,float first_record);
void sr_sector_event(sr_timing_hud *hud,const sr_race_event *event, const sr_race_car *car,const float records[5]);
void sr_sector_frame(sr_timing_hud *hud,sr_race_car *car, const sr_race_rules *rules,float elapsed, const char *this_lap,const char *best_lap);
void sr_timing_event(sr_timing_hud *hud,const sr_race_event *event,int player);
void sr_draw_gap(const sr_timing_hud *hud,int split,int player,int place);
void sr_draw_best_lap(sr_timing_hud *hud,float elapsed,const char *label);
void sr_wrong_way(float *timer,float direction,float elapsed,int player, int split,int paused,int view,const char *label);

#endif
