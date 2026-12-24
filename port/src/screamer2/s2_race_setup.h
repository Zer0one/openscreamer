/* s2_race_setup.h - a race of Screamer 2 made ready: see s2_race_setup.c */
#ifndef OPENSCREAMER_S2_RACE_SETUP_H
#define OPENSCREAMER_S2_RACE_SETUP_H

#include "common/backdrop.h"
#include "common/path.h"

int s2_race_setup(const char *data, int track, path **road, sky *sk);

#endif
