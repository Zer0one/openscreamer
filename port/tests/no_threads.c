/* A host without threads (host/thread.h), for the checks that draw: everything on the caller's own. */
#include "host/thread.h"
#include <stddef.h>
host_signal *host_signal_new(void) { return NULL; }
void host_signal_free(host_signal *s) { (void)s; }
void host_signal_post(host_signal *s) { (void)s; }
void host_signal_wait(host_signal *s) { (void)s; }
host_thread *host_thread_start(int (*run)(void *with), const char *name, void *with) { (void)run; (void)name; (void)with; return NULL; }
void host_thread_join(host_thread *t) { (void)t; }
