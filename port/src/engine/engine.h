/*
 * engine.h - the contract: what a host asks of a game, the same for Screamer, Screamer 2 and
 * Screamer Rally (docs/ENGINE_ARCHITECTURE.md, 3.2).
 *
 * A host -- the program with a window (main.c over host/sdl), later a Libretro core -- knows a
 * game by one table of entries, os_engine, and by nothing else of the game's folder:
 *
 *   start    a game from where the host says, with the options as they stand
 *   frame    the game goes on by one picture, and says how it goes on from there
 *   sound    the next frames of what the game plays
 *   save, load   the game as it stands, as a block (later: stage A6)
 *   stop     everything let go; another start may follow, of this game or of another
 *
 * A game asks the host in turn, and only through host/ and engine/: the picture is handed over
 * with host_picture_put (host/host.h), keys and controls are asked for (host_poll,
 * controls_read), the options are the table of engine/options.h, the files those of
 * host/port.h.  These are services and not arguments of the entries, for the reasons the
 * document gives; a host that is called once a picture has them ready before it calls frame.
 *
 * STEPS, SINCE STAGE A5.  A game's menu and its race go on by one picture a call of `frame`
 * (engine/flow.h); one part, Screamer 2's own menu, is a loop that `frame` goes on with up to
 * its next picture.  The steps still read the clock themselves and draw every time: what the
 * comments below say of the clock and of a frame without a picture holds from the first host
 * that tells them (the Libretro core).
 *
 * Nothing here names SDL, a window or a file.
 */
#ifndef OPENSCREAMER_ENGINE_H
#define OPENSCREAMER_ENGINE_H

#include <stddef.h>
#include <stdint.h>

/* a game that was started: what is in it is its engine's own matter */
typedef struct os_instance os_instance;

/* ---- start ---- */

/*
 * Where to begin, written as the program's own arguments are (argv[0] the program's name):
 *   nothing more              the game's first screen: its intro or its menu
 *   build/dec/MAPn n ...      a race on track n, as the checks and the kept replays start one
 * The strings must stay as they are until the game is stopped.
 *
 * Not here, because a game asks for them while it runs and not once: which form of the game
 * (256 or 65K colours, software or 3Dfx: os_highcolor, os_renderer of host/port.h; low or high
 * resolution: the option OS_RES and the settings file) and every other option (engine/options.h).
 */
typedef struct {
    int    argc;
    char **argv;
} os_start;

/* ---- frame ---- */

typedef struct {
    /* The time gone by since the frame before, in microseconds: the unit of the one clock
       (host/clock.h).  A step runs as many of the game's own fixed steps as fit in it --
       Screamer's fiftieths, Rally's hundredths, Screamer 2's race frame.  0 at the first frame. */
    uint32_t elapsed_us;
    /* 0: go on without drawing (a host that runs ahead of what it shows).  A step that cannot
       leave the drawing out draws all the same and says so in os_frame_out.picture. */
    int      draw;
} os_frame_in;

/* where the game is: what a host may want to know before it offers something (a state to
   save, its own menu).  An engine that cannot tell says OS_PLACE_UNKNOWN. */
typedef enum {
    OS_PLACE_UNKNOWN, OS_PLACE_MENU, OS_PLACE_LOADING, OS_PLACE_RACE, OS_PLACE_PAUSE, OS_PLACE_REPLAY, OS_PLACE_RESULTS
} os_place;

/* how it goes on after this frame */
typedef enum {
    OS_FRAME_ON,                /* call frame again */
    OS_FRAME_END,               /* the game is over: stop it, and the program ends with `code` */
    OS_FRAME_GAME               /* another engine's turn: stop this one and start the engine of `game` */
} os_frame_next;

/*
 * CONTENT: the files a game needs, as data -- lists of container names, each ended by NULL
 * (NULL: an empty list).  A host looks for them where it keeps the game (host/port.c: every
 * container under its name with ".DAT" in the game's DATA, GFX and ANIMS folders, or as a
 * folder of files already unpacked) and can so tell which forms of a game are there without
 * starting anything.
 */
typedef struct os_content {
    const char *const *data;    /* in DATA; every file in them must unpack whole */
    const char *const *gfx;     /* in GFX; the same */
    const char *const *there;   /* in GFX; only looked for, not read through */
    const char *const *anims;   /* in ANIMS; only looked for */
    const char *const *high;    /* in GFX; the high-resolution picture's: without them the game runs in low resolution */
    /* 1: the 65K-colour form needs, beside every name of the four lists after `data` that ends
       in 1, the container whose name ends in 2 instead */
    int second_set;
} os_content;

/* The launcher -- the pages that choose the game where more than one is there -- is an engine
   like a game's and has a number beside theirs (OS_GAME_* of engine/content_profile.h, 1 to 3). */
enum { OS_ENGINE_LAUNCHER = 0 };

typedef struct {
    int           picture;      /* 1: a picture was handed over (host_picture_put) and waits to be shown */
    os_place      place;
    os_frame_next next;
    int           game;         /* OS_FRAME_GAME: which, OS_GAME_* of engine/content_profile.h or OS_ENGINE_LAUNCHER */
    int           code;         /* OS_FRAME_END: 0 or what went wrong, as a program ends */
} os_frame_out;

/* ---- the entries ---- */

typedef struct os_engine {
    int         game;           /* OS_GAME_*, or OS_ENGINE_LAUNCHER */
    const char *name;

    /* The game's files.  NULL: none of its own (the launcher, which borrows Screamer's). */
    const os_content *content;

    /* NULL: it could not be started (what is missing was printed). */
    os_instance *(*start)(const os_start *how);

    /* One picture's worth of the game.  `out` is filled every time. */
    void (*frame)(os_instance *game, const os_frame_in *in, os_frame_out *out);

    /* The next `count` frames of sound, 44100 Hz, two channels: left, right, left ... (host/sound.h).
       A host that is called once a picture asks after `frame` for that picture's time.  A device
       that plays by itself may ask from its own thread while `frame` runs: the mixer keeps its
       own order with host_sound_lock.  Before a game has opened its sound: silence. */
    void (*sound)(os_instance *game, int16_t *frames, int count);

    /* The game as it stands, in a block of the engine's own layout, and back.  save_size 0:
       there is nothing to take here (Screamer 2's own menu, a picture half shown).  load
       refuses (0) a block of another version, edition or game.  NULL: not written yet (A6). */
    size_t (*save_size)(os_instance *game);
    int    (*save)(os_instance *game, void *block, size_t size);
    int    (*load)(os_instance *game, const void *block, size_t size);

    /* Everything let go, wherever the game stands: its sound, its pictures on a graphics card,
       its memory.  After it `game` is gone, and a start may follow. */
    void (*stop)(os_instance *game);
} os_engine;

#endif
