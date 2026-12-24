#ifndef OPENSCREAMER_SR_HUD_H
#define OPENSCREAMER_SR_HUD_H

#include <stdint.h>

#include "engine/render_format.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_hud_scores.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_clock.h"

extern int rally_battle_choice;
extern uint32_t rally_battle_blink_origin;
extern float rally_solo_finish_time;
extern rally_score_scroll_state rally_result_scroll;

void rally_glide_dial(int player,const int points[4][2],const os_pixel *colour);
void rally_needle_put(void *context,int x,int y);
void rally_hud_shade(int x,int y,int w,int h);
void rally_result_clip(int top,int bottom);
rally_champ_standings rally_champ_live_table(const rally_session *s);
void rally_leader_mark(const rally_session *s,int subject);
void rally_present_hud(int view,int subject,float easing,rally_clock_sample time,int paused,int failed,int pause_menu);

#endif
