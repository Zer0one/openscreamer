/*
 * log.h - what a run showed and played, a line each, so that two runs can be laid side by side:
 * OS_HOSTLOG=<file>.  The lines are those of the reference set's recorder (tools/identity/
 * recorder.c), which stands outside the program; this one is the host's own and needs no SDL.
 *
 *   picture <number> <clock, ms> <width>x<height> <hash of the picture as handed over>
 *   sound <number> <clock, ms> <hash>      each 11264 frames (a quarter of a second at 44100)
 *
 * A core loaded twice into one process (a frontend's run-ahead on a second instance) writes two
 * logs: the second one <file>.2.
 */
#ifndef OPENSCREAMER_HOST_LOG_H
#define OPENSCREAMER_HOST_LOG_H

#include <stdint.h>

void host_log_open(const char *path);    /* before the program's first part */
void host_log_close(void);               /* the program's end */
void host_log_picture(const uint32_t *pixels, int width, int height);   /* handed over ... */
void host_log_shown(void);                                             /* ... and shown */
void host_log_sound(const int16_t *frames, int count);                 /* stereo, as the device gets them */

#endif
