/*
 * core.h - the Libretro core: what the adapter's files share.
 *
 * THE ADAPTER IS ONE MORE HOST (docs/ENGINE_ARCHITECTURE.md): it answers host/host.h, clock.h,
 * sound.h, controls.h and thread.h as host/sdl does, and has the host's one loop, cut into the
 * calls a frontend makes (libretro.c).
 *
 * EVERYTHING OF THE ADAPTER'S THAT CHANGES IS IN ONE KEPT BLOCK.  The core is one image, and the
 * program puts the image's data back between a game's parts (os_state_restore): a plain static
 * of the adapter's would go back to what it was when the state was saved.  The block is the C
 * library's memory; the one static pointer to it is set before the state is saved, so the
 * restore writes the same value over it.
 */
#ifndef OPENSCREAMER_HOST_LIBRETRO_CORE_H
#define OPENSCREAMER_HOST_LIBRETRO_CORE_H

#include <stdint.h>

#include "libretro.h"
#include "engine/engine.h"
#include "engine/keys.h"

enum { CORE_STEP_US = 16667 };          /* a picture's time: the identity set's fixed clock */
enum { CORE_EVENTS = 128, CORE_KEYS = 512, CORE_PADS = 2, CORE_ARGS = 14, CORE_SCRIPT = 48 };
/* a controller's switches, in the port's own layout (host/sdl/controls.c) */
enum { PAD_ACCEL, PAD_BRAKE, PAD_LEFT, PAD_RIGHT, PAD_UP, PAD_DOWN, PAD_GEAR_UP, PAD_GEAR_DOWN,
       PAD_START, PAD_BACK, PAD_VIEW, PAD_MAP, PAD_OK, PAD_NO, PAD_BUTTONS };

typedef struct {
    /* the frontend */
    retro_environment_t         env;
    retro_video_refresh_t       video;
    retro_audio_sample_batch_t  audio;
    retro_input_poll_t          poll;
    retro_input_state_t         input;
    retro_log_printf_t          logger;
    char                        line[2][1000];   /* what was printed of a line not yet ended (host_message) */
    /* the program */
    int                started;         /* its one start was made in this process (os_init) */
    char               data[768], home[768];
    char              *argv[CORE_ARGS];
    char               start[256];      /* OS_CORE_START, cut into arguments */
    char               number[2];       /* the game's, as the program's -game takes it */
    const os_engine   *engine;
    os_instance       *game;
    int                over;            /* the game said it is over: the frontend was asked to close */
    int                restart_every, restart_times, restart_shown;
    /* the picture */
    uint32_t          *rgb;             /* FB_MAXW x (FB_MAXH + 40), as host/sdl has it */
    int                width, height;   /* of the picture handed over last */
    int                put;             /* one was handed over since the last one went to the frontend */
    int                told_w, told_h;  /* the size the frontend knows */
    /* time */
    uint64_t           runs;            /* calls of retro_run */
    int64_t            ahead_us;        /* the game's clock ahead of the frontend's pictures */
    uint64_t           sound_done;      /* frames of sound made */
    uint32_t           seed;            /* of what the games draw by lot (host_chance) */
    uint64_t           frames_asked, frames_skipped;
    /* events and what is held */
    os_event           queue[CORE_EVENTS];
    int                first, count;
    unsigned char      held[CORE_KEYS];
    int                f5_game;
    struct { int at, key, hold; } script[CORE_SCRIPT];   /* OS_CORE_KEYS */
    int                scripted;
    /* controllers */
    int                pad_seen[CORE_PADS];          /* something was ever pressed on it */
    unsigned char      pad[CORE_PADS][PAD_BUTTONS], pad_was[PAD_BUTTONS];
    int                pad_key[PAD_BUTTONS];         /* the key a button went down as */
    int                stick[CORE_PADS], gas[CORE_PADS], stop[CORE_PADS];   /* raw, +-32767 */
    int                stick_was[2], stick_key[2];
    int                menu, start_key, back_key, players;
    /* measures, logged when the game is unloaded */
    uint64_t           frame_ns_sum, frame_ns_max, frame_calls;
    uint64_t           slow[4];         /* calls of frame over 4, 8, 16.7 and 33 ms */
    uint64_t           resets;          /* times the adapter's plain static was found put back */
} core;

core *core_get(void);
void  core_log(enum retro_log_level level, const char *format, ...);
void  core_event(const os_event *e);                 /* one more for host_poll */
void  core_key(int down, int key, int gui);          /* a key, from the keyboard or made of a button */
void  core_pads(void);                               /* the controllers as they are now, and the keys their buttons make */

#endif
