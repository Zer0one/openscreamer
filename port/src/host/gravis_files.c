/* gravis_files.c - the files of a Gravis UltraSound, wherever they are (gravis_files.h). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "miniz.h"

#include "common/third_party/blast/blast.h"
#include "host/gravis_files.h"
#include "host/source.h"

enum { PIECES = 32, MOST = 1 << 26 };

/* A place with files in it: each by its name without the folders before it, and how it is read. */
typedef struct { const unsigned char *image; long size; } disk;             /* a floppy disk's image */
typedef struct {
    char *path;
    const char *name;
    long size;
    int index;                                          /* in a zip; on a disk: where it begins */
    const disk *on;
} place_file;
typedef struct place {
    place_file *file;
    int n, room;
    os_source *source;                                  /* a folder or a disc; or ... */
    mz_zip_archive *zip;                                /* ... a zip; or neither: disks */
} place;

static void place_add_at(place *p, const char *path, long size, int index, const disk *on)
{
    if (p->n == p->room) {
        const int room = p->room ? p->room * 2 : 256;
        place_file *more = realloc(p->file, (size_t)room * sizeof *more);
        if (!more) return;
        p->file = more;
        p->room = room;
    }
    const size_t length = strlen(path) + 1;
    char *copy = malloc(length);
    if (!copy) return;
    memcpy(copy, path, length);
    const char *slash = strrchr(copy, '/');
    p->file[p->n++] = (place_file){ copy, slash ? slash + 1 : copy, size, index, on };
}
static void place_add(void *ctx, const char *path, long size) { place_add_at(ctx, path, size, 0, NULL); }

static void place_end(place *p)
{
    for (int i = 0; i < p->n; i++) free(p->file[i].path);
    free(p->file);
    memset(p, 0, sizeof *p);
}

static unsigned le16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const unsigned char *p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }

/* The files of a floppy disk's root folder (FAT, 12 bits an entry), added to a place.  0: it is no such disk. */
static int disk_list(place *p, const disk *d)
{
    const unsigned char *b = d->image;
    if (d->size < 512 || le16(b + 11) != 512 || !b[13] || !b[16]) return 0;
    const long root = (le16(b + 14) + (long)b[16] * le16(b + 22)) * 512, entries = le16(b + 17);
    if (root + entries * 32 > d->size) return 0;
    for (long i = 0; i < entries; i++) {
        const unsigned char *e = b + root + i * 32;
        char name[13];
        int n = 0;
        if (!e[0]) break;
        if (e[0] == 0xe5 || e[11] & 0x18) continue;     /* (gone; a folder, or the disk's label) */
        for (int k = 0; k < 8 && e[k] != ' '; k++) name[n++] = (char)e[k];
        name[n++] = '.';
        for (int k = 8; k < 11 && e[k] != ' '; k++) name[n++] = (char)e[k];
        name[n] = 0;
        place_add_at(p, name, (long)le32(e + 28), (int)le16(e + 26), d);
    }
    return 1;
}

static unsigned char *disk_read(const disk *d, long cluster, long size)
{
    const unsigned char *b = d->image;
    const long fat = le16(b + 14) * 512L, each = b[13] * 512L;
    const long data = (le16(b + 14) + (long)b[16] * le16(b + 22)) * 512 + le16(b + 17) * 32L;
    if (size < 0 || size > d->size) return NULL;
    unsigned char *out = malloc((size_t)size + 1);
    for (long done = 0; out && done < size; done += each) {
        const long at = data + (cluster - 2) * each, link = fat + cluster * 3 / 2, take = size - done < each ? size - done : each;
        if (cluster < 2 || at + take > d->size || link + 2 > d->size) { free(out); return NULL; }
        memcpy(out + done, b + at, (size_t)take);
        cluster = cluster & 1 ? le16(b + link) >> 4 : le16(b + link) & 0xfff;
    }
    return out;
}

static unsigned char *place_read(const place *p, const place_file *f, long *size)
{
    *size = f->size;
    if (p->source) return os_source_read(p->source, f->path, size);
    if (f->on) return disk_read(f->on, f->index, f->size);
    size_t got = 0;
    unsigned char *b = f->size <= MOST ? mz_zip_reader_extract_to_heap(p->zip, (mz_uint)f->index, &got, 0) : NULL;
    *size = (long)got;
    return b;
}

