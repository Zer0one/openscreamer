/*
 * What every source file of the port shares: where files are, memory that is
 * given back between the menu and a race, and starting the next part of the
 * program without starting the program again.
 */
#ifndef OS_PORT_H
#define OS_PORT_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "engine/content_profile.h"
#include "engine/options.h"
#include "host/message.h"

/*
 * PATHS.  The code names its files as it always has -- "build/dec/..." for
 * the game's extracted data, "openscreamer.*" and "REPLAYS/..." for what the
 * port writes -- and os_path() turns those into real places:
 *   the DATA directory   -data DIR, or $OPENSCREAMER_DATA, or the first of
 *                        ./screamer, <program's directory>/screamer,
 *                        <program's directory>/../../screamer, ./build/dec,
 *                        <program's directory>/data,
 *                        <program's directory>/../../build/dec, ./data.
 *                        It is either a copy of the GAME (its DATA and GFX
 *                        folders: the containers are read as they are) or a
 *                        directory of files unpacked by tools/extract.sh.
 *   the HOME directory   -home DIR, or $OPENSCREAMER_HOME, or the current
 *                        directory when it already holds the port's files,
 *                        or ~/.config/openscreamer (macOS: Application Support; legacy kept)
 * Anything else is left as it is.
 */
const char *os_path(const char *path);
FILE *os_fopen(const char *path, const char *mode);
FILE *os_visibility_table_open(void);
FILE *os_replay_open(const char *name); /* original media, read only */
FILE *os_game_config_open(int game, const char *name);  /* the same of a game that was found, whichever is played */
FILE *os_game_file_open(const char *name);      /* a file beside the game's folders, or NULL */
FILE *os_config_open(const char *name);  /* a file of the game's CONFIG folder, or NULL */
int   os_exists(const char *path);      /* can it be read?  (also inside the game's containers) */
const char *os_data_dir(void);
int os_data_zipped(const char *path, unsigned char **bytes, long *size);     /* a file of a data directory that is a zip */
const char *os_home_dir(void);

/* memory that os_state_restore() frees: everything the port allocates */
void *os_malloc(size_t n);
void *os_calloc(size_t n, size_t each);
void *os_realloc(void *p, size_t n);
void  os_free(void *p);
/* memory that outlives the parts -- for what an os_slot keeps; freed by os_keep_free, or all of it by os_end */
void *os_keep_calloc(size_t n, size_t each);
void  os_keep_free(void *p);

/*
 * ONE PROGRAM, SEVERAL PARTS.  The menu, a race and the intro each expect to
 * start with everything as the program first finds it.  They used to get
 * that by the program starting itself again; now the program remembers its
 * own untouched state once (os_state_save) and puts it back between parts
 * (os_state_restore), keeping its window, its arguments and its directories.
 */
/* THE START: the options, the arguments (-d, -data, -home ...; the rest are the part's own), the
   directories, the check of the game's files.  What cannot be is told (host_error) and answered,
   and then nothing of the start is left: the caller ends, or tries again. */
enum { OS_INIT_FAILED, OS_INIT_READY, OS_INIT_ANSWERED };        /* the last: --help or --version was all that was asked */
int  os_init(int argc, char **argv);
/* THE END of what os_init began: everything this file holds is given back, and what was kept with
   os_keep_calloc.  The program's state must be as it was saved (os_state_restore); then os_init
   may follow, in the same process, as if for the first time. */
void os_end(void);
struct os_content;
/* a game's files, as its engine lists them (engine/engine.h); told before os_init, which checks
   those of the game it begins with.  A game nobody spoke for is not checked */
void os_content_tell(int game, const struct os_content *files);
/* WHAT A FOLDER HOLDS, asked without starting anything (after os_content_tell): which game, by
   its files and not by the folder's name, and which of its forms can be played.  With `whole`
   every container is read through as the start does; without it the files are only looked for.
   The lists are a line a file, as the player is told them ("\n  DATA/GEN.DAT  missing"). */
