/*
 * sound.h - the sound device, as the mixer asks for it (common/sound.c).  No SDL here.
 *
 * The device plays 44100 Hz, two channels, 16 bits.  The mixer hands the host one routine, the
 * source, that makes the next `count` frames whenever it is called; when to call it is the
 * host's matter:
 *
 *   on the computer's clock   the device asks, on its own thread, for as much as it is about to
 *                             play -- so a song goes on while the program is busy loading.
 *                             What the program changes in the mixer it changes between
 *                             host_sound_lock and host_sound_unlock.
 *   on the fixed clock        the host asks on the program's own thread each time the clock has
 *                             moved, for exactly the frames that belong to the time gone by: a
 *                             picture's sound with that picture.  Nothing to lock.
 *
 * A host that is called once a picture (a Libretro core) does the second by itself: it keeps
 * the source and calls it from its own turn.
 */
#ifndef OPENSCREAMER_HOST_SOUND_H
#define OPENSCREAMER_HOST_SOUND_H

#include <stdint.h>

enum { HOST_SOUND_RATE = 44100 };

typedef void host_sound_source(int16_t *frames, int count);

int  host_sound_open(host_sound_source *source);     /* 1: a device is there and has begun to ask */
void host_sound_close(void);
void host_sound_lock(void);
void host_sound_unlock(void);
void host_sound_clock(void);             /* the fixed clock has moved (host/clock.c says so) */

#endif
