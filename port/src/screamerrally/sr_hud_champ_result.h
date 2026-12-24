#ifndef OS_RALLY_HUD_CHAMP_RESULT_H
#define OS_RALLY_HUD_CHAMP_RESULT_H

#include "screamerrally/sr_sim.h"

/* Race standings from STARTL 0x3c34a (live) and 0x3c514 (after replay).
 * The live table visits drivers in roster order and places each by rank.
 * The captured table visits the saved entries in rank order. */
typedef struct {
    int rank,finished,team,model;
    char name[4];
    float time;
} rally_champ_driver;

typedef struct {
    int count;
    rally_champ_driver drivers[RALLY_ENTRANTS];
} rally_champ_standings;

#endif
