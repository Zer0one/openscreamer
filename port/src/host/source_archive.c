/*
 * source_archive.c - an archive of a game read: its list, its files, its music
 * (source_archive.h has the form).
 *
 * The zip is miniz's to read; a game file comes out of it whole, as from a folder.  The music is
 * FLAC, read with dr_flac (which libchdr brings) straight from its place in the archive -- a
 * member that is stored as it is, which is how the tool writes them, is not read into memory;
 * one that some other program packed again is unpacked first.  One track is open at a time: the
 * one that plays.
 *
 * AN ARCHIVE UNPACKED IS AN ARCHIVE: a folder with the list in it and the members as files
 * (what any unzip makes of one) is read by the same code, a member being a file of the folder
 * in place of a stretch of the zip.  Nothing above this file knows which of the two it is.
 */
#define OS_PORT_IMPL
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "miniz.h"
#include "dr_libs/dr_flac.h"

#include "host/source.h"
#include "host/source_archive.h"

enum { TRACKS = 99 };

typedef struct { char *name; char *member; long size; int index; } a_file;
typedef struct { int number; long frames, lead, kept; char *member; int index; } a_track;
typedef struct {
    char *id, *name, *release, *text;
    uint64_t toc;
    a_file *file; int nfiles, room;
    a_track track[TRACKS]; int ntracks;
} a_version;

/* a member of the zip as a file of its own: where it begins in the archive and how long it is,
   or its bytes unpacked */
typedef struct { FILE *f; uint64_t base, size, at; unsigned char *bytes; int own; } window;

struct os_archive {
    mz_zip_archive zip;
    int zip_open;
    FILE *raw;                  /* the archive again, for the music's own reading */
    char *dir;                  /* an archive unpacked: its folder; a member's number is its place in `member` */
    char **member; int nmembers;
    char *list;                 /* the list's text, cut into the versions' strings */
    char game[32];
    a_version *version; int nversions;
    /* the track that plays */
    drflac *flac; window flac_from; int flac_member; long flac_at;
};

static void say(char *why, size_t n, const char *format, ...)
{
    va_list ap;
    if (!why || !n) return;
    va_start(ap, format);
    vsnprintf(why, n, format, ap);
    va_end(ap);
}

static int seek_to(FILE *f, uint64_t at)
{
#ifdef _WIN32
    return _fseeki64(f, (long long)at, SEEK_SET) == 0;
#else
    return fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
}

/* ---- the list ---- */

/* the next word of a line (the line is cut after it); NULL: none */
static char *word(char **at)
{
    char *p = *at;
    while (*p == ' ') p++;
    if (!*p) return NULL;
    char *w = p;
    while (*p && *p != ' ') p++;
    if (*p) *p++ = 0;
    *at = p;
    return w;
}

static char *copy_of(const char *s)
{
    char *c = malloc(strlen(s) + 1);
    if (c) strcpy(c, s);
    return c;
}

/* a member of an unpacked archive as a file: its path; 0 if the name is none a list may have (it stays in the folder) */
static int member_path(const os_archive *a, const char *name, char *out, size_t n)
{
    if (!name[0] || name[0] == '/' || name[0] == '\\' || strstr(name, "..") || strchr(name, ':')) return 0;
    return snprintf(out, n, "%s/%s", a->dir, name) < (int)n;
}

/* a member's number, by its name; -1: the archive has none of that name */
static int member_of(os_archive *a, const char *name)
{
    if (!a->dir) return mz_zip_reader_locate_file(&a->zip, name, NULL, MZ_ZIP_FLAG_CASE_SENSITIVE);
    char path[1400];
    struct stat st;
    for (int i = 0; i < a->nmembers; i++) if (!strcmp(a->member[i], name)) return i;
    if (!member_path(a, name, path, sizeof path) || stat(path, &st) || !S_ISREG(st.st_mode)) return -1;
    if (!(a->nmembers & 255)) {
        char **more = realloc(a->member, (size_t)(a->nmembers + 256) * sizeof *more);
        if (!more) return -1;
        a->member = more;
    }
    if (!(a->member[a->nmembers] = copy_of(name))) return -1;
    return a->nmembers++;
}

