/*
 * source.c - where a game's files are: a folder, a disc's image, or an archive (source.h).
 *
 * THE PARTS, from the bottom:
 *   a DISC     sectors by their number, whatever keeps them: the files of a cue sheet (here)
 *              or a CHD (source_chd.c).  It has the table of the tracks and gives one sector at a time:
 *              of a data track the 2048 bytes of the files, of an audio track its 2352 of samples.
 *   the FILES  the first data track's ISO 9660 file system, read once into a list.
 *   a SOURCE   a folder, a disc with its list of files, or one version of an archive
 *              (source_archive.c).
 *
 * A disc is asked by two readers that do not know of each other: the game for its files, and
 * the sound's thread for the music.  Each has its own way into the disc (`who`: its own file
 * handles, its own place), so neither moves the other's.
 */
#define OS_PORT_IMPL
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "host/source.h"
#include "host/source_disc.h"
#include "host/source_archive.h"

/* ------------------------------------------------------------------------------------------ */
/* small things */

static void say(char *why, size_t n, const char *format, ...)
{
    va_list ap;
    if (!why || !n) return;
    va_start(ap, format);
    vsnprintf(why, n, format, ap);
    va_end(ap);
}

static int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static long file_size(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) ? (long)st.st_size : -1;
}

/* `name` in `dir`, its letters of any case: the path as the disk has it */
int os_source_beside(const char *dir, const char *name, char *out, size_t outsize)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    int ok = 0;
    while ((e = readdir(d)) != NULL)
        if (!strcasecmp(e->d_name, name)) { ok = snprintf(out, outsize, "%s/%s", dir, e->d_name) < (int)outsize; break; }
    closedir(d);
    return ok;
}

static const char *extension(const char *path)
{
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    return dot && (!slash || dot > slash) ? dot + 1 : "";
}

/* ------------------------------------------------------------------------------------------ */
/* a disc kept as the files a cue sheet names, wherever those are (source_disc.h: a store) */

enum { RAW = 2352, COOKED = 2048, FRAMES = 588 };       /* bytes a sector, of its files' part; frames of sound in one */

typedef struct { int handle; long sectors, first; int unit; } plain_file;   /* first: the disc's number of its first sector */
typedef struct { os_disc_store store; int nfiles; plain_file file[OS_DISC_TRACKS]; } plain;

static void plain_close(os_disc *d)
{
    plain *p = d->impl;
    if (!p) return;
    if (p->store.close) p->store.close(p->store.ctx);
    free(p);
    d->impl = NULL;
}

static int plain_sector(os_disc *d, int who, const os_disc_track *t, long sector, unsigned char *out)
{
    plain *p = d->impl;
    for (int i = 0; i < p->nfiles; i++) {
        plain_file *f = &p->file[i];
        if (sector < f->first || sector >= f->first + f->sectors) continue;
        const long at = (sector - f->first) * f->unit;
        if (t->audio) return f->unit == RAW && p->store.bytes(p->store.ctx, f->handle, who, at, out, RAW);
        return p->store.bytes(p->store.ctx, f->handle, who, at + t->user, out, COOKED);
    }
    return 0;
}

/* mm:ss:ff, in sectors; -1: not a time */
static long cue_time(const char *s)
{
    int m, sec, f;
    return sscanf(s, "%d:%d:%d", &m, &sec, &f) == 3 && m >= 0 && sec >= 0 && sec < 60 && f >= 0 && f < 75 ? (m * 60L + sec) * 75 + f : -1;
}

/*
 * A CUE SHEET: the files one after another make the disc; a track begins at its INDEX 01 and
 * ends where the next one begins (what lies before INDEX 01 in a track's own file, as Redump
 * cuts them, is the end of the track before).  PREGAP and POSTGAP name silence that is in no
 * file: it is no part of any track here.
 */
