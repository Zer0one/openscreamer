/*
 * source_disc.h - a disc as source.c sees it: the table of its tracks, and a sector at a time.
 * For source.c and for what keeps a disc in a form of its own; nobody else asks a disc.
 */
#ifndef OS_HOST_SOURCE_DISC_H
#define OS_HOST_SOURCE_DISC_H

#include <stddef.h>

enum { OS_DISC_TRACKS = 99, OS_DISC_READERS = 2 };      /* readers: 0 the game's files, 1 the music */

typedef struct {
    int  number, audio;
    int  user;              /* a data track kept as whole sectors: where the files' 2048 bytes begin in one */
    int  file;              /* (the keeper's own: which of its files) */
    long start, sectors;    /* its first sector on the disc (the cue sheet's INDEX 01), and how many to the next track's */
} os_disc_track;

typedef struct os_disc {
    int ntracks;
    os_disc_track track[OS_DISC_TRACKS];
    os_disc_track *data;    /* the first track that is not sound: the files' */
    char form[16];          /* "cue/bin", "chd" ... */
    /* Sector `sector` of the disc, which lies in track `t`, for reader `who`: of a data track the
       files' 2048 bytes, of an audio track its 2352 of samples (low byte first).  0: unread. */
    int  (*sector)(struct os_disc *d, int who, const os_disc_track *t, long sector, unsigned char *out);
    void (*close)(struct os_disc *d);
    void *impl;
} os_disc;

/* `files` 0: for the music alone -- the first track's file system is not looked for */
os_disc *os_disc_open(const char *path, int files, char *why, size_t why_size);

/*
 * A STORE: the files a cue sheet names, wherever they are kept -- on the disk beside the sheet,
 * or packed in a zip with it.
 */
typedef struct {
    void *ctx;
    /* the file of this name: how many bytes it has and, in *handle, what to ask for it by; -1: not there */
    long (*find)(void *ctx, const char *name, int *handle);
    /* `n` bytes of it from `at` on, for reader `who`; 0: unread */
    int  (*bytes)(void *ctx, int handle, int who, long at, unsigned char *out, size_t n);
    void (*close)(void *ctx);
    const char *form;       /* the disc's form in a word: "cue/bin", "zip" */
    const char *beside;     /* where a file that is missing should have been: "beside it", "in the zip" */
} os_disc_store;

/* The disc a cue sheet describes, over the store of its files.  `sheet` is the sheet's text (it
   is written into); `path` names it in what is said.  The store is the disc's from here on, and
   is closed with it, also when this fails (0). */
int os_disc_from_cue(os_disc *d, char *sheet, const char *path, const os_disc_store *store, char *why, size_t why_size);

/* a keeper of its own: a CHD (source_chd.c) */
int os_disc_chd_open(os_disc *d, const char *path, char *why, size_t why_size);
/* A disc packed in a zip, the cue sheet and its files together as Redump's sets are passed on
   (source_zip.c).  The program does not read one; the tool that packs archives does, and says
   so once before it opens anything: os_disc_zip_allow, which a program that never calls it does
   not even hold.  Until then such a zip is refused with a line that says what to open instead. */
void os_disc_zip_allow(void);
extern int (*os_disc_zip_reader)(os_disc *d, const char *path, char *why, size_t why_size);
void os_disc_close(os_disc *d);
const os_disc_track *os_disc_track_of(const os_disc *d, int number);

#endif