/* a member whole, to be freed; NULL: it cannot be read */
static unsigned char *member_read(os_archive *a, int index, size_t *size)
{
    *size = 0;
    if (!a->dir) return mz_zip_reader_extract_to_heap(&a->zip, (mz_uint)index, size, 0);
    char path[1400];
    if (index < 0 || index >= a->nmembers || !member_path(a, a->member[index], path, sizeof path)) return NULL;
    FILE *f = fopen(path, "rb");
    struct stat st;
    if (!f || fstat(fileno(f), &st) || st.st_size < 0) { if (f) fclose(f); return NULL; }
    unsigned char *b = malloc((size_t)st.st_size + 1);
    if (!b || fread(b, 1, (size_t)st.st_size, f) != (size_t)st.st_size) { free(b); fclose(f); return NULL; }
    fclose(f);
    *size = (size_t)st.st_size;
    return b;
}

static int list_read(os_archive *a, char *text, const char *path, char *why, size_t n)
{
    a_version *v = NULL;
    int line_no = 0;
    char *whole = copy_of(text);            /* (for the versions' lines as they stand) */
    if (!whole) return 0;
    a->list = whole;
    for (char *line = text; line && *line; ) {
        char *end = strchr(line, '\n');
        const size_t from = (size_t)(line - text), upto = end ? (size_t)(end - text) + 1 : strlen(text);
        if (end) *end = 0;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = 0;
        char *at = line, *key = word(&at);
        line_no++;
        if (line_no == 1) {
            if (!key || strcmp(key, "OpenScreamer") || strncmp(at, "archive ", 8)) { say(why, n, "\"%s\": its list does not begin as an archive's.", path); return 0; }
            if (strcmp(at, "archive 1")) { say(why, n, "\"%s\" is an archive of a later form than this program reads (%s).", path, at); return 0; }
        } else if (!key) {
            /* an empty line */
        } else if (!strcmp(key, "game")) {
            const char *g = word(&at);
            snprintf(a->game, sizeof a->game, "%s", g ? g : "");
        } else if (!strcmp(key, "version")) {
            const char *id = word(&at);
            a_version *more = id ? realloc(a->version, (size_t)(a->nversions + 1) * sizeof *more) : NULL;
            if (!more) { say(why, n, "\"%s\": line %d of its list is not sound.", path, line_no); return 0; }
            a->version = more;
            v = &a->version[a->nversions++];
            memset(v, 0, sizeof *v);
            v->id = copy_of(id);
            v->text = whole + from;
            if (a->nversions > 1) whole[from - 1] = 0;          /* (the version before ends here) */
        } else if (!v) {
            say(why, n, "\"%s\": line %d of its list comes before any version.", path, line_no); return 0;
        } else if (!strcmp(key, "name")) {
            while (*at == ' ') at++;
            free(v->name); v->name = copy_of(at);
        } else if (!strcmp(key, "release")) {
            const char *r = word(&at);
            free(v->release); v->release = copy_of(r ? r : "");
        } else if (!strcmp(key, "toc")) {
            const char *t = word(&at);
            v->toc = t ? strtoull(t, NULL, 16) : 0;
        } else if (!strcmp(key, "file")) {
            const char *name = word(&at), *size = word(&at), *member = word(&at);
            const int index = member ? member_of(a, member) : -1;
            if (index < 0) { say(why, n, "\"%s\": \"%s\" of version %s is not in it.", path, name ? name : "a file", v->id); return 0; }
            if (v->nfiles == v->room) {
                const int room = v->room ? v->room * 2 : 128;
                a_file *more = realloc(v->file, (size_t)room * sizeof *more);
                if (!more) return 0;
                v->file = more; v->room = room;
            }
            v->file[v->nfiles++] = (a_file){ copy_of(name), copy_of(member), atol(size), index };
        } else if (!strcmp(key, "track")) {
            const char *number = word(&at), *frames = word(&at), *lead = word(&at), *kept = word(&at), *member = word(&at);
            if (!member || v->ntracks == TRACKS) { say(why, n, "\"%s\": line %d of its list is not sound.", path, line_no); return 0; }
            a_track t = { atoi(number), atol(frames), atol(lead), atol(kept), NULL, -1 };
            if (strcmp(member, "-")) {
                t.index = member_of(a, member);
                t.member = copy_of(member);
                if (t.index < 0) { say(why, n, "\"%s\": track %d of version %s is not in it.", path, t.number, v->id); return 0; }
            } else t.kept = 0;
            if (t.number < 1 || t.frames < 0 || t.lead < 0 || t.kept < 0 || t.lead + t.kept > t.frames) { say(why, n, "\"%s\": line %d of its list is not sound.", path, line_no); return 0; }
            v->track[v->ntracks++] = t;
        }
        /* (a line this program does not know is a later one's: passed over) */
        (void)upto;
        line = end ? end + 1 : NULL;
    }
    if (!a->nversions) { say(why, n, "\"%s\" is an archive with no version of a game in it.", path); return 0; }
    for (int i = 0; i < a->nversions; i++) {
        a_version *x = &a->version[i];
        if (!x->id || !x->id[0]) { say(why, n, "\"%s\": a version of its list has no name to choose it by.", path); return 0; }
        if (!x->name) x->name = copy_of(x->id);
        if (!x->release) x->release = copy_of("");
    }
    return 1;
}

