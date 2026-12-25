/*
 * flow.h - the bridge: a game whose menus and races are still loops, behind the contract's
 * start, frame and stop (engine/engine.h).
 *
 * The game's parts -- a menu, a race -- run one after another on a coroutine
 * (engine/coroutine.h), each begun from the program's untouched state as before.  Where a part
 * has a picture ready (host_present, below) it stops; `frame` returns to the host, which shows
 * the picture, and the next `frame` goes on from there.  So a host has one loop of its own and
 * no part needs to know.
 *
 * It is a bridge and meant to go: a loop that has become a step (stage A5) returns to the
 * host by itself and no longer calls host_present.  When the last one has, this file and
 * host_present go with it, and only Screamer 2's own menu keeps a coroutine, inside its engine.
 */
#ifndef OPENSCREAMER_FLOW_H
#define OPENSCREAMER_FLOW_H

#include "engine/engine.h"

/* a part of a game: a menu, a race.  It names the part that follows with os_next or os_go
   (host/port.h) and returns what the program ends with if none follows. */
typedef int os_part(int argc, char **argv);

typedef struct os_flow os_flow;

/* The parts of the engines in `games` (bits 1 << OS_GAME_*, 1 << OS_ENGINE_LAUNCHER), the first
   with the arguments of `how`.  When a part asks for a part that is another engine's (os_flow_due),
   the flow ends and says so (OS_FRAME_GAME).  Nothing runs before the first os_flow_frame.
   NULL: no memory. */
os_flow *os_flow_start(os_part *part, unsigned games, const os_start *how);

/* whose part is the next: a game's (OS_GAME_*) or the launcher's (OS_ENGINE_LAUNCHER) */
int      os_flow_due(void);

/* on to the next picture, or to the end */
void     os_flow_frame(os_flow *flow, os_frame_out *out);

/* Let go, wherever it stands: the sound, the pictures on the graphics card, the parts' memory
   and variables (os_state_restore).  What the parts keep for each other in the program's kept
   memory stays (os_slot, the options). */
void     os_flow_stop(os_flow *flow);

/* how much stack the parts have used at most, in bytes */
size_t   os_flow_stack_used(const os_flow *flow);

#endif
