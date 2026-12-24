#ifndef OPENSCREAMER_RALLY_RACE_TABLES_H
#define OPENSCREAMER_RALLY_RACE_TABLES_H

#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_competition.h"

/* Original per-program data loaded by STARTL 0x25ddc and its four peers. */
typedef struct {
    rally_car_spec cars[RALLY_CAR_SPECS];
    uint32_t dashboards[8][22];
    int cd_tracks[7];
    float damage[3];
    rally_competition_config competition;
} rally_race_tables;

int rally_race_tables_read(rally_race_tables *out, const char *cars, size_t car_size,
                           const char *dash, size_t dash_size, const char *misc, size_t misc_size);
#endif