os_archive *os_archive_open(const char *path, int *is_archive, char *why, size_t n)
{
    if (is_archive) *is_archive = 0;
    struct stat st;
    const int folder = !stat(path, &st) && S_ISDIR(st.st_mode);
    FILE *f = folder ? NULL : fopen(path, "rb");
    unsigned char head[4] = { 0 };
    const int zip = f && fread(head, 1, 4, f) == 4 && !memcmp(head, "PK\3\4", 4);
    if (!zip && !folder) { if (f) fclose(f); return NULL; }
    os_archive *a = calloc(1, sizeof *a);
    if (!a) { if (f) fclose(f); return NULL; }
    a->raw = f;
    a->flac_member = -1;
    if (folder) {
        if (!(a->dir = copy_of(path))) { os_archive_close(a); return NULL; }
    } else {
        if (!mz_zip_reader_init_file(&a->zip, path, 0)) { os_archive_close(a); return NULL; }      /* (no zip after all: not ours to speak of) */
        a->zip_open = 1;
    }
    const int index = member_of(a, OS_ARCHIVE_LIST);
    if (index < 0) { os_archive_close(a); return NULL; }
    if (is_archive) *is_archive = 1;
    size_t size = 0;
    char *text = (char *)member_read(a, index, &size);
    char *ended = text ? realloc(text, size + 1) : NULL;
    if (!ended) { free(text); say(why, n, "\"%s\": its list cannot be read.", path); os_archive_close(a); return NULL; }
    ended[size] = 0;
    const int ok = list_read(a, ended, path, why, n);
    free(ended);
    if (!ok) { os_archive_close(a); return NULL; }
    return a;
}

/* where in `name` the folder's own names begin: 0 at the top, -1 not below `top` (`len` letters of it) */
static int below(const char *name, const char *top, size_t len)
{
    if (!len) return 0;
    return !strncasecmp(name, top, len) && name[len] == '/' ? (int)len + 1 : -1;
}

static char *member_name(os_archive *a, mz_uint i, long *size)
{
    mz_zip_archive_file_stat st;
    if (mz_zip_reader_is_file_a_directory(&a->zip, i) || !mz_zip_reader_file_stat(&a->zip, i, &st) || st.m_uncomp_size > 0x7fffffff) return NULL;
    for (char *c = st.m_filename; *c; c++) if (*c == '\\') *c = '/';           /* (some old programs of Windows) */
    *size = (long)st.m_uncomp_size;
    return copy_of(st.m_filename);
}

