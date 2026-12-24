/* s1_race_setup.h - a race of Screamer made ready: see s1_race_setup.c */
#ifndef OPENSCREAMER_S1_RACE_SETUP_H
#define OPENSCREAMER_S1_RACE_SETUP_H

#include "common/backdrop.h"
#include "common/path.h"

int s1_race_setup(const char *data, int track, path **road, sky *sk);

#endif