static const place_file *place_find(const place *p, const char *name)
{
    for (int i = 0; i < p->n; i++) if (!strcasecmp(p->file[i].name, name)) return &p->file[i];
    return NULL;
}

void os_gravis_files_free(os_gravis_file *files, int n)
{
    for (int i = 0; i < n; i++) { free(files[i].bytes); files[i].bytes = NULL; files[i].size = 0; }
}

/* the files as they are */
static int read_plain(const place *p, os_gravis_file *files, int n)
{
    for (int i = 0; i < n; i++) if (!place_find(p, files[i].name)) return 0;
    for (int i = 0; i < n; i++)
        if (!(files[i].bytes = place_read(p, place_find(p, files[i].name), &files[i].size))) { os_gravis_files_free(files, n); return 0; }
    return 1;
}

/* ------------------------------------------------------------- the archive in pieces */

typedef struct { const unsigned char *in; size_t left; unsigned char *out; size_t have, room; } unpacking;

static unsigned unpack_in(void *how, unsigned char **buffer)
{
    unpacking *u = how;
    const unsigned give = u->left > 1 << 20 ? 1 << 20 : (unsigned)u->left;
    *buffer = (unsigned char *)(uintptr_t)u->in;        /* (blast only reads it) */
    u->in += give;
    u->left -= give;
    return give;
}

static int unpack_out(void *how, unsigned char *b, unsigned n)
{
    unpacking *u = how;
    if (u->have + n > u->room) {
        const size_t room = (u->have + n) * 2;
        unsigned char *more = room <= MOST ? realloc(u->out, room) : NULL;
        if (!more) return 1;
        u->out = more;
        u->room = room;
    }
    memcpy(u->out + u->have, b, n);
    u->have += n;
    return 0;
}

static unsigned char *unpack(const unsigned char *b, size_t packed, long *size)
{
    unpacking u = { b, packed, NULL, 0, 0 };
    if (packed < 4 || b[0] > 1 || b[1] < 4 || b[1] > 6) {       /* not packed */
        if (!(u.out = malloc(packed + 1))) return NULL;
        memcpy(u.out, b, packed);
        *size = (long)packed;
        return u.out;
    }
    if (blast(unpack_in, &u, unpack_out, &u, NULL, NULL)) { free(u.out); return NULL; }
    *size = (long)u.have;
    return u.out;
}

enum { ENTRY = 59 };

/* is this a file's place in the list? */
static int is_entry(const unsigned char *b, long size, long at)
{
    if (at < 6 || at + 18 > size || b[at - 6] != 0x1c) return 0;
    int n = 0, dot = 0;
    for (; n < 13 && b[at + n]; n++) {
        const unsigned char c = b[at + n];
        if (c == '.') { if (dot++ || !n) return 0; }
        else if (c <= ' ' || c > '~' || (c >= 'a' && c <= 'z')) return 0;
    }
    return n && n < 13;
}

/* the pieces that begin with this one: put together, and the files asked for taken out */
static int read_pieces(const place *p, const char *first, os_gravis_file *files, int n)
{
    unsigned char *piece[PIECES] = { 0 }, *all = NULL;
    long size[PIECES], total = 0, others = 0;
    int pieces = 0, found = 0;
    char name[64];
    const int stem = (int)strlen(first) - 3;
    for (; pieces < PIECES; pieces++) {
        snprintf(name, sizeof name, "%.*s%03d", stem, first, pieces + 1);
        const place_file *f = place_find(p, name);
        if (!f || !(piece[pieces] = place_read(p, f, &size[pieces]))) break;
        if (pieces) others += size[pieces];
    }
    long list = 6;
    const unsigned char *b = piece[0];
    while (b && list + 2 * ENTRY < size[0] && !(is_entry(b, size[0], list) && is_entry(b, size[0], list + ENTRY))) list++;
    if (b && list + 2 * ENTRY < size[0]) {
        for (long at = list; is_entry(b, size[0], at); at += ENTRY) total += (long)le32(b + at + 14) & 0xffffff;
        const long here = total - others;               /* how much of the first piece is files */
        if (here > 0 && here <= size[0] && (all = malloc((size_t)total + 1))) {
            long at = here, from = 0;
            memcpy(all, b, (size_t)here);
            for (int i = 1; i < pieces; i++) { memcpy(all + at, piece[i], (size_t)size[i]); at += size[i]; }
            for (at = list; is_entry(b, size[0], at); at += ENTRY) {
                const long packed = (long)le32(b + at + 14) & 0xffffff;
                for (int i = 0; i < n; i++)
                    if (!files[i].bytes && !strcasecmp(files[i].name, (const char *)b + at)) {
                        files[i].bytes = unpack(all + from, (size_t)packed, &files[i].size);
                        found += files[i].bytes != NULL;
                    }
                from += packed;
            }
        }
    }
    free(all);
    for (int i = 0; i < pieces; i++) free(piece[i]);
    if (found < n) os_gravis_files_free(files, n);
    return found == n;
}

