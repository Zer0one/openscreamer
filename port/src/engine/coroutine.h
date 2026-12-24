/*
 * coroutine.h - a routine that can stop in the middle and be gone on with later: it runs on a
 * stack of its own, and only when it is resumed.
 *
 * Why it is here: a game's loop that shows a picture and goes round again cannot return to a
 * host that wants one picture a call.  Run as a coroutine it stops where the picture is ready
 * and goes on from there at the next call (engine/flow.h).  It is a bridge: a loop that has
 * become a step needs none, and in the end only Screamer 2's own menu, whose routines show
 * pictures from inside, keeps one (docs/ENGINE_ARCHITECTURE.md, section 4).
 *
 * Nothing but this file knows how the stacks are changed (coroutine.c: the system's own calls,
 * nothing of another project).  No thread is made: the coroutine runs on the thread that
 * resumes it, and one of the two runs at a time.  Nothing here is a variable of the program:
 * all of a coroutine is in the block os_coroutine_new gives, which is the C library's memory
 * and stays when the program's state is put back between its parts (host/port.h).
 */
#ifndef OPENSCREAMER_COROUTINE_H
#define OPENSCREAMER_COROUTINE_H

#include <stddef.h>

typedef struct os_coroutine os_coroutine;
typedef void os_coroutine_entry(void *with);

/* A coroutine that will run entry(with) on a stack of `stack_bytes` (rounded up to whole pages;
   under it a page that must not be touched, so that a stack too small is a fault and not a
   silent overwrite).  Nothing runs yet.  NULL: no memory, or the system will not. */
os_coroutine *os_coroutine_new(os_coroutine_entry *entry, void *with, size_t stack_bytes);

/* From outside: let it run until it yields (1) or its entry has returned (0; from then on 0
   at once).  It must not be called from inside the coroutine itself. */
int  os_coroutine_resume(os_coroutine *c);

/* From inside: stop here; os_coroutine_resume returns 1 to whoever called it, and the next
   resume goes on after this call. */
void os_coroutine_yield(os_coroutine *c);

/* 1: the caller is running inside this coroutine */
int  os_coroutine_inside(const os_coroutine *c);

/* From outside: let it go, wherever it stands.  A coroutine stopped in the middle is not
   unwound -- what its routines held (memory, open files) is for the caller to give back. */
void os_coroutine_free(os_coroutine *c);

/* how much of its stack it has used at most so far, in bytes: for choosing the size */
size_t os_coroutine_stack_used(const os_coroutine *c);

#endif
