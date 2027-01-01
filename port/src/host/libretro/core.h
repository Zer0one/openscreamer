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
 *
 * ITS FILES: libretro.c the API and the loop, content.c what was loaded (the one place that
 * decides it), options.c the Core Options, window.c the picture, the events and the messages,
 * disc.c the frontend's Disc Control, gl.c its OpenGL context, vk.c its Vulkan device, controls.c the RetroPads, link.c the
 * network session, clock.c sound.c thread.c the rest of the host.
 */
#ifndef OPENSCREAMER_HOST_LIBRETRO_CORE_H
#define OPENSCREAMER_HOST_LIBRETRO_CORE_H

#include <stdint.h>

#include "libretro.h"
#include "engine/keys.h"
#include "host/input.h"
#include "host/link.h"

/* A picture's time, on the game's clock: fifty a second.  It is the most the originals show -- each waits for ticks of its
   clock of 1/100 s before a picture, two in Screamer and Screamer 2 -- and the one rate at which the three
   go as on a machine of their day: a step of Screamer's race a picture, Rally's step at 1.1 times the
   clock (at sixty a second it was 1.2).  Decided on 25 December 2026.  With Frame Rate at 60 the
   frontend asks for sixty such pictures in a second: the same steps, sooner; but Screamer Rally's is a
   sixtieth of a second on the game's clock, as at 30 it is a thirtieth in all three (picture_us). */
enum { CORE_STEP_US = 20000 };
enum { CORE_EVENTS = 128, CORE_KEYS = 512, CORE_PADS = 2, CORE_ARGS = 24 };

/* the Core Options, as numbers (options.c) */
typedef struct {
    int high;               /* 640 x 400 */
    int colors65;           /* 65K colours (Screamer 2, Screamer Rally) */
    int glide;              /* their 3Dfx programs' picture: 640 x 480, 65K colours ... */
    int backend;            /* ... and what draws it: OS_BACKEND_OPENGL, _VULKAN, _CPU (common/glide/gpu_backend.h) */
    int mirror, updown;     /* the picture's two turns in a race */
    int view;               /* the view a race starts in: 0 the one used last, 1 to 4 those of F1 to F4 */
    int steer[2];           /* Screamer Rally's steering sensitivity, each player's: 0, 8, 12 (host/settings.h, rally_steering) */
    int rumble;             /* the controllers' motors are told */
    int rate;               /* Frame Rate: HOST_RATE, _FAST, _SLOW (host/clock.h) */
    int music_card;            /* the chip of its FM music: MUSIC_CARD_ (host/settings.h) */
    int music_from;         /* Screamer's music: MUSIC_FROM_ (host/settings.h) */
    int physics[3];         /* the steps a second of Screamer's races, Screamer 2's and Screamer Rally's (host/settings.h, screamer_physics) */
    int detail;             /* DETAIL_ of the three games (common/detail.h) */
    int car_fix;            /* Screamer 2 and Rally: a damaged car is not thrown off the track (host/settings.h) */
    int network_fixes;      /* the faults of the originals' network game are corrected (host/settings.h) */
    int logo;               /* the 3dfx logo as a game starts, where its file is there (host/settings.h, logo_3dfx) */
    int mix_cd, mix_fx, mix_fm;     /* the mixer, percent (host/settings.h, mixer_apply) */
} core_choice;

/* the frontend's network session (link.c), and what came for the game that has the line */
enum { CORE_PACKETS = 64 };
typedef struct { unsigned from; size_t size; unsigned char bytes[LINK_PACKET]; } core_packet;
typedef struct {
    retro_netpacket_send_t          send;       /* NULL: there is no session */
    retro_netpacket_poll_receive_t  poll;
    unsigned                        me;         /* this player's number, the frontend's: 0 hosts */
    int                             open;       /* a game has the line */
    int                             strangers;  /* another game or version was heard, and it was said */
    uint64_t                        until;      /* this picture's waiting is over then, by the computer's clock */
    uint64_t                        sent, received, lost;
    int                             first, count;
    core_packet                     queue[CORE_PACKETS];
} core_link;

/* the frontend's Disc Control (disc.c): disc 0 is what the game was loaded with, the others the player's */
enum { CORE_DISCS = 16 };
typedef struct {
    int      count, index;                      /* index = count: no disc */
    char     path[CORE_DISCS][1024];            /* "": a place with no disc in it yet */
} core_discs;

