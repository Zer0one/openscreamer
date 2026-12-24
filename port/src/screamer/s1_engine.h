/* s1_engine.h - Screamer behind the contract, and its parts one after another: see s1_engine.c */
#ifndef OPENSCREAMER_S1_ENGINE_H
#define OPENSCREAMER_S1_ENGINE_H

#include "engine/engine.h"

/* Screamer as a host knows it: the contract's entries (engine/engine.h) */
extern const os_engine s1_engine;

int s1_part(int argc, char **argv);

#endif
