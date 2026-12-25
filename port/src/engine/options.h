/*
 * options.h - the options of a run: a table of names and values.
 *
 * Every switch the program knows (OS_LAPS, OS_RES, OS_NOSOUND, the tests' own ...) is asked
 * for here, and what one part of the program tells the next -- the track, the car, the level
 * a menu chose for its race -- is set here.  The table is the program's own: it is filled by
 * the host at the start (the standalone: from the environment variables that begin with OS_
 * or OPENSCREAMER_, and from the command line), and nothing set in it reaches the process
 * around the program.  A host with options of its own (a Libretro core's) fills it from those.
 *
 * It outlives the parts of the program: its root is memory the host keeps (os_options), and
 * a value, once given out, stays where it is as long as the program runs, so a place may keep
 * the pointer.
 *
 * The code still writes getenv / setenv / unsetenv: host/port.h turns them into these.
 */
#ifndef OPENSCREAMER_OPTIONS_H
#define OPENSCREAMER_OPTIONS_H

typedef struct os_options { struct os_option *first; struct os_option_old *old; } os_options;

void        os_options_begin(os_options *kept);         /* once, before the first asking: an empty root, kept by the host */
void        os_options_end(void);                       /* the table is given back, and every value it ever had */
const char *os_option(const char *name);                /* NULL: not given */
void        os_option_set(const char *name, const char *value);    /* NULL: taken away */

#endif