int os_disc_from_cue(os_disc *d, char *sheet, const char *path, const os_disc_store *store, char *why, size_t n)
{
    plain *p = calloc(1, sizeof *p);
    if (!p) { if (store->close) store->close(store->ctx); return 0; }
    p->store = *store;
    d->impl = p; d->sector = plain_sector; d->close = plain_close;
    snprintf(d->form, sizeof d->form, "%s", store->form);
    long next_first = 0, size_now = 0;
    int ok = 1, pending = 0;                /* a TRACK line whose INDEX 01 has not come */
    for (char *line = sheet, *end; ok && line && *line; line = end) {
        end = line + strcspn(line, "\r\n");
        if (*end) { *end++ = 0; end += strspn(end, "\r\n"); }
        char *s = line, word[16] = "";
        while (*s == ' ' || *s == '\t' || (unsigned char)*s == 0xef || (unsigned char)*s == 0xbb || (unsigned char)*s == 0xbf) s++;
        sscanf(s, "%15s", word);
        if (!strcasecmp(word, "FILE")) {
            char name[900] = "", kind[16] = "";
            const char *q = strchr(s, '"'), *e = q ? strrchr(q + 1, '"') : NULL;
            if (q && e && e > q) { snprintf(name, sizeof name, "%.*s", (int)(e - q - 1), q + 1); sscanf(e + 1, "%15s", kind); }
            else sscanf(s + 4, "%899s %15s", name, kind);
            if (strcasecmp(kind, "BINARY")) { say(why, n, "\"%s\": its file \"%s\" is %s, not BINARY: this form of cue sheet is not read.", path, name, kind[0] ? kind : "of no kind"); ok = 0; break; }
            if (p->nfiles >= OS_DISC_TRACKS) { ok = 0; break; }
            plain_file *f = &p->file[p->nfiles];
            const char *base = strrchr(name, '/') ? strrchr(name, '/') + 1 : strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
            size_now = store->find(store->ctx, base, &f->handle);
            if (size_now < 0) { say(why, n, "\"%s\" names \"%s\", which is not %s.", path, base, store->beside); ok = 0; break; }
            f->first = next_first; f->unit = 0; f->sectors = 0;
            p->nfiles++;
        } else if (!strcasecmp(word, "TRACK")) {
            int number = 0; char mode[24] = "";
            if (sscanf(s + 5, "%d %23s", &number, mode) != 2 || !p->nfiles || d->ntracks >= OS_DISC_TRACKS) { say(why, n, "\"%s\": a TRACK line that cannot be read.", path); ok = 0; break; }
            plain_file *f = &p->file[p->nfiles - 1];
            const int audio = !strcasecmp(mode, "AUDIO");
            const char *slash = strchr(mode, '/');
            const int unit = audio ? RAW : slash ? atoi(slash + 1) : 0;
            if (unit != RAW && unit != COOKED) { say(why, n, "\"%s\": track %d is %s, a form that is not read.", path, number, mode); ok = 0; break; }
            if (!f->unit) {                 /* the file's first track says how long its sectors are */
                f->unit = unit; f->sectors = size_now / unit;
                next_first = f->first + f->sectors;
            } else if (f->unit != unit) { say(why, n, "\"%s\": one file with sectors of two lengths is not read.", path); ok = 0; break; }
            os_disc_track *t = &d->track[d->ntracks++];
            memset(t, 0, sizeof *t);
            t->number = number; t->audio = audio; t->user = 0; t->start = -1;
            t->file = p->nfiles - 1;
            pending = 1;
        } else if (!strcasecmp(word, "INDEX")) {
            int index = -1; char time[24] = "";
            if (sscanf(s + 5, "%d %23s", &index, time) != 2 || !d->ntracks) continue;
            const long at = cue_time(time);
            if (index == 1 && pending) {
                os_disc_track *t = &d->track[d->ntracks - 1];
                if (at < 0) { ok = 0; break; }
                t->start = p->file[t->file].first + at;
                pending = 0;
            }
        }
    }
    if (ok && (!d->ntracks || pending)) { say(why, n, "\"%s\" is not a cue sheet with tracks.", path); ok = 0; }
    for (int i = 0; ok && i < d->ntracks; i++) {
        os_disc_track *t = &d->track[i];
        const plain_file *f = &p->file[t->file];
        const long end = i + 1 < d->ntracks ? d->track[i + 1].start : f->first + f->sectors;
        t->sectors = end - t->start;
        if (t->sectors <= 0) { say(why, n, "\"%s\": track %d has no sectors (is its .bin file whole?).", path, t->number); ok = 0; }
    }
    return ok;
}

