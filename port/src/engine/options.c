/*
 * options.c - the options of a run (options.h).
 *
 * A list, the newest name first.  Nothing in it is ever moved or let go: a value that changes
 * gets new memory and the old stays, because places keep the pointers they were given (a
 * script read once, a name printed later) and the triangles' second thread asks too.  A run
 * sets a few short values a race, so what is left behind is small; it is on a list of its own,
 * for the program's end (os_options_end).
 *
 * The memory is the C library's, not the port's own that is given back between the parts.
 * The root is the host's and not made here: a small block made here and never let go is one
 * the compiler may turn into a static of this file (clang at -O2 did), and the statics are
 * put back between the parts -- every option a part set for the next was lost.
 */

#include <stdlib.h>
#include <string.h>

#include "engine/options.h"

typedef struct os_option { struct os_option *next; const char *value; char name[]; } option;

/* a value something else took the place of */
typedef struct os_option_old { struct os_option_old *next; const char *value; } old_value;

/* set before the program's state is saved: the pointer comes back between the parts, and what
   it points at is never put back */
static os_options *g_table;

void os_options_begin(os_options *kept)
{
    g_table = kept;
}

void os_options_end(void)
{
    if (!g_table) return;
    while (g_table->first) {
        option *o = g_table->first;
        g_table->first = o->next;
        free((void *)o->value);
        free(o);
    }
    while (g_table->old) {
        old_value *v = g_table->old;
        g_table->old = v->next;
        free((void *)v->value);
        free(v);
    }
    g_table = NULL;
}

static option *find(const char *name)
{
    if (!g_table || !name) return NULL;
    for (option *o = g_table->first; o; o = o->next)
        if (!strcmp(o->name, name)) return o;
    return NULL;
}

const char *os_option(const char *name)
{
    const option *o = find(name);
    return o ? o->value : NULL;
}

void os_option_set(const char *name, const char *value)
{
    if (!g_table || !name || !*name) return;
    option *o = find(name);
    if (o && ((!value && !o->value) || (value && o->value && !strcmp(value, o->value)))) return;
    char *copy = NULL;
    if (value) {
        const size_t n = strlen(value) + 1;
        copy = malloc(n);
        if (!copy) return;
        memcpy(copy, value, n);
    }
    if (!o) {
        if (!value) return;
        const size_t n = strlen(name) + 1;
        o = malloc(sizeof *o + n);
        if (!o) return;
        memcpy(o->name, name, n);
        o->value = copy;
        o->next = g_table->first;
        g_table->first = o;                  /* (whole before it is seen) */
        return;
    }
    if (o->value) {
        old_value *v = malloc(sizeof *v);
        if (v) { v->value = o->value; v->next = g_table->old; g_table->old = v; }
    }
    o->value = copy;
}