static int read_place(const place *p, os_gravis_file *files, int n)
{
    if (read_plain(p, files, n)) return 1;
    for (int i = 0; i < p->n; i++) {
        const size_t length = strlen(p->file[i].name);
        if (length > 4 && length < 13 && !strcmp(p->file[i].name + length - 4, ".001") && read_pieces(p, p->file[i].name, files, n)) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------- the places */

/* a folder, or a disc's image */
static int read_source(const char *path, os_gravis_file *files, int n)
{
    place p = { 0 };
    p.source = os_source_open(path, NULL, 0);
    if (!p.source) return 0;
    os_source_list(p.source, "", place_add, &p);
    const int ok = read_place(&p, files, n);
    os_source *s = p.source;
    place_end(&p);
    os_source_close(s);
    return ok;
}

/* The disks whose images are in a zip, "353_Disk1.img" and on: their files as one place.  A set at a
   time, as a zip may have several of them. */
static int read_disks(const place *zip, os_gravis_file *files, int n)
{
    int ok = 0;
    for (int first = 0; first < zip->n && !ok; first++) {
        const char *name = zip->file[first].name, *one = strrchr(name, '1');
        const size_t length = strlen(name);
        if (!one || length < 5 || length > 200 || strcasecmp(name + length - 4, ".img")) continue;
        disk d[PIECES] = { { 0 } };
        place all = { 0 };
        for (int i = 0; i < PIECES; i++) {
            char other[256];
            snprintf(other, sizeof other, "%.*s%d%s", (int)(one - name), name, i + 1, one + 1);
            const place_file *f = place_find(zip, other);
            if (!f || !(d[i].image = place_read(zip, f, &d[i].size)) || !disk_list(&all, &d[i])) break;
        }
        ok = read_place(&all, files, n);
        place_end(&all);
        for (int i = 0; i < PIECES; i++) free((void *)(uintptr_t)d[i].image);
    }
    return ok;
}

static int read_zip(const char *path, os_gravis_file *files, int n)
{
    mz_zip_archive zip;
    place p = { 0 };
    memset(&zip, 0, sizeof zip);
    if (!mz_zip_reader_init_file(&zip, path, 0)) return 0;
    p.zip = &zip;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); i++) {
        mz_zip_archive_file_stat st;
        if (mz_zip_reader_file_stat(&zip, i, &st) && !st.m_is_directory && st.m_uncomp_size <= MOST) place_add_at(&p, st.m_filename, (long)st.m_uncomp_size, (int)i, NULL);
    }
    const int ok = read_place(&p, files, n) || read_disks(&p, files, n);
    place_end(&p);
    mz_zip_reader_end(&zip);
    return ok;
}

int os_gravis_files_read(const char *dir, os_gravis_file *files, int n, char *where, size_t where_size)
{
    static const struct { const char *name; int (*read)(const char *path, os_gravis_file *files, int n); } places[] = {
        { "ULTRASND", read_source }, { "ultrasnd.zip", read_zip }, { "ultrasnd_cd.chd", read_source }, { "ultraexp.chd", read_source }
    };
    for (int i = 0; i < n; i++) { files[i].bytes = NULL; files[i].size = 0; }
    for (size_t i = 0; i < sizeof places / sizeof *places; i++) {
        char path[1200];
        if (!os_source_beside(dir, places[i].name, path, sizeof path)) continue;
        if (where) snprintf(where, where_size, "%s", path);
        if (places[i].read(path, files, n)) return 1;
        printf("music: \"%s\" has not all the instruments that are needed\n", path);
    }
    return 0;
}
