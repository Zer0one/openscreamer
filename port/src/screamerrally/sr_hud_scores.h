#ifndef OPENSCREAMER_SR_HUD_SCORES_H
#define OPENSCREAMER_SR_HUD_SCORES_H

#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_save_choice.h"

/* STARTL 0x3c8e2..0x3cc37. Scrolling advances only when the
 * highlighted driver is below the first displayed rows. */
typedef struct { float scroll;int first; } sr_score_scroll_state;

void sr_solo_score_board(const sr_choice_disk *scores,int group,int rank,int circuit, int arcade,int choices,int choice,unsigned blink_ticks,float timer,float elapsed, sr_score_scroll_state *state);
/* `replay`: 1 with a replay to choose, 0 without; -1: it cannot be left yet, and offers nothing (0x3c203) */
void sr_champ_score_board(const sr_champ_standings *table,int saved,int circuit, int replay,int choice,unsigned ticks);

#endif
