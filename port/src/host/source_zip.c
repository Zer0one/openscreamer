/*
 * source_zip.c - a disc kept as a zip with its cue sheet and the files it names (source_disc.h):
 * a Redump set as it is downloaded.  Read with miniz; nothing is unpacked to the disk.
 *
 * FOR THE TOOL THAT PACKS ARCHIVES ALONE (decided by the maintainer, 26 December 2026): the
 * program and the core open a disc by its cue sheet or as a CHD, and this file is not in them.
 * Who wants zips read says os_disc_zip_allow() first.
 *
 * A packed file cannot be entered in the middle: it is unpacked from its beginning, and what was
 * unpacked is kept in memory, as far as was asked for and no further.
 *   the game's files (reader 0)   are in the first track's file: a look at the list of files
 *                                 costs its beginning, the game's start the whole of it, once.
 *                                 It stays in memory while the disc is open (36 to 276 MB for
 *                                 the three games' discs).
 *   the music (reader 1)          a track's file is unpacked as it plays and kept while it does
 *                                 (43 MB for a song of four minutes), so that going back -- a
 *                                 state loaded, a frontend's rewind or run-ahead -- costs
 *                                 nothing; going far on in one step unpacks up to there.  Two
 *                                 files are kept, the song's and the one its end runs into;
 *                                 a third takes the place of the one used longest ago.
 */
#define OS_PORT_IMPL
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "miniz.h"

#include "host/source_disc.h"

enum { PIECE = 1 << 16 };

typedef struct {
    unsigned char *bytes;       /* the file's beginning, unpacked so far */
    long have;
    mz_zip_reader_extract_iter_state *way;      /* where the unpacking stands */
    unsigned long used;         /* when it was last asked: the keeper's clock */
} zip_part;

typedef struct { int index; long size; zip_part part[OS_DISC_READERS]; } zip_file;      /* index: in the zip */

enum { MUSIC_KEPT = 2 };

typedef struct { mz_zip_archive zip; int open, n; unsigned long clock; zip_file file[OS_DISC_TRACKS]; } zip_keep;

static long zip_find(void *ctx, const char *name, int *handle)
{
    zip_keep *k = ctx;
    mz_zip_archive_file_stat st;
    const int index = mz_zip_reader_locate_file(&k->zip, name, NULL, MZ_ZIP_FLAG_IGNORE_PATH);
    if (index < 0 || k->n >= OS_DISC_TRACKS || !mz_zip_reader_file_stat(&k->zip, (mz_uint)index, &st) || st.m_uncomp_size > 0x7fffffff) return -1;
    k->file[k->n] = (zip_file){ .index = index, .size = (long)st.m_uncomp_size };
    *handle = k->n++;
    return (long)st.m_uncomp_size;
}

static void part_drop(zip_part *p)
{
    if (p->way) mz_zip_reader_extract_iter_free(p->way);
    free(p->bytes);
    *p = (zip_part){ 0 };
}

static int zip_bytes(void *ctx, int handle, int who, long at, unsigned char *out, size_t n)
{
    zip_keep *k = ctx;
    zip_file *f = &k->file[handle];
    zip_part *p = &f->part[who];
    if (at < 0 || at + (long)n > f->size) return 0;
    if (!p->bytes) {
        if (who) {                          /* the music keeps few files: the one used longest ago goes */
            int kept = 0; zip_part *oldest = NULL;
            for (int i = 0; i < k->n; i++) {
                zip_part *q = &k->file[i].part[who];
                if (!q->bytes) continue;
                kept++;
                if (!oldest || q->used < oldest->used) oldest = q;
            }
            if (kept >= MUSIC_KEPT && oldest) part_drop(oldest);
        }
        p->bytes = malloc((size_t)f->size + 1);
        if (!p->bytes) return 0;
        p->have = 0;
        p->way = mz_zip_reader_extract_iter_new(&k->zip, (mz_uint)f->index, 0);
    }
    p->used = ++k->clock;
    while (p->have < at + (long)n) {
        if (!p->way) return 0;
        const long want = f->size - p->have < PIECE ? f->size - p->have : PIECE;
        const size_t got = mz_zip_reader_extract_iter_read(p->way, p->bytes + p->have, (size_t)want);
        if (!got) return 0;
        p->have += (long)got;
    }
    if (p->have == f->size && p->way) { mz_zip_reader_extract_iter_free(p->way); p->way = NULL; }
    memcpy(out, p->bytes + at, n);
    return 1;
}

static void zip_close(void *ctx)
{
    zip_keep *k = ctx;
    for (int i = 0; i < k->n; i++)
        for (int w = 0; w < OS_DISC_READERS; w++) part_drop(&k->file[i].part[w]);
    if (k->open) mz_zip_reader_end(&k->zip);
    free(k);
}

static int zip_open(os_disc *d, const char *path, char *why, size_t n)
{
    zip_keep *k = calloc(1, sizeof *k);
    if (!k) return 0;
    if (!mz_zip_reader_init_file(&k->zip, path, 0)) {
        if (why && n) snprintf(why, n, "\"%s\" cannot be read as a zip (%s).", path, mz_zip_get_error_string(mz_zip_get_last_error(&k->zip)));
        free(k);
        return 0;
    }
    k->open = 1;
    /* the cue sheet in it: the one file whose name ends so */
    int sheet = -1, sheets = 0;
    const int files = (int)mz_zip_reader_get_num_files(&k->zip);
    for (int i = 0; i < files; i++) {
        char name[600];
        const size_t len = mz_zip_reader_get_filename(&k->zip, (mz_uint)i, name, sizeof name);
        if (len > 4 && !strcasecmp(name + strlen(name) - 4, ".cue")) { if (!sheets++) sheet = i; }
    }
    if (sheets != 1) {
        if (why && n) snprintf(why, n, sheets ? "\"%s\" holds %d cue sheets: a zip of one disc is read, not of several."
                                              : "\"%s\" is a zip without a cue sheet in it: not a disc as Redump packs one.", path, sheets);
        zip_close(k);
        return 0;
    }
    size_t size = 0;
    char *text = mz_zip_reader_extract_to_heap(&k->zip, (mz_uint)sheet, &size, 0);
    char *copy = text ? malloc(size + 1) : NULL;
    if (copy) { memcpy(copy, text, size); copy[size] = 0; }
    mz_free(text);
    if (!copy) { zip_close(k); return 0; }
    const os_disc_store store = { .ctx = k, .find = zip_find, .bytes = zip_bytes, .close = zip_close, .form = "zip", .beside = "in the zip with it" };
    const int ok = os_disc_from_cue(d, copy, path, &store, why, n);
    free(copy);
    return ok;
}

void os_disc_zip_allow(void) { os_disc_zip_reader = zip_open; }
