/* launcher_engine.h - the launcher as a host knows it: see launcher_engine.c */
#ifndef OPENSCREAMER_LAUNCHER_ENGINE_H
#define OPENSCREAMER_LAUNCHER_ENGINE_H

#include "engine/engine.h"

extern const os_engine launcher_engine;

/* 1: the part that is next is the launcher's, not a game's */
int launcher_due(void);

#endif
