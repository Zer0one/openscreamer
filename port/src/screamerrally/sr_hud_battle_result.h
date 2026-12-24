#ifndef OPENSCREAMER_SR_HUD_BATTLE_RESULT_H
#define OPENSCREAMER_SR_HUD_BATTLE_RESULT_H

#include "screamerrally/sr_sim.h"

int rally_battle_result_event(int *choice,unsigned event);
void rally_battle_results(const rally_session *s,int choice,unsigned blink);

#endif