/* THE STORE ON THE DISK: the files beside the cue sheet, each with a handle a reader */
typedef struct {
    char dir[1024];
    int  n;
    struct { char path[1024]; FILE *f[OS_DISC_READERS]; long at[OS_DISC_READERS]; } file[OS_DISC_TRACKS];
} disk;

static long disk_find(void *ctx, const char *name, int *handle)
{
    disk *k = ctx;
    if (k->n >= OS_DISC_TRACKS) return -1;
    char *path = k->file[k->n].path;
    const size_t room = sizeof k->file[0].path;
    if (!k->dir[0]) { if (snprintf(path, room, "%s", name) >= (int)room) return -1; }      /* (one image: the path itself) */
    else if (snprintf(path, room, "%s/%s", k->dir, name) >= (int)room || file_size(path) < 0) {
        if (!os_source_beside(k->dir, name, path, room)) return -1;
    }
    const long size = file_size(path);
    if (size >= 0) *handle = k->n++;
    return size;
}

/* bytes of a file from `at`, by reader `who`: its own handle, moved only when it must be */
static int disk_bytes(void *ctx, int handle, int who, long at, unsigned char *out, size_t n)
{
    disk *k = ctx;
    FILE **f = &k->file[handle].f[who];
    long *where = &k->file[handle].at[who];
    if (!*f) { *f = fopen(k->file[handle].path, "rb"); *where = -1; }
    if (!*f) return 0;
    if (*where != at && fseek(*f, at, SEEK_SET)) { *where = -1; return 0; }
    if (fread(out, 1, n, *f) != n) { *where = -1; return 0; }
    *where = at + (long)n;
    return 1;
}

static void disk_close(void *ctx)
{
    disk *k = ctx;
    for (int i = 0; i < k->n; i++)
        for (int w = 0; w < OS_DISC_READERS; w++) if (k->file[i].f[w]) fclose(k->file[i].f[w]);
    free(k);
}

static int disk_store(os_disc_store *store, const char *dir)
{
    disk *k = calloc(1, sizeof *k);
    if (!k) return 0;
    snprintf(k->dir, sizeof k->dir, "%s", dir);
    *store = (os_disc_store){ .ctx = k, .find = disk_find, .bytes = disk_bytes, .close = disk_close, .form = "cue/bin", .beside = "beside it" };
    return 1;
}

static char *whole_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *text = f ? malloc((1 << 20) + 1) : NULL;
    if (text) text[fread(text, 1, 1 << 20, f)] = 0;
    if (f) fclose(f);
    return text;
}

static int cue_open(os_disc *d, const char *path, char *why, size_t n)
{
    char *sheet = whole_text(path);
    if (!sheet) { say(why, n, "\"%s\" cannot be read (%s).", path, strerror(errno)); return 0; }
    /* its files are beside the sheet itself, wherever a link to it may lie */
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", path);
#ifndef _WIN32
    { char real[PATH_MAX]; if (realpath(path, real) && strlen(real) < sizeof dir) strcpy(dir, real); }
#endif
    { char *slash = strrchr(dir, '/'); if (slash) *slash = 0; else strcpy(dir, "."); }
    os_disc_store store;
    const int ok = disk_store(&store, dir) && os_disc_from_cue(d, sheet, path, &store, why, n);
    free(sheet);
    return ok;
}

/* ------------------------------------------------------------------------------------------ */
/* a disc, whatever keeps it */

void os_disc_close(os_disc *d)
{
    if (!d) return;
    if (d->close) d->close(d);
    free(d);
}

const os_disc_track *os_disc_track_of(const os_disc *d, int number)
{
    for (int i = 0; i < d->ntracks; i++) if (d->track[i].number == number) return &d->track[i];
    return NULL;
}

/* Where the files' 2048 bytes begin in a data track's whole sectors: after the 16 of a mode 1
   sector's head, or the 24 of a mode 2 one's.  Asked of the sector itself, not of the cue sheet. */
static int disc_data_form(os_disc *d, os_disc_track *t)
{
    static const int tries[] = { 0, 16, 24 };
    unsigned char sector[COOKED];
    for (int i = 0; i < 3; i++) {
        t->user = tries[i];
        if (d->sector(d, 0, t, t->start + 16, sector) && !memcmp(sector, "\1CD001", 6)) return 1;
    }
    t->user = 0;
    return 0;
}

