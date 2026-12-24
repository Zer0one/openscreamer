/* s2_engine.h - Screamer 2 behind the contract, and its parts one after another: see s2_engine.c */
#ifndef OPENSCREAMER_S2_ENGINE_H
#define OPENSCREAMER_S2_ENGINE_H

#include "engine/engine.h"

/* Screamer 2 as a host knows it: the contract's entries (engine/engine.h) */
extern const os_engine s2_engine;

int s2_part(int argc, char **argv);

#endif