typedef struct os_found {
    int  game;                  /* OS_GAME_*; 0: none of the three */
    int  packed;                /* it is the game itself, with its DATA and GFX folders (0: files unpacked) */
    int  bad;                   /* so many files of the game cannot be used: it cannot be played */
    int  high;                  /* the high-resolution files are there */
    int  colors65, high65;      /* the 65K-colour form is whole (Screamer 2, Rally), and its high resolution */
    char list[2400], list65[1200];      /* what cannot be used, and what the 65K-colour form lacks */
} os_found;
int  os_look(const char *dir, int whole, os_found *found);     /* the game, as in `found` */
/* ... of an archive (host/source.h), its version `version`; NULL, or a version it has not: its first */
int  os_look_at(const char *dir, const char *version, int whole, os_found *found);
#ifdef _WIN32
int  os_console(void);                  /* what is printed can be read: a terminal, a file or a pipe */
#endif
int  os_dev(void);                      /* -d: the developer's keys are on */
/* Which copy of the game is in hand: a sum over the containers every form of it has, DATA's and
   GFX's, as they were read through at the start.  0: files unpacked for the tools, not summed.
   A kept state (engine/state.h) is only loaded into the copy it was made with. */
void os_writes_held(int on);     /* (a saved state is being loaded: os_fopen refuses to write) */
uint64_t os_content_identity(void);
/* Which release of the game the files are (engine/releases.h): its row, with `known` 1; or with
   `known` 0 the nearest row, by whose rules the game goes (NULL: the game has no row, or the
   files are unpacked ones).  And the folder of what the release keeps -- best times, leagues,
   ghosts, replays: os_path sends the games' own files there; the home directory itself (os_home_dir)
   has what is every release's, the port's settings and the music folders. */
/* The game is read from an image of its disc, or from an archive, and has audio tracks
   (host/source.h): the image's or the archive's path and the numbers of the first and the last of them; else NULL. */
const char *os_music_disc(int *first, int *last);
/* Where that is an archive: the version of it in hand, which the music's own reader takes too
   (os_source_version_take); NULL: an image. */
const char *os_music_version(void);
/* The drive, as far as the music goes: another disc may lie in it (host/music_disc.h).  Kept over the
   games' parts; NULL before the program's start.  os_music_own: the disc the game was loaded with. */
struct os_drive;
struct os_drive *os_drive_now(void);
const char *os_music_own(int *first, int *last);
int  os_content_image(void);            /* the game is read from an image of its disc: not from a folder nor an archive */
struct os_release;
const struct os_release *os_release_now(int *known);
/* the disc the game is read from, when it is an image whose tracks a row knows; else NULL */
const struct os_pressing *os_pressing_now(void);
const char *os_release_dir(void);
int  os_game(void);                     /* OS_GAME_* content identity, separate from launcher variant */
int os_highcolor(void);
int os_renderer(void);
int os_backend(void);
void os_select_backend(int backend);
void os_configure_backend(int backend);
void os_select_renderer(int renderer, int highcolor);
const char *os_graphics_path(const char *path, char *out, size_t cap);
int  os_both_games(void);               /* there is a choice for the launcher: more games than one were found, or more
                                           versions than one of a game, and -game was not given */
int os_game_available(int game);
int  os_select_game_fit(int g);         /* the same; 3Dfx or 65K colours this version has no files for give way, and the player is told */
int  os_select_game(int g);             /* both found: from now on game g (its folders, its check); 0: its files cannot be used (the player was told) */
/* THE VERSIONS OF A GAME, FOUND: the one way a game's versions are looked for, by the launcher
   and by a frontend alike.  A place is a folder of the game's files (one version) or an archive
   of its versions, zipped or unpacked into a folder (as many as it holds); a version that is in
   two places counts once, the first's.  None of this needs the program started. */
typedef struct os_version_found {
    char path[800];             /* the place */
    char version[48];           /* of an archive: the version to take of it; "" for a folder of files */
    char id[48];                /* the version it is known by, for telling two alike; "": not one known version */
    char name[112];             /* as the player reads it: "Italy", "Unknown version", "Italy, disc image" */
    int  named, image;          /* (name and id are known; a disc image the player opened) */
} os_version_found;
/* The places of a game in the folder `dir`, in the one order they are read in: the folder by its
   short name ("screamer2"), the folder by its name ("Screamer 2"), the archive by its name
   ("Screamer 2.gamepak"), a zip by it ("Screamer 2.zip"); "" for one that is not there. */