/*
 * WHAT A FILE IS, by what is in it -- a name's ending can be anything: a cue sheet is text with
 * FILE and TRACK lines; a CHD and a zip begin with their own marks; one track of a disc by
 * itself (an .iso, a cue sheet's .bin) has the file system's mark where sectors of 2048 or 2352
 * bytes put it.
 *
 * A disc is opened by its cue sheet or as a CHD, and by nothing else.  One track by itself is
 * told so.  A disc packed in a zip, as Redump's sets are passed on, is not read by the program
 * either: only the tool that packs archives reads one (source_zip.c, os_disc_zip_reader).
 */
int (*os_disc_zip_reader)(os_disc *d, const char *path, char *why, size_t why_size);

enum { KIND_NONE, KIND_CUE, KIND_IMAGE, KIND_CHD, KIND_ZIP };
static int disc_kind(const char *path)
{
    unsigned char head[4096 + 1];
    FILE *f = fopen(path, "rb");
    if (!f) return KIND_NONE;
    const size_t got = fread(head, 1, sizeof head - 1, f);
    head[got] = 0;
    int kind = got >= 8 && !memcmp(head, "MComprHD", 8) ? KIND_CHD : got >= 4 && !memcmp(head, "PK\3\4", 4) ? KIND_ZIP : KIND_NONE, text = got > 0;
    if (kind != KIND_NONE) { fclose(f); return kind; }
    for (size_t i = 0; i < got && text; i++) text = head[i] >= 0x80 || head[i] >= 32 || head[i] == '\t' || head[i] == '\r' || head[i] == '\n';
    if (text && strstr((char *)head, "FILE") && strstr((char *)head, "TRACK")) kind = KIND_CUE;
    else if (!text) {
        static const long at[] = { 16L * COOKED, 16L * RAW + 16, 16L * RAW + 24 };
        for (int i = 0; i < 3 && kind == KIND_NONE; i++)
            if (!fseek(f, at[i], SEEK_SET) && fread(head, 1, 6, f) == 6 && !memcmp(head, "\1CD001", 6)) kind = KIND_IMAGE;
    }
    fclose(f);
    if (kind == KIND_NONE && text && !strcasecmp(extension(path), "cue")) kind = KIND_CUE;      /* (a sheet without tracks says so itself) */
    return kind;
}

os_disc *os_disc_open(const char *path, int files, char *why, size_t n)
{
    os_disc *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    int ok;
    switch (disc_kind(path)) {
    case KIND_CUE:   ok = cue_open(d, path, why, n); break;
    case KIND_CHD:   ok = os_disc_chd_open(d, path, why, n); break;
    case KIND_IMAGE:
        say(why, n, "\"%s\" is one track of a disc by itself: a disc is opened by its .cue file, which lies with its .bin files, or as a .chd.", path);
        ok = 0; break;
    case KIND_ZIP:
        if (os_disc_zip_reader) { ok = os_disc_zip_reader(d, path, why, n); break; }
        say(why, n, "\"%s\" is a zip without a game's DATA and GFX folders, and a disc's image is not read from a zip. Unpack it and open its .cue file, or make a .chd of it.", path);
        ok = 0; break;
    default: say(why, n, "\"%s\" is no kind of disc image that is read (a .cue file with its .bin files, or a .chd).", path); ok = 0;
    }
    if (ok && files) {
        d->data = NULL;
        for (int i = 0; i < d->ntracks && !d->data; i++) if (!d->track[i].audio) d->data = &d->track[i];
        if (!d->data || !disc_data_form(d, d->data)) {
            say(why, n, "\"%s\" has no track with a file system (ISO 9660) that can be read.", path);
            ok = 0;
        }
    }
    if (!ok) { os_disc_close(d); return NULL; }
    return d;
}

/* ------------------------------------------------------------------------------------------ */
/* the files of a disc: ISO 9660, read once into a list */

typedef struct { char *name; long sector, size; int dir; } iso_file;    /* name: from the root, capitals, '/' between */

typedef struct { iso_file *file; int n, room; char volume[40]; } iso_list;

