/*
 * flow.h - a game's parts, one after another, behind the contract's start, frame and stop
 * (engine/engine.h).
 *
 * The game's parts -- a menu, a race -- follow one another, each begun from the program's
 * untouched state as before.  A part goes on by steps, one picture a call, and the host has the
 * one loop.
 *
 * One part cannot: Screamer 2's own menu shows its pictures from inside the routines converted
 * from the program.  It stays a loop and runs on a coroutine (engine/coroutine.h): where it has
 * a picture ready (os_flow_present) it stops; `frame` returns to the host, which shows the
 * picture, and the next `frame` goes on from there.  The coroutine is the flow's, because what
 * goes with it is: the jump of os_go from inside the loop, and the loop's end when the game is
 * stopped in the middle.
 */
#ifndef OPENSCREAMER_FLOW_H
#define OPENSCREAMER_FLOW_H

#include "engine/engine.h"

/* a part of a game: a menu, a race.  It begins on the host's stack and either returns its answer
   at once -- what the program ends with if no part follows -- or says how it goes on
   (os_flow_steps, os_flow_loop) and returns 0.  It names the part that follows with os_next or
   os_go (host/port.h). */
typedef int os_part(int argc, char **argv);

/* A part's step: on by one picture.  It returns without waiting for anybody: with a picture
   handed over (show_picture) for the host to show, with none, or with the part over and its
   answer in *code. */
typedef enum { OS_STEP_OVER, OS_STEP_PICTURE, OS_STEP_ON } os_step_next;
typedef os_step_next os_step(void *state, int *code);

/* Called by a part before it returns: from now on it goes by `step`, which is given `state`
   (memory of the part's own: it goes when the part has ended). */
void     os_flow_steps(os_step *step, void *state);

/* Called by a part before it returns, as `return os_flow_loop(...)`: the rest of it is a loop
   that cannot be a step.  `loop` runs on a coroutine and stops at each picture it presents
   (os_flow_present); what it returns is the part's answer. */
int      os_flow_loop(os_part *loop, int argc, char **argv);
void     os_flow_present(void);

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

/*
 * A FLOW'S STATE (engine/state.h, docs/ENGINE_ARCHITECTURE.md 3.9).  An engine whose parts all go
 * by steps tells the flow what its state is, and answers the contract's save_size, save and
 * load with the three routines below.
 *
 *   pieces   every module's list; the first is the flow's own, OS_FLOW_PIECE
 *   inputs   what a part is begun with beside its arguments and marks: the record the engine
 *            keeps between its parts -- or, of a large record, what a part's beginning reads of
 *            it.  The whole record is among `pieces`.
 *   marks    the options that are the flow's and not the host's (OS_INTRO_DONE ...), NULL-ended
 *
 * The flow keeps what each part was begun with.  A state is loaded into the part in hand when
 * that was begun with the same; else the part in hand is stopped and the state's part is begun
 * as it was -- its files read as a start reads them -- before the lists are read.  Options that
 * are the host's are not in a state: the part is begun again under those of the moment.
 * With a loop in hand (os_flow_loop) there is no state: the size is told, save and load say no.
 */
#include "engine/state.h"

typedef struct {
    const os_state_piece *pieces;
    const os_state_piece *inputs;
    const char *const    *marks;
    uint32_t            (*edition)(void);
} os_flow_states;

void os_flow_state(os_state *io);       /* the flow's own list */
#define OS_FLOW_PIECE { "flow", os_flow_state }

void   os_flow_states_set(os_flow *flow, const os_flow_states *states);     /* after os_flow_start */
size_t os_flow_save_size(os_flow *flow);
int    os_flow_save(os_flow *flow, void *block, size_t size);
/* 0: refused (os_state_refused says why) and nothing was touched -- or, said by a notice of its
   own, the state's part could not be begun again from the files as they are now */
int    os_flow_load(os_flow *flow, const void *block, size_t size);
/* 1 while a state's part is being begun again: a begin does not write the game's files then */
int    os_flow_loading(void);
/* A part that is made ready by something it finds in a file of the player's (which car a time
   attack's ghost is) puts that into the engine's kept record and says so here: the record as it
   then stands is what the part was begun with.  A state's part that is begun again
   (os_flow_loading) takes it from the record, not from the file as it is by then. */
void   os_flow_found(void);

/* how much stack the loops have used at most, in bytes */
size_t   os_flow_stack_used(const os_flow *flow);

#endif