os_archive *os_archive_open_folder(const char *path, char *why, size_t n)
{
    os_archive *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->flac_member = -1;
    a_version *v = a->version = calloc(1, sizeof *v);
    if (!v || !mz_zip_reader_init_file(&a->zip, path, 0)) { os_archive_close(a); return NULL; }
    a->zip_open = 1;
    a->nversions = 1;
    v->id = copy_of(""); v->name = copy_of(""); v->release = copy_of("");
    const mz_uint members = mz_zip_reader_get_num_files(&a->zip);
    v->file = calloc(members ? members : 1, sizeof *v->file);
    if (!v->file || !v->id || !v->name || !v->release) { os_archive_close(a); return NULL; }
    for (mz_uint i = 0; i < members; i++) {
        a_file f = { NULL, NULL, 0, (int)i };
        if ((f.name = member_name(a, i, &f.size)) != NULL) v->file[v->nfiles++] = f;
    }
    /* the folder: every DATA with a file in it is asked for a GFX beside it */
    char top[512] = "";
    int depth = 99, same = 0;
    for (int i = 0; i < v->nfiles; i++) {
        const char *name = v->file[i].name;
        int d = 0;
        for (const char *p = name; p; p = strchr(p, '/') ? strchr(p, '/') + 1 : NULL, d++) {
            if (strncasecmp(p, "DATA/", 5)) continue;
            const size_t len = p == name ? 0 : (size_t)(p - name) - 1;
            if (d > depth || len >= sizeof top || (d == depth && strlen(top) == len && !strncasecmp(top, name, len))) continue;
            int gfx = 0;
            for (int k = 0; k < v->nfiles && !gfx; k++) {
                const int at = below(v->file[k].name, name, len);
                gfx = at >= 0 && !strncasecmp(v->file[k].name + at, "GFX/", 4);
            }
            if (!gfx) continue;
            same = d == depth ? same + 1 : 1;
            if (d == depth) continue;
            depth = d;
            snprintf(top, sizeof top, "%.*s", (int)len, name);
        }
    }
    if (same > 1) say(why, n, "\"%s\" holds more than one game's folder.", path);
    if (same != 1) { os_archive_close(a); return NULL; }
    int kept = 0;
    for (int i = 0; i < v->nfiles; i++) {
        a_file f = v->file[i];
        const int at = below(f.name, top, strlen(top));
        if (at < 0) { free(f.name); continue; }
        memmove(f.name, f.name + at, strlen(f.name + at) + 1);
        v->file[kept++] = f;
    }
    v->nfiles = kept;
    return a;
}

static void flac_end(os_archive *a)
{
    if (a->flac) drflac_close(a->flac);
    free(a->flac_from.bytes);
    if (a->flac_from.own && a->flac_from.f) fclose(a->flac_from.f);
    a->flac = NULL; a->flac_from.bytes = NULL; a->flac_from.f = NULL; a->flac_from.own = 0; a->flac_member = -1;
}

void os_archive_close(os_archive *a)
{
    if (!a) return;
    flac_end(a);
    for (int i = 0; i < a->nversions; i++) {
        a_version *v = &a->version[i];
        for (int k = 0; k < v->nfiles; k++) { free(v->file[k].name); free(v->file[k].member); }
        for (int k = 0; k < v->ntracks; k++) free(v->track[k].member);
        free(v->file); free(v->id); free(v->name); free(v->release);
    }
    free(a->version);
    free(a->list);
    for (int i = 0; i < a->nmembers; i++) free(a->member[i]);
    free(a->member);
    free(a->dir);
    if (a->zip_open) mz_zip_reader_end(&a->zip);
    if (a->raw) fclose(a->raw);
    free(a);
}