static uint32_t le32(const unsigned char *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static unsigned char *iso_extent(os_disc *d, long sector, long size)
{
    const long sectors = (size + COOKED - 1) / COOKED;
    if (size < 0 || sector < 0 || sector + sectors > d->data->sectors) return NULL;
    unsigned char *b = malloc((size_t)(sectors ? sectors : 1) * COOKED);
    for (long i = 0; b && i < sectors; i++)
        if (!d->sector(d, 0, d->data, d->data->start + sector + i, b + i * COOKED)) { free(b); return NULL; }
    return b;
}

static int iso_add(iso_list *l, const char *name, long sector, long size, int dir)
{
    if (l->n == l->room) {
        const int room = l->room ? l->room * 2 : 256;
        iso_file *more = room <= 65536 ? realloc(l->file, (size_t)room * sizeof *more) : NULL;
        if (!more) return 0;
        l->file = more; l->room = room;
    }
    char *copy = malloc(strlen(name) + 1);
    if (!copy) return 0;
    strcpy(copy, name);
    l->file[l->n++] = (iso_file){ copy, sector, size, dir };
    return 1;
}

static int iso_walk(os_disc *d, iso_list *l, long sector, long size, const char *path, int deep)
{
    /* (a folder that is too deep, too long or unread is passed over, with what is in it: a disc may
       hold more than the game, and what the game lacks is said by the check of its files.  The
       root itself must be read.) */
    unsigned char *b = deep < 24 && size <= (4L << 20) ? iso_extent(d, sector, size) : NULL;
    if (!b) return deep > 0;
    int ok = 1;
    for (long i = 0; ok && i < size; ) {
        const int n = b[i];
        if (!n) { i = (i / COOKED + 1) * COOKED; continue; }       /* (a record never goes over a sector's end) */
        if (i + n > size || n < 34 || 33 + b[i + 32] > n) { ok = 0; break; }
        const unsigned char *r = b + i;
        const int len = r[32], flags = r[25];
        i += n;
        if (len == 1 && (r[33] == 0 || r[33] == 1)) continue;       /* itself, and the folder above */
        char name[300], full[1024];
        int k = 0;
        for (int c = 0; c < len && r[33 + c] != ';'; c++) name[k++] = (char)toupper(r[33 + c]);
        while (k > 0 && name[k - 1] == '.') k--;                    /* ("NAME." is NAME) */
        name[k] = 0;
        if (!k || snprintf(full, sizeof full, "%s%s%s", path, path[0] ? "/" : "", name) >= (int)sizeof full) continue;
        const long at = (long)le32(r + 2), bytes = (long)le32(r + 10);
        ok = iso_add(l, full, at, bytes, (flags & 2) != 0);
        if (ok && (flags & 2) && at != sector) ok = iso_walk(d, l, at, bytes, full, deep + 1);
    }
    free(b);
    return ok;
}

static void iso_free(iso_list *l)
{
    for (int i = 0; i < l->n; i++) free(l->file[i].name);
    free(l->file);
    memset(l, 0, sizeof *l);
}

static int iso_read(os_disc *d, iso_list *l)
{
    unsigned char *pvd = iso_extent(d, 16, COOKED);
    if (!pvd || memcmp(pvd, "\1CD001", 6)) { free(pvd); return 0; }
    int k = 0;
    for (int i = 0; i < 32; i++) l->volume[k++] = (char)pvd[40 + i];
    while (k > 0 && l->volume[k - 1] == ' ') k--;
    l->volume[k] = 0;
    const int ok = iso_walk(d, l, (long)le32(pvd + 156 + 2), (long)le32(pvd + 156 + 10), "", 0);
    free(pvd);
    if (!ok) iso_free(l);
    return ok;
}

static const iso_file *iso_find(const iso_list *l, const char *name)
{
    for (int i = 0; i < l->n; i++) if (!strcasecmp(l->file[i].name, name)) return &l->file[i];
    return NULL;
}

/* ------------------------------------------------------------------------------------------ */
/* a source */

struct os_source {
    int   kind;
    char  path[1024], form[16];
    os_disc *disc;
    os_archive *archive;
    int   version;              /* of an archive: which of its versions this answers as */
    iso_list files;
    char  top[512];             /* on a disc: the folder that holds DATA and GFX, "" the root */
};

static int is_zip(const char *path)
{
    unsigned char head[4] = { 0 };
    FILE *f = fopen(path, "rb");
    const int zip = f && fread(head, 1, 4, f) == 4 && !memcmp(head, "PK\3\4", 4);
    if (f) fclose(f);
    return zip;
}

static os_source *source_open(const char *path, int files, char *why, size_t n)
{
    if (why && n) why[0] = 0;
    os_source *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (snprintf(s->path, sizeof s->path, "%s", path) >= (int)sizeof s->path) { free(s); say(why, n, "The path is too long."); return NULL; }
    int archive = 0;
    if (is_dir(path)) {
        /* a folder with an archive's list in it is that archive unpacked, and read as one (its music too:
           `files` 0); any other is a folder of the game's files */
        s->archive = os_archive_open(path, &archive, why, n);
        if (archive && !s->archive) { free(s); return NULL; }
        if (archive || files) {
            s->kind = archive ? OS_SOURCE_ARCHIVE : OS_SOURCE_FOLDER;
            strcpy(s->form, archive ? "archive" : "folder");
            return s;
        }
    }
    if (file_size(path) < 0) { say(why, n, "\"%s\" is not there.", path); free(s); return NULL; }
    s->archive = os_archive_open(path, &archive, why, n);
    if (archive) {                          /* a zip with an archive's list in it */
        if (!s->archive) { free(s); return NULL; }
        s->kind = OS_SOURCE_ARCHIVE;
        strcpy(s->form, "archive");
        return s;
    }
    if (is_zip(path)) {                  /* a zip of a game's folder: that folder (a disc packed in a zip has none, and goes on below) */
        s->archive = os_archive_open_folder(path, why, n);
        if (s->archive) { s->kind = OS_SOURCE_FOLDER; strcpy(s->form, "zip"); return s; }
        if (why && why[0]) { free(s); return NULL; }
    }
    s->kind = OS_SOURCE_DISC;
    s->disc = os_disc_open(path, files, why, n);
    if (s->disc && files && !iso_read(s->disc, &s->files)) {
        say(why, n, "\"%s\": the list of its files cannot be read.", path);
        os_disc_close(s->disc);
        s->disc = NULL;
    }
    if (!s->disc) { free(s); return NULL; }
    snprintf(s->form, sizeof s->form, "%s", s->disc->form);
    /* the game's folder on the disc: the one nearest the root with DATA and GFX in it */
    int best = -1, depth = 99;
    for (int i = 0; i < s->files.n; i++) {
        const iso_file *f = &s->files.file[i];
        const char *last = strrchr(f->name, '/');
        if (!f->dir || strcmp(last ? last + 1 : f->name, "DATA")) continue;
        char gfx[1024];
        const int head = last ? (int)(last - f->name) : 0;
        snprintf(gfx, sizeof gfx, "%.*s%sGFX", head, f->name, head ? "/" : "");
        const iso_file *g = iso_find(&s->files, gfx);
        int d = 0;
        for (const char *c = f->name; *c; c++) d += *c == '/';
        if (g && g->dir && d < depth && head < (int)sizeof s->top) { best = i; depth = d; }
    }
    if (best >= 0) {
        const char *name = s->files.file[best].name, *last = strrchr(name, '/');
        snprintf(s->top, sizeof s->top, "%.*s", last ? (int)(last - name) : 0, name);
    }
    return s;
}

os_source *os_source_open(const char *path, char *why, size_t n) { return source_open(path, 1, why, n); }
os_source *os_source_open_music(const char *path, char *why, size_t n) { return source_open(path, 0, why, n); }

void os_source_close(os_source *s)
{
    if (!s) return;
    iso_free(&s->files);
    os_disc_close(s->disc);
    os_archive_close(s->archive);
    free(s);
}

int os_source_kind(const os_source *s) { return s->kind; }
const char *os_source_path(const os_source *s) { return s->path; }
const char *os_source_form(const os_source *s) { return s->form; }
const char *os_source_volume(const os_source *s) { return s->kind == OS_SOURCE_DISC ? s->files.volume : ""; }

/* a name below the top, on a disc: its entry */
static const iso_file *disc_file(const os_source *s, const char *name)
{
    char full[1024];
    while (*name == '/') name++;
    if (snprintf(full, sizeof full, "%s%s%s", s->top, s->top[0] && name[0] ? "/" : "", name) >= (int)sizeof full) return NULL;
    size_t len = strlen(full);
    while (len && full[len - 1] == '/') full[--len] = 0;
    return iso_find(&s->files, full);
}

/* a name below a folder, part by part, the letters as the disk has them */
static int folder_file(const os_source *s, const char *name, char *out, size_t n)
{
    char at[1024], part[300];
    if (snprintf(at, sizeof at, "%s", s->path) >= (int)sizeof at) return 0;
    while (*name) {
        while (*name == '/') name++;
        const char *end = strchr(name, '/');
        const size_t len = end ? (size_t)(end - name) : strlen(name);
        if (!len) break;
        if (len >= sizeof part) return 0;
        memcpy(part, name, len); part[len] = 0;
        char next[1024];
        if (!os_source_beside(at, part, next, sizeof next)) return 0;
        strcpy(at, next);
        name += len;
    }
    return snprintf(out, n, "%s", at) < (int)n;
}

int os_source_versions(const os_source *s) { return s->kind == OS_SOURCE_ARCHIVE ? os_archive_versions(s->archive) : 0; }
const char *os_source_version_id(const os_source *s, int i) { return s->archive ? os_archive_version_id(s->archive, i) : ""; }
const char *os_source_version_name(const os_source *s, int i) { return s->archive ? os_archive_version_name(s->archive, i) : ""; }
const char *os_source_version_release(const os_source *s, int i) { return s->archive ? os_archive_version_release(s->archive, i) : ""; }
uint64_t os_source_version_toc(const os_source *s, int i) { return s->archive ? os_archive_version_toc(s->archive, i) : 0; }
int os_source_version(const os_source *s) { return s->version; }

int os_source_version_take(os_source *s, const char *id)
{
    for (int i = 0; s->archive && i < os_archive_versions(s->archive); i++)
        if (!strcmp(os_archive_version_id(s->archive, i), id)) { s->version = i; return 1; }
    return 0;
}

int os_source_is(os_source *s, const char *name)
{
    if (s->archive) return os_archive_is(s->archive, s->version, name);
    if (s->kind == OS_SOURCE_FOLDER) {
        char path[1024];
        if (!folder_file(s, name, path, sizeof path)) return 0;
        return is_dir(path) ? OS_SOURCE_DIR : OS_SOURCE_FILE;
    }
    if (!name[0] || !strcmp(name, "/")) return OS_SOURCE_DIR;
    const iso_file *f = disc_file(s, name);
    return !f ? 0 : f->dir ? OS_SOURCE_DIR : OS_SOURCE_FILE;
}

int os_source_real(os_source *s, const char *name, char *out, size_t n)
{
    return s->kind == OS_SOURCE_FOLDER && !s->archive && folder_file(s, name, out, n);
}

/* the files of a folder of the disk, and of the folders in it; `shown`: the name from the top so far */
static int folder_list(const char *dir, const char *shown, void (*each)(void *ctx, const char *name, long size), void *ctx, int deep)
{
    DIR *d = deep < 8 ? opendir(dir) : NULL;
    struct dirent *e;
    int n = 0;
    while (d && (e = readdir(d)) != NULL) {
        char path[1024], name[600];
        if (e->d_name[0] == '.') continue;
        if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path ||
            snprintf(name, sizeof name, "%s%s%s", shown, shown[0] ? "/" : "", e->d_name) >= (int)sizeof name) continue;
        for (char *c = name; *c; c++) *c = (char)toupper((unsigned char)*c);
        if (is_dir(path)) n += folder_list(path, name, each, ctx, deep + 1);
        else { each(ctx, name, file_size(path)); n++; }
    }
    if (d) closedir(d);
    return n;
}

