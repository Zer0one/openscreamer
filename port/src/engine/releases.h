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
 * best times, leagues, ghosts and replays only hold on the files they were made with) and which of
 * the original programs' ways the engine follows where two programs differ (`program`).  A
 * saved state already belongs to the files it was made with (engine/state.h).  THE TABLE'S ORDER
 * is the order versions are listed in, and the first one there is the default: English first.
 *
 * A DISC UNDER A RELEASE (os_pressing).  Two discs with the same game files may still differ in
 * what the player gets: the music, which is no file but the disc's audio tracks.  Read from an
 * image, a disc is known by its release and by its table of tracks (os_source_toc, host/source.h:
 * the tracks' lengths; nothing of the sound is read for it), and it keeps its own name in what
 * the player is told.  Two discs whose tracks have the same lengths are told apart by one file
 * of the disc that differs between them (`file`: a program of the original game's, which the
 * port does not run but an image holds).  Each disc has a `version`: what the player chooses a
 * disc by, an archive keeps its music under, and the folder of what it keeps is named by.  Two
 * discs share a version only when their game files are the same and their music is the same
 * samples but for where the silence lies -- measured, never supposed -- and then they have one
 * name.  A folder of files has no tracks: it is known by its release alone, and where the release
 * has more versions than one it is called as the first of them.
 *
 * A NAME is the country, and in brackets the year and month of the game's newest file on the disc
 * (its directory's date), the revision where one is known, and the publisher where nothing else
 * tells two versions apart.  No program, text or credit of the three games has a version number.
 * The discs' own names (`discs`) are Redump's.
 *
 * A NEW DISC IS A ROW.  Started on files it does not know, the program prints the row to add,
 * sums and all; the name, the language and the program are the maintainer's to fill in.
 */
#ifndef OS_ENGINE_RELEASES_H
#define OS_ENGINE_RELEASES_H

#include <stddef.h>
#include <stdint.h>

enum { OS_RELEASE_TELLING = 6 };        /* the most telling containers a game has */

/* Screamer 2's programs: the first one of October 1996, and that of January 1997 with its
   corrections.  0: the game has one program on all its discs. */
enum { OS_PROGRAM_ONLY = 0, OS_S2_PROGRAM_A = 1, OS_S2_PROGRAM_B = 2 };

typedef struct os_release {
    int         game;           /* OS_GAME_* (engine/content_profile.h) */
    const char *id;             /* names the folder of what it keeps: never changed once published */
    const char *name;           /* as the player reads it: "Italy (1995-11)"; the first of its versions' */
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
    const char *name;           /* as the player reads it, its version's: "Europe (1997-01, Sold Out Software)" */
    const char *discs;          /* the disc, by the name Redump gives it */
    const char *file;           /* NULL, or the file of the disc that tells it from another with the same tracks */
    uint64_t    file_sum;       /* os_content_sum of that file, begun with its length */
    uint32_t    own_tracks;     /* OS_TRACK(n) for each audio track an archive keeps as this disc has it, whatever its
                                   length: music that is of one length with another disc's and was measured to be
                                   another transfer of it (host/pack/pack.c, THE SAME MUSIC ONCE) */
} os_pressing;
#define OS_TRACK(n) (1u << (n))

/* The file that has to be summed to tell this release's discs with these tracks apart; NULL:
   none, the tracks say it all.  `toc` 0, a folder of files, which has no tracks: the file that
   may tell which of the release's discs it was copied from, if it was copied too. */
const char *os_pressing_file(const os_release *release, uint64_t toc);

/* the disc of this release with these tracks (and this sum of os_pressing_file's file, where
   there is one; 0: the file is not there), or NULL.  `toc` 0: the disc that file alone tells. */
const os_pressing *os_pressing_of(const os_release *release, uint64_t toc, uint64_t file_sum);

/* the first disc of this release with this version, or NULL */
const os_pressing *os_pressing_version(const os_release *release, const char *version);

/* A version's name as the player chooses it ("Europe (1997-01)"), or NULL: the game has no such version. */
const char *os_version_name(int game, const char *version);

/* where a version stands in its game's order, from 0; one the table has not comes after all of them */
int os_version_rank(int game, const char *version);

/* a release's discs one after another: the first with `after` NULL; NULL when there are no more */
const os_pressing *os_pressing_next(const os_release *release, const os_pressing *after);

#endif
