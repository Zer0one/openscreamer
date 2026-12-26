/*
 * source.h - where a game's files are: a folder, or a disc's image.
 *
 * A game is read from the folder it was installed in, or straight from an image of its disc --
 * there the files lie as on an installed copy, in an ISO 9660 file system on the first track,
 * and the music is the tracks after it.  A SOURCE answers for either the same questions: is this
 * file there, give me its bytes, how many audio tracks and what do they hold.  Whoever asks does
 * not know which it is (host/port.c asks for the game; common/cdaudio.c, through it, for the
 * music).  Nothing is ever written to a source, and nothing is unpacked beside it.
 *
 * What opens (told by what is in the file, not by the ending of its name):
 *     a folder                    the game's own, with DATA and GFX in it
 *     .cue                        a cue sheet with its .bin files: one a track, as Redump has
 *                                 them, or one for the whole disc; sectors of 2352 or 2048 bytes
 *     .chd                        MAME's packed form of a disc
 * One track of a disc by itself (an .iso, a .bin) and a disc packed in a zip are not opened:
 * what is said of them tells what to open instead.
 *
 * Names inside a source are given below its top -- "DATA/GEN.DAT" -- with letters of any case.
 * On a disc the top is the folder that holds DATA and GFX, wherever the disc has it.
 *
 * No engine and no window: this file can be built and tested by itself (tests/source.c).
 */
#ifndef OS_HOST_SOURCE_H
#define OS_HOST_SOURCE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct os_source os_source;

enum { OS_SOURCE_FOLDER = 1, OS_SOURCE_DISC = 2 };
enum { OS_SOURCE_FILE = 1, OS_SOURCE_DIR = 2 };     /* what os_source_is answers */

/* Open what `path` names.  NULL: it is nothing that can be read, and `why` (if not NULL) says
   what is wrong with it in a line for the player. */
os_source *os_source_open(const char *path, char *why, size_t why_size);
/* The same, of a disc's image, for its music alone: the tracks of sound are there, the files are
   not listed and none is found.  (The sound's thread opens its own: source.c.) */
os_source *os_source_open_music(const char *path, char *why, size_t why_size);
void os_source_close(os_source *s);

int os_source_kind(const os_source *s);                 /* OS_SOURCE_FOLDER, OS_SOURCE_DISC */
const char *os_source_path(const os_source *s);         /* as it was opened */
/* in a word what it was opened from: "folder", "cue/bin", "iso" */
const char *os_source_form(const os_source *s);

/* OS_SOURCE_FILE, OS_SOURCE_DIR, or 0: not there */
int os_source_is(os_source *s, const char *name);
/* a file's bytes, all of them (the caller frees them), and how many; NULL: not there, or unread */
unsigned char *os_source_read(os_source *s, const char *name, long *size);
/* The file's own place in the file system, where the source is a folder (for a stream opened on
   it, or files a tool unpacked there): 1 and the path, the letters' case as it is on the disk.
   0: no such file, or the source is no folder. */
int os_source_real(os_source *s, const char *name, char *out, size_t out_size);

/*
 * THE DISC'S MUSIC: its audio tracks, by the numbers the disc gives them (the first track is
 * the files': the music begins at 2).  A track is 16-bit samples, two sides, 44100 a second,
 * from its own beginning (the cue sheet's INDEX 01) to the next track's.
 */
/* how many audio tracks; the first's and the last's number (0 when none) */
int  os_source_tracks(const os_source *s, int *first, int *last);
/* a track's length in frames (a frame: one sample a side); 0: no such audio track */
long os_source_track_frames(const os_source *s, int track);
/* `frames` frames from frame `from` on, left and right in turn; how many were given */
long os_source_track_read(os_source *s, int track, long from, int16_t *out, long frames);

/* The disc's own name for itself (its volume's), "" for a folder: for the log. */
const char *os_source_volume(const os_source *s);

/* WHICH DISC: a sum of its table of tracks -- how many, and of each whether it is sound and how
   many sectors it has.  Two pressings with the same game files and another cut of the music
   differ in it; the same disc gives the same sum in every form.  0: a folder, or a disc with no
   track of sound, which cannot tell. */
uint64_t os_source_toc(const os_source *s);

#endif