int os_source_list(os_source *s, const char *folder, void (*each)(void *ctx, const char *name, long size), void *ctx)
{
    int n = 0;
    char upper[600];
    while (*folder == '/') folder++;
    if (snprintf(upper, sizeof upper, "%s", folder) >= (int)sizeof upper) return 0;
    size_t len = strlen(upper);
    while (len && upper[len - 1] == '/') upper[--len] = 0;
    for (char *c = upper; *c; c++) *c = (char)toupper((unsigned char)*c);
    if (s->kind == OS_SOURCE_FOLDER && !s->archive) {
        char path[1024];
        if (!folder_file(s, upper, path, sizeof path) || !is_dir(path)) return 0;
        return folder_list(path, upper, each, ctx, 0);
    }
    if (s->archive) {
        for (int i = 0; i < os_archive_files(s->archive, s->version); i++) {
            long size = 0;
            const char *name = os_archive_file_at(s->archive, s->version, i, &size);
            if (len && (strncasecmp(name, upper, len) || name[len] != '/')) continue;
            char shown[600];
            snprintf(shown, sizeof shown, "%s", name);
            for (char *c = shown; *c; c++) *c = (char)toupper((unsigned char)*c);
            each(ctx, shown, size); n++;
        }
        return n;
    }
    const size_t top = strlen(s->top);
    for (int i = 0; i < s->files.n; i++) {
        const iso_file *f = &s->files.file[i];
        if (f->dir) continue;
        const char *name = f->name;
        if (top) { if (strncmp(name, s->top, top) || name[top] != '/') continue; name += top + 1; }
        if (len && (strncmp(name, upper, len) || name[len] != '/')) continue;
        each(ctx, name, f->size); n++;
    }
    return n;
}

