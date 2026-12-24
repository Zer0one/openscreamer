#ifndef OPENSCREAMER_SR_RACE_LOADING_H
#define OPENSCREAMER_SR_RACE_LOADING_H

#include "screamerrally/sr_save_choice.h"

int sr_loading_records(const sr_choice_disk *scores,int category,int track,int length, char result[2][32]);

#endif