typedef struct {
    /* the frontend */
    retro_environment_t         env;
    retro_video_refresh_t       video;
    retro_audio_sample_batch_t  audio;
    retro_input_poll_t          poll;
    retro_input_state_t         input;
    retro_log_printf_t          logger;
    retro_set_rumble_state_t    rumble;
    unsigned                    messages;       /* its message interface: 0 is the old one */
    struct core_gl             *gl;             /* its OpenGL context, asked for at the load (gl.c); NULL: pictures go as memory */
    struct core_vk             *vk;             /* its Vulkan device, instead (vk.c); never both */
    int                         loading;        /* retro_load_game is on its way: what can only be asked for then, can */
    int                         marked;         /* this core has told the process of its game (gl.c) */
    int                         second;         /* another copy of the core in this process has a game: CORE_FIRST_... */
    core_link                   link;           /* its network session: it outlives a game */
    core_discs                  discs;          /* its discs: they outlive a restart */
    char                       *check;          /* a check's switches, as its file had them at the load (libretro.c) */
    /* the program: from here on all is a game's, and nothing at each load */
    char               data[768], home[768];
    char               content[1024];   /* what the frontend loaded: a file's path, or nothing */
    char              *argv[CORE_ARGS];
    char               system[1100];    /* host_system_dir's answer */
    char               start[256];      /* OS_CORE_START, cut into arguments */
    char               number[2];       /* the game's, as the program's -game takes it */
    char               line[2][1000];   /* what was printed of a line not yet ended (host_message) */
    int                opening;         /* the program's start is on its way: what it cannot do is told by content.c */
    char               refused[1400];   /* ... from this, the program's own words (host_error) */
    int                on;              /* a game is in hand (host/session.h); 0 again when it is over: the frontend was asked to close */
    /* the game and its forms (content.c), the options (options.c) */
    int                game;            /* OS_GAME_ */
    char               version[48];     /* read from an archive (host/source.h): the version of it that is played; "" otherwise */
    int  declared;        /* the Version option says what was found (else: when the program has started) */
    struct { int high, colors65, high65; } has;   /* what the game's files have: 640 x 400, 65K colours, both */
    core_choice        chosen;          /* as the frontend has them now */
    int                detail_told;     /* how often the player changed Detail in the frontend (host_detail_told) */
    core_choice        running;         /* as the program was told: what the files lack and what waits for a restart is not in it */
    /* the picture */
    uint32_t          *rgb;             /* FB_MAXW x (FB_MAXH + 40), as host/sdl has it */
    int                width, height;   /* of the picture handed over last */
    int                put;             /* one was handed over since the last one went to the frontend */
    int                told_w, told_h;  /* the size the frontend knows */
    int                told_rate;       /* and the pictures a second: what it goes by, whatever was chosen since */
    int                rate_refused;    /* the number it would not change to: asked and said once */
    /* time */
    uint64_t           runs;            /* calls of retro_run */
    int64_t            ahead_us;        /* the game's clock ahead of the frontend's pictures */
    uint64_t           frames_asked, frames_skipped;
    /* events and what is held */
    os_event           queue[CORE_EVENTS];
    int                first, count;
    unsigned char      held[CORE_KEYS];
    int                f5_game;
    /* controllers, as host/input.h names what is on them */
    int                pads;                         /* so many ports count as connected (controls.c) */
    unsigned char      button[CORE_PADS][OS_PAD_LT];
    unsigned char      quiet[CORE_PADS][OS_PAD_LT];  /* its key was the keyboard's already: not made twice */
    int                axis[CORE_PADS][OS_AXES];
    int                shake[CORE_PADS][2];          /* the two motors as the game wants them */
    int                motor[CORE_PADS][2];          /* ... and as the frontend was told last */
    uint64_t           shaken;                       /* the call the game spoke of them at */
    /* measures, logged when the game is unloaded */
    uint64_t           frame_ns_sum, frame_ns_max, frame_calls;
    uint64_t           slow[4];         /* calls of frame over 4, 8, 16.7 and 33 ms */
    uint64_t           resets;          /* times the adapter's plain static was found put back */
} core;

core *core_get(void);
void  core_log(enum retro_log_level level, const char *format, ...);
/* A SHORT NOTICE ON THE FRONTEND'S SCREEN, and a line of its log: what the player must know and
   would not see -- a choice the game's files cannot give, a game that cannot be loaded. */
void  core_notice(enum retro_log_level level, const char *format, ...);

/* content.c -- WHAT WAS LOADED: `path` is the frontend's content (NULL or "": none).  1: c->game,
   c->data (the game's folder), c->home (where the program writes) and c->has are set.  0: there is
   no game to play there, and the player was told why. */
