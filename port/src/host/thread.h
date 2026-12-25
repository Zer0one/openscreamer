/*
 * thread.h - a second thread, and the signal it sleeps on.  No SDL here.
 *
 * One part of the program has a thread beside the program's own: the filling of triangles
 * (common/raster.c).  The thread and what it waits on are the host's; the numbers the two
 * threads share are the language's own (<stdatomic.h>) and need no host.
 *
 * A host that has no threads answers host_thread_start with NULL: the filling is then done by
 * the program's thread alone.
 */
#ifndef OPENSCREAMER_HOST_THREAD_H
#define OPENSCREAMER_HOST_THREAD_H

typedef struct host_thread host_thread;
typedef struct host_signal host_signal;

/* a signal counts: every post lets one wait through, at once if it came first */
host_signal *host_signal_new(void);
void         host_signal_free(host_signal *s);
void         host_signal_post(host_signal *s);
void         host_signal_wait(host_signal *s);

/* `run` on a thread of its own from now on; NULL: there is none to be had */
host_thread *host_thread_start(int (*run)(void *with), const char *name, void *with);
/* until `run` has returned; the thread is gone after it */
void         host_thread_join(host_thread *t);

#endif
