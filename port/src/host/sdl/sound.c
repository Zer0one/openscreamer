/*
 * sound.c - the sound device (host/sound.h), by SDL.
 *
 * ON THE COMPUTER'S CLOCK the device is SDL's with a callback: its thread asks the mixer for
 * 1024 frames at a time, as it always did.
 *
 * ON THE FIXED CLOCK nothing asks by itself.  Each time the clock has moved, the frames that
 * belong to the time gone by since the device was opened -- 44100 a second, counted from the
 * clock, so none is lost or made twice -- are made on the program's thread and queued on the
 * device.  A run without a sound card (SDL's dummy driver) makes them all the same, for
 * OS_HOSTLOG.  OS_SOUND_BLOCK=<frames> makes them in whole blocks of that size instead, as a
 * device with a buffer of its own would take them (1024: the callback's).
 */

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/clock.h"
#include "host/log.h"
#include "host/port.h"
#include "host/sound.h"

static host_sound_source *g_source;           /* (named before the program's state is saved: the restore between parts keeps it) */
static int               g_open;              /* 1: the callback's device, 2: the fixed clock's */
static SDL_AudioDeviceID g_queue;             /* the fixed clock's device, 0 if none would open */
static uint64_t          g_from, g_done;      /* the fixed clock, as heard, when it opened; frames made since */
static int               g_block;

static void callback(void *user, Uint8 *stream, int len)
{
    (void)user;
    g_source((int16_t *)stream, len / 4);
    host_log_sound((const int16_t *)stream, len / 4);
}

void host_sound_from(host_sound_source *source)
{
    g_source = source;
}

int host_sound_begin(void)
{
    if (!g_source || g_open) return g_open != 0;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "sound: %s\n", SDL_GetError());
        return 0;
    }
    SDL_AudioSpec want;
    SDL_memset(&want, 0, sizeof want);
    want.freq = HOST_SOUND_RATE;
    want.samples = 1024;                    /* (the PC's 512 at 22050 before: the same time) */
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    if (host_clock_is_fixed()) {
        g_queue = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
        if (!g_queue) fprintf(stderr, "sound: %s\n", SDL_GetError());
        g_block = getenv("OS_SOUND_BLOCK") ? atoi(getenv("OS_SOUND_BLOCK")) : 0;
        g_from = host_clock_heard(); g_done = 0;
        g_open = 2;
        fprintf(stderr, "sound: driver=%s, %d Hz, stereo\n", SDL_GetCurrentAudioDriver(), want.freq);
        if (g_queue) SDL_PauseAudioDevice(g_queue, 0);
        return 1;
    }
    want.callback = callback;
    if (SDL_OpenAudio(&want, NULL) != 0) {
        fprintf(stderr, "sound: %s\n", SDL_GetError());
        return 0;
    }
    g_open = 1;
    fprintf(stderr, "sound: driver=%s, %d Hz, stereo\n", SDL_GetCurrentAudioDriver(), want.freq);
    SDL_PauseAudio(0);
    return 1;
}

void host_sound_end(void)
{
    if (g_open == 1) SDL_CloseAudio();
    if (g_open == 2 && g_queue) SDL_CloseAudioDevice(g_queue);
    g_open = 0; g_queue = 0;
}

void host_sound_lock(void)   { if (g_open == 1) SDL_LockAudio(); }
void host_sound_unlock(void) { if (g_open == 1) SDL_UnlockAudio(); }

void host_sound_clock(void)
{
    static int16_t frames[2 * 4096];
    static int busy;
    if (g_open != 2 || busy) return;
    busy = 1;
    const uint64_t due = (host_clock_heard() - g_from) * HOST_SOUND_RATE / 1000000;
    while (g_block > 0 ? due >= g_done + (uint64_t)g_block : due > g_done) {
        int n = g_block > 0 ? g_block : (int)(due - g_done > 4096 ? 4096 : due - g_done);
        if (n > 4096) n = 4096;
        g_source(frames, n);
        g_done += (uint64_t)n;
        host_log_sound(frames, n);
        /* a device plays at the real time's pace: one that has more than a second waiting gets no more */
        if (g_queue && SDL_GetQueuedAudioSize(g_queue) < HOST_SOUND_RATE * 4)
            SDL_QueueAudio(g_queue, frames, (Uint32)n * 4);
    }
    busy = 0;
}