unsigned char *os_source_read(os_source *s, const char *name, long *size)
{
    if (size) *size = 0;
    if (s->archive) return os_archive_read(s->archive, s->version, name, size);
    if (s->kind == OS_SOURCE_FOLDER) {
        char path[1024];
        if (!folder_file(s, name, path, sizeof path)) return NULL;
        FILE *f = fopen(path, "rb");
        if (!f) return NULL;
        fseek(f, 0, SEEK_END);
        const long len = ftell(f);
        fseek(f, 0, SEEK_SET);
        unsigned char *b = len >= 0 ? malloc((size_t)len + 1) : NULL;
        if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
        fclose(f);
        if (b && size) *size = len;
        return b;
    }
    const iso_file *f = disc_file(s, name);
    if (!f || f->dir) return NULL;
    unsigned char *b = iso_extent(s->disc, f->sector, f->size);
    if (b && size) *size = f->size;
    return b;
}

int os_source_tracks(const os_source *s, int *first, int *last)
{
    if (s->archive) return os_archive_tracks(s->archive, s->version, first, last);
    int n = 0, a = 0, b = 0;
    for (int i = 0; s->disc && i < s->disc->ntracks; i++) {
        const os_disc_track *t = &s->disc->track[i];
        if (!t->audio) continue;
        if (!n++) a = t->number;
        b = t->number;
    }
    if (first) *first = a;
    if (last) *last = b;
    return n;
}

