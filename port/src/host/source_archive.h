/*
 * source_archive.h - an archive of a game as source.c sees it: its versions, and of each the
 * files and the tracks of music.  For source.c and for the tool that writes archives
 * (host/pack/pack.c); nobody else asks an archive.
 *
 * AN ARCHIVE IS A ZIP, with nothing in it packed twice:
 *
 *     openscreamer.txt             the list: which versions, and for each its files and tracks
 *     files/<sum>-<NAME>           a game file, once however many versions have it
 *     music/<sum>.flac             a track's sound without the silence before and after it
 *                                  (FLAC: every sample as on the disc it was taken from),
 *                                  once for all the versions that have that music
 *
 * THE LIST is text, a line a thing, in this order:
 *
 *     OpenScreamer archive 1
 *     game screamer2
 *     version s2-italy                                 a version begins: what it is chosen by
 *     name Italy                                       as the player reads it (to the line's end)
 *     release s2-italy                                 engine/releases.h, as it was when written
 *     toc 53fdc4db1cb48ffd                             os_source_toc of the disc it came from
 *     file DATA/GEN.DAT 123456 files/0123456789abcdef-GEN.DAT
 *     track 2 10709832 150 10700000 music/0123456789abcdef.flac 0 10650000
 *
 * A track line: the disc's number for it, its length in frames, how many of them are silence
 * before the kept sound begins, how many frames of the kept sound are played, and where it is
 * ("-": the whole track is silence).  The two numbers after that are the tool's, for the day a
 * disc is added: where in the kept sound the music begins and how long it is, by which the
 * tool knows the same music on another disc (host/pack/pack.c, THE SAME MUSIC ONCE).  A track's
 * length is its disc's always; the kept sound may be another version's of the same music.
 * What a version says of itself -- its release, its name -- is for
 * whoever reads the list; the program knows a version by its files and its tracks, as it knows
 * a disc.
 */
#ifndef OS_HOST_SOURCE_ARCHIVE_H
#define OS_HOST_SOURCE_ARCHIVE_H

#include <stddef.h>
#include <stdint.h>

#define OS_ARCHIVE_LIST   "openscreamer.txt"
#define OS_ARCHIVE_HEAD   "OpenScreamer archive 1"

typedef struct os_archive os_archive;

/* Open the archive `path` names.  *is_archive (if not NULL) says whether the file is one at all
   -- a zip with the list in it; NULL with *is_archive 1: it is one and cannot be read, and `why`
   says what is wrong. */
os_archive *os_archive_open(const char *path, int *is_archive, char *why, size_t why_size);
/* A GAME'S FOLDER IN A ZIP, by any program that makes zips: no list, and as one version without a
   name.  The folder is the one nearest the zip's top with DATA and GFX in it, whatever the letters'
   case; what else the zip holds is not looked at.  NULL: the zip has no such folder, or (`why` then
   says so) more than one as near. */
os_archive *os_archive_open_folder(const char *path, char *why, size_t why_size);
void os_archive_close(os_archive *a);

const char *os_archive_game(const os_archive *a);       /* the game's short name: "screamer2" */
int os_archive_versions(const os_archive *a);
/* of version `v` (0 the first): what it is chosen by, its name, its release, its disc's tracks */
const char *os_archive_version_id(const os_archive *a, int v);
const char *os_archive_version_name(const os_archive *a, int v);
const char *os_archive_version_release(const os_archive *a, int v);
uint64_t os_archive_version_toc(const os_archive *a, int v);
/* its lines of the list as they stand, from "version" to before the next one (not freed) */
const char *os_archive_version_text(const os_archive *a, int v);

/* a version's files, by the game's names for them ("DATA/GEN.DAT", letters of any case) */
int os_archive_is(const os_archive *a, int v, const char *name);    /* OS_SOURCE_FILE, OS_SOURCE_DIR, 0 */
unsigned char *os_archive_read(os_archive *a, int v, const char *name, long *size);
int os_archive_files(const os_archive *a, int v);
const char *os_archive_file_at(const os_archive *a, int v, int i, long *size);

/* a version's music, as a disc's (host/source.h) */
int  os_archive_tracks(const os_archive *a, int v, int *first, int *last);
long os_archive_track_frames(const os_archive *a, int v, int track);
long os_archive_track_read(os_archive *a, int v, int track, long from, int16_t *out, long frames);

#endif
