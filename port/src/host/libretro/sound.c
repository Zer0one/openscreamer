/*
 * sound.c - the sound device (host/sound.h).  The frontend's is always there: the adapter
 * asks the engine in hand for one picture's frames at every retro_run (libretro.c), on the
 * program's own thread.  Nothing to open, to close or to lock.
 */

#include "host/sound.h"

void host_sound_from(host_sound_source *source) { (void)source; }
int  host_sound_begin(void)  { return 1; }
void host_sound_end(void)    { }
void host_sound_lock(void)   { }
void host_sound_unlock(void) { }
void host_sound_clock(void)  { }