uint64_t os_source_toc(const os_source *s)
{
    if (s->archive) return os_archive_version_toc(s->archive, s->version);
    if (!s->disc || !os_source_tracks(s, NULL, NULL)) return 0;
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < s->disc->ntracks; i++) {
        const os_disc_track *t = &s->disc->track[i];
        const uint32_t v[2] = { (uint32_t)t->audio, (uint32_t)t->sectors };
        for (int k = 0; k < 2; k++)
            for (int b = 0; b < 4; b++) { h ^= v[k] >> (8 * b) & 0xff; h *= 1099511628211ull; }
    }
    return h ? h : 1;
}

long os_source_track_frames(const os_source *s, int track)
{
    if (s->archive) return os_archive_track_frames(s->archive, s->version, track);
    const os_disc_track *t = s->disc ? os_disc_track_of(s->disc, track) : NULL;
    return t && t->audio ? t->sectors * FRAMES : 0;
}

long os_source_track_read(os_source *s, int track, long from, int16_t *out, long frames)
{
    if (s->archive) return os_archive_track_read(s->archive, s->version, track, from, out, frames);
    const os_disc_track *t = s->disc ? os_disc_track_of(s->disc, track) : NULL;
    if (!t || !t->audio || from < 0) return 0;
    const long total = t->sectors * FRAMES;
    long done = 0;
    unsigned char sector[RAW];
    while (done < frames && from + done < total) {
        const long at = from + done, in = at % FRAMES;
        long take = FRAMES - in;
        if (take > frames - done) take = frames - done;
        if (!s->disc->sector(s->disc, 1, t, t->start + at / FRAMES, sector)) break;
        for (long i = 0; i < take * 2; i++) {
            const unsigned char *b = sector + (in * 2 + i) * 2;
            out[done * 2 + i] = (int16_t)(b[0] | b[1] << 8);
        }
        done += take;
    }
    return done;
}
