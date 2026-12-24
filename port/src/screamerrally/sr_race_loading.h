#ifndef OPENSCREAMER_SR_RACE_LOADING_H
#define OPENSCREAMER_SR_RACE_LOADING_H

#include "screamerrally/sr_save_choice.h"

int rally_loading_records(const rally_choice_disk *scores,int category,int track,int length, char result[2][32]);

#endif