const char *os_archive_game(const os_archive *a) { return a->game; }
int os_archive_versions(const os_archive *a) { return a->nversions; }
static const a_version *version_of(const os_archive *a, int v) { return v >= 0 && v < a->nversions ? &a->version[v] : NULL; }
const char *os_archive_version_id(const os_archive *a, int v) { const a_version *x = version_of(a, v); return x ? x->id : ""; }
const char *os_archive_version_name(const os_archive *a, int v) { const a_version *x = version_of(a, v); return x ? x->name : ""; }
const char *os_archive_version_release(const os_archive *a, int v) { const a_version *x = version_of(a, v); return x ? x->release : ""; }
uint64_t os_archive_version_toc(const os_archive *a, int v) { const a_version *x = version_of(a, v); return x ? x->toc : 0; }
const char *os_archive_version_text(const os_archive *a, int v) { const a_version *x = version_of(a, v); return x ? x->text : ""; }

/* ---- the files ---- */

static const a_file *file_of(const a_version *v, const char *name)
{
    while (*name == '/') name++;
    for (int i = 0; i < v->nfiles; i++) if (!strcasecmp(v->file[i].name, name)) return &v->file[i];
    return NULL;
}

int os_archive_is(const os_archive *a, int v, const char *name)
{
    const a_version *x = version_of(a, v);
    if (!x) return 0;
    while (*name == '/') name++;
    size_t len = strlen(name);
    while (len && name[len - 1] == '/') len--;
    if (!len) return OS_SOURCE_DIR;
    for (int i = 0; i < x->nfiles; i++) {
        const char *f = x->file[i].name;
        if (strncasecmp(f, name, len)) continue;
        if (!f[len]) return OS_SOURCE_FILE;
        if (f[len] == '/') return OS_SOURCE_DIR;
    }
    return 0;
}

unsigned char *os_archive_read(os_archive *a, int v, const char *name, long *size)
{
    const a_version *x = version_of(a, v);
    const a_file *f = x ? file_of(x, name) : NULL;
    if (size) *size = 0;
    if (!f) return NULL;
    size_t got = 0;
    unsigned char *b = member_read(a, f->index, &got);
    if (!b) return NULL;
    if (size) *size = (long)got;
    return b;
}

int os_archive_files(const os_archive *a, int v) { const a_version *x = version_of(a, v); return x ? x->nfiles : 0; }

const char *os_archive_file_at(const os_archive *a, int v, int i, long *size)
{
    const a_version *x = version_of(a, v);
    if (!x || i < 0 || i >= x->nfiles) return NULL;
    if (size) *size = x->file[i].size;
    return x->file[i].name;
}

/* ---- the music ---- */

static const a_track *track_of(const os_archive *a, int v, int number)
{
    const a_version *x = version_of(a, v);
    for (int i = 0; x && i < x->ntracks; i++) if (x->track[i].number == number) return &x->track[i];
    return NULL;
}

int os_archive_tracks(const os_archive *a, int v, int *first, int *last)
{
    const a_version *x = version_of(a, v);
    int lo = 0, hi = 0;
    for (int i = 0; x && i < x->ntracks; i++) {
        if (!lo || x->track[i].number < lo) lo = x->track[i].number;
        if (x->track[i].number > hi) hi = x->track[i].number;
    }
    if (first) *first = lo;
    if (last) *last = hi;
    return x ? x->ntracks : 0;
}

long os_archive_track_frames(const os_archive *a, int v, int track)
{
    const a_track *t = track_of(a, v, track);
    return t ? t->frames : 0;
}

static size_t window_read(void *user, void *out, size_t n)
{
    window *w = user;
    if (w->at >= w->size) return 0;
    if (n > w->size - w->at) n = (size_t)(w->size - w->at);
    if (w->bytes) memcpy(out, w->bytes + w->at, n);
    else if (!seek_to(w->f, w->base + w->at) || fread(out, 1, n, w->f) != n) return 0;
    w->at += n;
    return n;
}

