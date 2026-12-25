/*
 * sound.h - the sound device.  No SDL here.
 *
 * The device is the host's, and the host alone opens it.  It plays 44100 Hz, two channels,
 * 16 bits, and takes its frames from one routine, the source: the `sound` entry of the engine in
 * hand (engine/engine.h), which the host's start names once (host_sound_from; main.c).  No game
 * and no mixer hands the device anything.
 *
 * The mixer (common/sound.c) only says when the game in hand begins to have sound and when it
 * has none any more (host_sound_begin, host_sound_end).  This host keeps its device open between
 * the two and closed otherwise, so that the frames are counted from the same moments as when the
 * game's first sound opened the device -- the stream is the same sample for sample -- and no
 * thread asks for silence while a game loads.  A host whose device is always there (a Libretro
 * core) asks the entry every picture and has nothing to do at either.
 *
 * When to call the source is the host's matter:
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

void host_sound_from(host_sound_source *source);     /* who makes the frames; none named: no device is ever opened */
int  host_sound_begin(void);             /* the game in hand has sound from now on.  1: a device is there and has begun to ask */
void host_sound_end(void);               /* it has none any more */
void host_sound_lock(void);
void host_sound_unlock(void);
void host_sound_clock(void);             /* the fixed clock has moved (host/clock.c says so) */

#endif
