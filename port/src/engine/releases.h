/*
 * releases.h - the releases of a game: the discs it came on, told apart by their files.
 *
 * The three games were sold on more discs than one: other countries, other languages, later
 * printings with corrections.  A release here is a set of game files -- the containers of DATA
 * and GFX an engine reads -- that at least one disc holds.  Two discs with the same game files
 * are one release (the later printing of Screamer has the first one's files to the byte), and a
 * folder of files copied from a disc is that disc's release: it is the files that are known, not
 * where they were found.
 *
 * WHAT A RELEASE IS KNOWN BY is the sum the program takes over the game's files while it reads
 * them through at the start (os_content_identity, host/port.h): nothing is read twice.  Beside
 * it a row has the sums of the game's few TELLING containers alone -- those that differ between
 * two releases at all (os_release_telling) -- so that files no row knows can be set beside the
 * rows: the release with most of them the same is the nearest, and the player is told that the
 * game goes by its rules.  Nothing is guessed in silence.
 *
 * WHAT A RELEASE DECIDES: where the game keeps its files (a folder a release, named by `id`:
 * best times, leagues, ghosts and replays only hold on the files they were made with), which of
 * the original programs' ways the engine follows where two programs differ (`program`), and
 * which release Game Version's "Auto" takes (`language`).  A saved state already belongs to the
 * files it was made with (engine/state.h).
 *
 * A DISC UNDER A RELEASE (os_pressing).  Two discs with the same game files may still differ in
 * what the player gets: the music, which is no file but the disc's audio tracks.  Read from an
 * image, a disc is known by its release and by its table of tracks (os_source_toc, host/source.h:
 * the tracks' lengths; nothing of the sound is read for it), and it keeps its own name in what
 * the player is told.  Each has a `version`: what the player chooses a disc by and an archive
 * keeps its music under.  Two discs share a version only when their game files are the same and
 * their music is the same samples but for where the silence lies -- measured, never supposed.
 * What a release keeps (records, ghosts, states) is the same for all its discs.  A folder of
 * files has no tracks: it is known by its release alone.
 *
 * A NEW DISC IS A ROW.  Started on files it does not know, the program prints the row to add,
 * sums and all; the name, the language and the program are the maintainer's to fill in.
 */
#ifndef OS_ENGINE_RELEASES_H
#define OS_ENGINE_RELEASES_H

#include <stdint.h>

enum { OS_RELEASE_TELLING = 6 };        /* the most telling containers a game has */

/* Screamer 2's programs: the first one of October 1996, and that of January 1997 with its
   corrections.  0: the game has one program on all its discs. */
enum { OS_PROGRAM_ONLY = 0, OS_S2_PROGRAM_A = 1, OS_S2_PROGRAM_B = 2 };

typedef struct os_release {
    int         game;           /* OS_GAME_* (engine/content_profile.h) */
    const char *id;             /* names the folder of what it keeps: never changed once published */
    const char *name;           /* as the player reads it: "Italy", "Europe (Rerelease)" */
    const char *discs;          /* the discs with these files, by the names Redump gives them */
    const char *language;       /* "en", "it", "pl" */
    int         program;        /* OS_PROGRAM_* */
    uint64_t    content;        /* os_content_identity of its files */
    uint64_t    telling[OS_RELEASE_TELLING];    /* the sums of os_release_telling's containers, in its order */
} os_release;

/* the game's telling containers, by name ("LOCAL"), NULL at the end: at most OS_RELEASE_TELLING */
const char *const *os_release_telling(int game);

/* the row with these files, or NULL */
const os_release *os_release_of(int game, uint64_t content);

/* The row with most telling containers the same as `telling` (the first of them in the table),
   and how many those are, of how many the game has.  NULL: the game has no row. */
const os_release *os_release_nearest(int game, const uint64_t *telling, int *same, int *of);

/* the rows of a game one after another: the first with `after` NULL; NULL when there are no more */
const os_release *os_release_next(int game, const os_release *after);

typedef struct os_pressing {
    const char *release;        /* os_release.id: the row of its files */
    uint64_t    toc;            /* os_source_toc of the disc */
    const char *version;        /* what it is chosen by, and its music kept under: never changed once published */
    const char *name;           /* as the player reads it: "Europe (Sold Out Software)" */
    const char *discs;          /* the disc, by the name Redump gives it; more than one where they cannot be told
                                   apart by their tracks and need not be (the same music) */
} os_pressing;

/* the disc of this release with these tracks, or NULL */
const os_pressing *os_pressing_of(const os_release *release, uint64_t toc);

/* a release's discs one after another: the first with `after` NULL; NULL when there are no more */
const os_pressing *os_pressing_next(const os_release *release, const os_pressing *after);

#endif
