/* sr_engine.h - Screamer Rally behind the contract, and its parts one after another: see sr_engine.c */
#ifndef OPENSCREAMER_SR_ENGINE_H
#define OPENSCREAMER_SR_ENGINE_H

#include "engine/engine.h"

/* Screamer Rally as a host knows it: the contract's entries (engine/engine.h) */
extern const os_engine sr_engine;

int sr_part(int argc, char **argv);

#endif
