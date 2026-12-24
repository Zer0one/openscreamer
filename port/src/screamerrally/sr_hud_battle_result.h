#ifndef OPENSCREAMER_SR_HUD_BATTLE_RESULT_H
#define OPENSCREAMER_SR_HUD_BATTLE_RESULT_H

#include "screamerrally/sr_sim.h"

int sr_battle_result_event(int *choice,unsigned event);
void sr_battle_results(const sr_session *s,int choice,unsigned blink);

#endif