#define CORE_CONTENT_EXTENSION  "openscreamer"      /* the placeholder of a game's folder (content.c) */
#define CORE_CONTENT_EXTENSIONS "gamepak|zip|cue|chd|" CORE_CONTENT_EXTENSION      /* an archive of a game's versions, a game zipped, an image of its disc, a folder of its files */
int   core_content(core *c, const char *path);
void  core_content_refused(core *c);                 /* the program's start found the game cannot be played: why, told */

enum { CORE_FIRST_PLAIN = 1, CORE_FIRST_CONTEXT };       /* the copy that was loaded first: without the context, with it */
/* gl.c -- THE FRONTEND'S OPENGL CONTEXT.  Asked for: 1, c->gl is there, and the context follows after the load. */
#if OS_NATIVE_GLIDE
int   core_gl_ask(core *c);
void  core_gl_end(core *c);
int   core_gl_show(core *c);                          /* c->rgb copied into the frontend's buffer; 0: no context just now */
int   core_gl_failed(core *c);                        /* the context came and is of no use: given back to the frontend, c->gl is gone */
void  core_context_back(core *c);                     /* the frontend told that no context is wanted any more: pictures go as memory */
void  core_mark(core *c, int loaded);                 /* the process told that this core has a game, and whether the context; or no more */
int   core_first(void);                               /* ... and what another copy of the core told: 0, or CORE_FIRST_... */
#else
static inline void core_mark(core *c, int loaded) { (void)c; (void)loaded; }
static inline int  core_first(void) { return 0; }
static inline int  core_gl_ask(core *c)  { (void)c; return 0; }
static inline void core_gl_end(core *c)  { (void)c; }
static inline int  core_gl_show(core *c) { (void)c; return 0; }
static inline int  core_gl_failed(core *c) { (void)c; return 0; }
#endif
/* vk.c -- THE FRONTEND'S VULKAN DEVICE, by the same four calls */
#if OS_GPU_VULKAN
int   core_vk_ask(core *c);
void  core_vk_end(core *c);
int   core_vk_show(core *c);
int   core_vk_failed(core *c);
#else
static inline int  core_vk_ask(core *c)  { (void)c; return 0; }
static inline void core_vk_end(core *c)  { (void)c; }
static inline int  core_vk_show(core *c) { (void)c; return 0; }
static inline int  core_vk_failed(core *c) { (void)c; return 0; }
#endif

/* options.c */
void  core_options_declare(retro_environment_t env);  /* the frontend is told the Core Options */
void  core_options_read(core *c);                     /* c->chosen, from the frontend */
/* Version, of `game`: the version chosen, as the table of releases names it ("s2-italy"); NULL: the frontend has none */
const char *core_options_version(core *c, int game);
/* the game's Version option declared for what was found: `found` versions by `ids` and `names`; `kept`: the choice
   the frontend has, which stays where one version was found.  found 0: nothing yet */
void core_options_versions(retro_environment_t env, int game, const char *const *ids, const char *const *names, int found, const char *kept);
void core_content_started(core *c);         /* the program started: the version of a folder, zipped or not, or of a disc image, to the options */
int   core_options_changed(core *c);                  /* the frontend says one was changed */
int  core_detail_told(core *c);              /* the frontend takes an option's value from the core */
void core_detail_tell(core *c, int level);
/* `want` as the game in hand can have it: what its files lack is taken out, and said in a notice */
void  core_options_fit(core *c, core_choice *want);

/* disc.c -- THE DISCS THE PLAYER PUTS IN (host/music_disc.h) */
void  core_disc_declare(retro_environment_t env);
void  core_disc_begin(core *c, int again);        /* a game was started; again: by a restart, which leaves the disc in the drive */

/* link.c -- THE OTHER PLAYERS' MACHINES (host/link.h) */
void  core_link_declare(retro_environment_t env);     /* the frontend is told that the core talks over its network */
void  core_link_picture(core *c, uint64_t us);        /* a call begins: how long its picture lasts */

void  core_event(const os_event *e);                 /* one more for host_poll */
void  core_key(int down, int key, int gui);          /* a key of the keyboard */
void  core_made_key(int down, int key);              /* one made of a controller's button: it happens, and is not held */
void  core_pads(void);                               /* the controllers as they are now, and the keys their buttons make */
void  core_pads_tell(core *c);                       /* the frontend is told what each button does in the game in hand */
void  core_rumble(void);                             /* the motors as the game wants them and the option lets them */
void  core_rumble_off(void);

#endif
