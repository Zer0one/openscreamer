/*
 * thread.c - the second thread and its signal (host/thread.h), by POSIX threads.
 */

#include <pthread.h>
#include <stdlib.h>

#include "host/thread.h"

struct host_signal { pthread_mutex_t lock; pthread_cond_t there; int count; };
struct host_thread { pthread_t thread; int (*run)(void *with); void *with; };

host_signal *host_signal_new(void)
{
    host_signal *s = (calloc)(1, sizeof *s);
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->there, NULL);
    return s;
}

void host_signal_free(host_signal *s)
{
    pthread_cond_destroy(&s->there);
    pthread_mutex_destroy(&s->lock);
    (free)(s);
}

void host_signal_post(host_signal *s)
{
    pthread_mutex_lock(&s->lock);
    s->count++;
    pthread_cond_signal(&s->there);
    pthread_mutex_unlock(&s->lock);
}

void host_signal_wait(host_signal *s)
{
    pthread_mutex_lock(&s->lock);
    while (!s->count) pthread_cond_wait(&s->there, &s->lock);
    s->count--;
    pthread_mutex_unlock(&s->lock);
}

static void *entry(void *with)
{
    host_thread *t = with;
    t->run(t->with);
    return NULL;
}

host_thread *host_thread_start(int (*run)(void *with), const char *name, void *with)
{
    (void)name;
    host_thread *t = (calloc)(1, sizeof *t);
    if (!t) return NULL;
    t->run = run; t->with = with;
    if (pthread_create(&t->thread, NULL, entry, t) != 0) { (free)(t); return NULL; }
    return t;
}

void host_thread_join(host_thread *t)
{
    pthread_join(t->thread, NULL);
    (free)(t);
}
