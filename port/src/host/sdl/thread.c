/*
 * thread.c - the second thread and its signal (host/thread.h), by SDL.
 */

#include <SDL.h>

#include "host/thread.h"

host_signal *host_signal_new(void)            { return (host_signal *)SDL_CreateSemaphore(0); }
void         host_signal_free(host_signal *s) { SDL_DestroySemaphore((SDL_sem *)s); }
void         host_signal_post(host_signal *s) { SDL_SemPost((SDL_sem *)s); }
void         host_signal_wait(host_signal *s) { SDL_SemWait((SDL_sem *)s); }

host_thread *host_thread_start(int (*run)(void *with), const char *name, void *with)
{
    return (host_thread *)SDL_CreateThread(run, name, with);
}

void host_thread_join(host_thread *t)
{
    SDL_WaitThread((SDL_Thread *)t, NULL);
}