static drflac_bool32 window_seek(void *user, int offset, drflac_seek_origin origin)
{
    window *w = user;
    const int64_t to = (origin == DRFLAC_SEEK_SET ? 0 : origin == DRFLAC_SEEK_CUR ? (int64_t)w->at : (int64_t)w->size) + offset;
    if (to < 0 || (uint64_t)to > w->size) return DRFLAC_FALSE;
    w->at = (uint64_t)to;
    return DRFLAC_TRUE;
}

static drflac_bool32 window_tell(void *user, drflac_int64 *at)
{
    *at = (drflac_int64)((window *)user)->at;
    return DRFLAC_TRUE;
}

/* the track's FLAC opened for reading: 1, or 0 */
static int flac_begin(os_archive *a, const a_track *t)
{
    if (a->flac && a->flac_member == t->index) return 1;
    flac_end(a);
    window *w = &a->flac_from;
    memset(w, 0, sizeof *w);
    mz_zip_archive_file_stat st;
    memset(&st, 0, sizeof st);
    if (a->dir) {                           /* an archive unpacked: the member is a file */
        char path[1400];
        struct stat is;
        if (t->index < 0 || t->index >= a->nmembers || !member_path(a, a->member[t->index], path, sizeof path)) return 0;
        w->f = fopen(path, "rb");
        if (!w->f) return 0;
        w->own = 1;
        if (fstat(fileno(w->f), &is) || is.st_size < 0) { flac_end(a); return 0; }
        w->size = (uint64_t)is.st_size;
    } else if (!mz_zip_reader_file_stat(&a->zip, (mz_uint)t->index, &st)) return 0;
    else if (st.m_method == 0) {                 /* stored as it is: read where it lies, after its own header */
        unsigned char head[30];
        if (!seek_to(a->raw, st.m_local_header_ofs) || fread(head, 1, 30, a->raw) != 30 || memcmp(head, "PK\3\4", 4)) return 0;
        w->f = a->raw;
        w->base = st.m_local_header_ofs + 30 + (head[26] | (unsigned)head[27] << 8) + (head[28] | (unsigned)head[29] << 8);
        w->size = st.m_uncomp_size;
    } else {
        size_t got = 0;
        w->bytes = mz_zip_reader_extract_to_heap(&a->zip, (mz_uint)t->index, &got, 0);
        if (!w->bytes) return 0;
        w->size = got;
    }
    a->flac = drflac_open(window_read, window_seek, window_tell, w, NULL);
    if (!a->flac || a->flac->channels != 2 || a->flac->sampleRate != 44100) { flac_end(a); return 0; }
    a->flac_member = t->index;
    a->flac_at = 0;
    return 1;
}

long os_archive_track_read(os_archive *a, int v, int track, long from, int16_t *out, long frames)
{
    const a_track *t = track_of(a, v, track);
    if (!t || from < 0) return 0;
    long done = 0;
    while (done < frames && from + done < t->frames) {
        const long at = from + done;
        long take = frames - done;
        if (take > t->frames - at) take = t->frames - at;
        if (at < t->lead || at >= t->lead + t->kept) {              /* the silence before the sound, and after it */
            const long until = at < t->lead ? t->lead : t->frames;
            if (take > until - at) take = until - at;
            memset(out + done * 2, 0, (size_t)take * 4);
        } else {
            if (take > t->lead + t->kept - at) take = t->lead + t->kept - at;
            if (!flac_begin(a, t)) break;
            if (a->flac_at != at - t->lead && !drflac_seek_to_pcm_frame(a->flac, (drflac_uint64)(at - t->lead))) { flac_end(a); break; }
            const long got = (long)drflac_read_pcm_frames_s16(a->flac, (drflac_uint64)take, out + done * 2);
            a->flac_at = at - t->lead + got;
            if (got != take) { done += got; break; }
        }
        done += take;
    }
    return done;
}
