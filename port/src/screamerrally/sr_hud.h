#ifndef OPENSCREAMER_SR_HUD_H
#define OPENSCREAMER_SR_HUD_H

#include <stdint.h>

#include "engine/render_format.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_hud_scores.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_clock.h"

extern int sr_battle_choice;
extern uint32_t sr_battle_blink_origin;
extern float sr_solo_finish_time;
extern sr_score_scroll_state sr_result_scroll;

void sr_glide_dial(int player,const int points[4][2],const os_pixel *colour);
void sr_needle_put(void *context,int x,int y);
void sr_hud_shade(int x,int y,int w,int h);
void sr_result_clip(int top,int bottom);
sr_champ_standings sr_champ_live_table(const sr_session *s);
void sr_leader_mark(const sr_session *s,int subject);
void sr_present_hud(int view,int subject,float easing,sr_clock_sample time,int paused,int failed,int pause_menu);

/* the state (engine/state.h) */
struct os_state;
void sr_hud_state_list(struct os_state *io);

#endif
