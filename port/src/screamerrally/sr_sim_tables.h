#ifndef OPENSCREAMER_SR_SIM_TABLES_H
#define OPENSCREAMER_SR_SIM_TABLES_H

#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_competition.h"

/* Original per-program data loaded by STARTL 0x25ddc and its four peers. */
typedef struct {
    sr_car_spec cars[SR_CAR_SPECS];
    uint32_t dashboards[8][22];
    int cd_tracks[7];
    float damage[3];
    sr_competition_config competition;
} sr_race_tables;

int sr_race_tables_read(sr_race_tables *out, const char *cars, size_t car_size,
                           const char *dash, size_t dash_size, const char *misc, size_t misc_size);
#endif