enum { OS_GAME_PLACES = 4 };
void os_game_places(int game, const char *dir, char out[OS_GAME_PLACES][800]);
int  os_same_place(const char *a, const char *b);      /* two names of one file or folder */
/* The versions of `game` in the place `path`, added to the `*n` of `list` (room for `room`), which stands in the
   table's order after it (os_version_rank): its first is the default.  0: it is no place of that game. */
int  os_versions_from(int game, const char *path, os_version_found *list, int *n, int room);
/* a folder of files read through, to know its name and id (done by os_versions_from when it has to be) */
void os_version_known(int game, os_version_found *found);

/* THE VERSIONS OF A GAME THAT WERE FOUND, for the launcher's choice: those of the game's folder
   and of the archive of its versions that lies where the folder is looked for -- a folder of the
   game's files is one version, an archive as many as it holds, zipped or unpacked, and a version
   found twice counts once -- and a disc image the player opened.  How many; what one is called
   ("Italy", "Unknown version", "Italy, disc image"); which is chosen, and the choosing --
   os_select_game then begins that one; what a settings file keeps one by. */
int  os_game_versions(int game);
const char *os_game_version_name(int game, int i);
const char *os_game_version_key(int game, int i);
int  os_game_version(int game);
void os_game_version_choose(int game, int i);
/* a disc image the player opened: the game on it (OS_GAME_*), from now on the version of it that
   is chosen; 0: it cannot be read or holds none of the three games (`why` says which) */
int  os_game_image(const char *path, char *why, size_t why_size);
const char *os_startup_argument(void);
int  os_argc(void);
char **os_argv(void);
int  os_state_save(void);               /* 0: no memory for it (the player was told) */
void os_state_restore(void);
void os_image_changes(void);             /* a check: marks what changed in the sections since the picture before */
void os_image_changes_write(const char *file);
void os_image_fill(const char *file);       /* a check: the places a file names, filled with a pattern */
void os_image_dump(const char *file);   /* a check: everything the program can write, into a file (tools/state_image.py) */
void os_next(int argc, const char *a1, const char *a2);   /* arguments of the part to run next */
int  os_has_next(void);
void os_return_to_launcher(void);        /* schedule the chooser when leaving a game launched from it (engine/flow.c) */
void os_next_done(void);                 /* the next part's arguments have been taken */
int  os_once(int id);                   /* 1 the first time it is asked about `id`, 0 after */
void *os_slot(int id);                  /* a pointer that outlives the parts (window, renderer, texture), ids 0..31; what it points at must too (os_keep_calloc) */
void os_slot_set(int id, void *p);
void *os_slot_kept(int id, size_t bytes);    /* the slot's record, made of zeros at its first use; NULL when there is no memory */


/*
 * THE OPTIONS.  The code asks for its switches with getenv and sets what one part tells the
 * next with setenv, as it always has; here those become the program's own table of options
 * (engine/options.h), filled once from the environment at the start (os_init).  Nothing the
 * program sets reaches the process around it, and what is not an option of the program (HOME,
 * SDL's own variables) is not in the table.  A part of the program linked into a check that
 * never starts it (no os_init) has no table: there the three are the environment's, as before.
 *
 * The table is asked a thousand times a picture (every OS_... switch, where it is used).  An
 * answer is remembered per place that asks -- by the address of the name it asks with, so
 * only for names written into the program -- until something is set or unset.
 */
const char *os_getenv(const char *name);
const char *os_option_now(const char *name);           /* (a name not written into the program) */
int  os_setenv(const char *name, const char *value, int overwrite);
int  os_unsetenv(const char *name);

#if defined(_WIN32) && !defined(OS_PORT_IMPL)
/* WINDOWS: its mkdir has no second argument */
#include <direct.h>
#undef mkdir
#define mkdir(path, mode) _mkdir(path)
#endif

#ifndef OS_PORT_IMPL
#define getenv(n)        ((char *)(__builtin_constant_p(n) ? os_getenv(n) : os_option_now(n)))
#define setenv(n, v, o)  os_setenv(n, v, o)
#define unsetenv(n)      os_unsetenv(n)
#define fopen(p, m)    os_fopen(p, m)
#define malloc(n)      os_malloc(n)
#define calloc(n, e)   os_calloc(n, e)
#define realloc(p, n)  os_realloc(p, n)
#define free(p)        os_free(p)
#endif

#endif
