#define OS_PORT_IMPL
#define _GNU_SOURCE
#include "os_version.h"
#include "host/host.h"
#include "host/port.h"
#include "host/source.h"
#include "host/music_disc.h"
#include "host/content_look.h"
#include "engine/engine.h"
#include "engine/releases.h"
#include "common/glide/render_3dfx.h"
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <strings.h>
#include <errno.h>
#include <limits.h>
#ifdef __APPLE__
#include <mach-o/getsect.h>
#include <mach-o/dyld.h>
#include <sys/mman.h>
extern const struct mach_header_64 __dso_handle;
#endif
#ifdef _WIN32
/*
 * WINDOWS (MinGW-w64; tools/release_windows.sh).  What differs is all in this
 * file:
 *   - a stream over a container's bytes: Linux has fopencookie; here the bytes
 *     go to a temporary file that deletes itself when it is closed;
 *   - the ends of the program's own statics, for putting them back between
 *     its parts: the names MinGW's linker gives them.  SDL is a DLL, so its
 *     statics are not among them;
 *   - where the program is, where settings go (%APPDATA%\openscreamer), the
 *     environment, mkdir;
 *   - files are opened as they are (no translation of line ends), as on Linux;
 *   - there is no console: what the program prints goes to the terminal it
 *     was started from, or else to openscreamer.log in the settings folder.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <direct.h>
#undef mkdir
#define mkdir(path, mode) _mkdir(path)
#define setenv(name, value, overwrite) _putenv_s(name, value)
#define unsetenv(name) _putenv_s(name, "")
#endif

/* a block the port allocated: on a list, so that all of them can be let go at once */
typedef struct block { struct block *prev, *next; size_t size; uint64_t magic; } block;
#define MAGIC 0x4f53626c6f636b21ull

#define PACKS 6          /* containers kept in memory at once */
#define SOURCES 4        /* sources kept open at once (source_get) */
#define CHOICES 16       /* versions of a game that can be found (os_game_versions) */

/* everything that must outlive os_state_restore() lives in this one block */
typedef struct kept { struct kept *next; void *memory; size_t size; } kept;     /* what os_keep_calloc gave */

typedef struct {
    char   data[768], home[768];
    int    dev, argc, has_next, next_argc;
    char  *argv[16];
    char   next_store[3][768];
    char  *next_argv[4];
    block *blocks;
    kept  *kept;
#ifdef __APPLE__
    /* Only this image's game state; never dyld bindings or another library. */
    struct { unsigned char *at, *copy; size_t len; } sections[3];
#else
    unsigned char *data_copy;           /* the program's initialised statics as they were */
    size_t data_len;
    size_t *bss_at; uintptr_t *bss_val; size_t bss_n;   /* the few non-zero words of the rest */
#endif
    unsigned once[4];
    uint64_t content;                   /* os_content_identity */
    /* the release these files are (engine/releases.h): the row, or the nearest one when no row
       knows them; the name of its folder; where it keeps its files ("": in `home`, files unpacked) */
    const os_release *release;
    int    release_known;
    const struct os_pressing *pressing;     /* read from an image whose tracks are a known disc's: which (else NULL) */
    char   release_id[48], release_dir[832];
    char   version[48];             /* of an archive: the version asked for (-version); "": its first */
    int    version_missing;         /* ... and the archive in hand has none of that name */
    int writes_held;            /* a saved state is being loaded: no file is opened for writing */
    unsigned parts;                     /* how often the program's data was put back: which part of the run this is */
    struct { unsigned char *was[3], *mark[3]; unsigned part; int on; } changes;     /* os_image_changes */
    void  *slot[32];
    /* the game's own containers, read as they are (see packed_open) */
    int    packed;                      /* the data directory is a copy of the GAME, with its DATA and GFX folders */
    int    game;                        /* 1 = Screamer, 2 = Screamer 2 */
    int colors, renderer, backend, backend_cli, backend_selected;               /* persistent selection; no frontend types */
    int    colors_may_fall;             /* (os_select_game_fit: colors_fit) */
    os_options options;                 /* the root of the options' table (engine/options.h) */
    int    both;                        /* there is a choice to make and none was asked for: more games than one were
                                           found, or more versions than one of a game (the launcher's) */
    char   found[4][800];
    /* THE VERSIONS OF A GAME THAT WERE FOUND (os_game_versions): its folder, each version of the archive of its
       versions, a disc image the player opened -- where it is, which version of an archive, and what it is called */
    os_version_found choice[4][CHOICES];
    int    nchoice[4], chosen[4];
    char   other[800];                  /* (then the other game's folder: os_select_game) */
    /* where the game's files are (host/source.h): the source of `data`, whether it has an ANIMS
       folder, and the sources open (source_get) */
    os_drive drive;                     /* the disc the music comes from, when another was put in (host/music_disc.h) */
    os_source *src;
    int    src_mine, has_anims;
    struct { char path[800]; os_source *source; unsigned stamp; } source[SOURCES];
    unsigned source_clock;
    struct pack { char name[16]; unsigned char *bytes; long len, dir; int nent; unsigned stamp; } pack[PACKS];
    unsigned pack_clock;
} keep;
static keep *K;

/* the program's own writable statics: GNU ld gives their ends these names */
#if   defined(_WIN32)
extern char __data_start__[], __data_end__[], __bss_start__[], __bss_end__[];
#define __data_start __data_start__
#define _edata       __data_end__
#define __bss_start  __bss_start__
#define _end         __bss_end__
#elif !defined(__APPLE__)
extern char __data_start[], _edata[], __bss_start[], _end[];
#endif

static int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

/* two names of one folder (a system that does not tell capitals apart has "screamer" and "Screamer" for one) */
int os_same_place(const char *a, const char *b)
{
    struct stat x, y;
    return a[0] && b[0] && stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

static int is_file(const char *dir, const char *name)
{
    char p[1024];
    struct stat st;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    return stat(p, &st) == 0;
}

/*
 * THE GAME'S CONTAINERS, READ DIRECTLY.
 *
 * The port's code asks for "build/dec/<CONTAINER>/<FILE>" -- the layout the
 * unpacking tool makes (tools/extract.sh).  When the data directory is a copy
 * of the game itself, that same name is answered straight out of
 * DATA/<CONTAINER>.DAT or GFX/<CONTAINER>.DAT, so nothing has to be unpacked
 * first.  A container (see tools/dat_container.py, and CLAUDE.md):
 *     [ file data ][ directory: 32-byte records ][ uint32 directory size ]
 *     record: 16-byte name XOR 0x3A (0x3A ends it), offset, stored size,
 *             real size, flags (bit 1 selects LZW, bit 0 selects text handling in DOS)
 * and the LZW is the game's own (0x4d120...): codes of 9 to 12 bits, lowest
 * bit first, 256 = start again, 257 = end, first free code 258, one more bit
 * when the next free code reaches 512 / 1024 / 2048.
 */
static uint32_t le32(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }



/*
 * WHERE A GAME'S FILES ARE (host/source.h): a folder, or a disc's image.  A source stays open
 * while the program runs -- the few it was asked for; the one longest unused goes when another
 * is wanted, never the one of the game in hand -- because opening one may be work.  Before the
 * start there is nowhere to keep one (os_look): then it is opened for the question, *mine says
 * so, and source_done closes it.
 */
static os_source *source_get(const char *path, int *mine)
{
    if (mine) *mine = 0;
    if (!K) { if (mine) *mine = 1; return mine ? os_source_open(path, NULL, 0) : NULL; }
    int use = -1;
    for (int i = 0; i < SOURCES; i++)
        if (K->source[i].source && !strcmp(K->source[i].path, path)) { K->source[i].stamp = ++K->source_clock; return K->source[i].source; }
    if (strlen(path) >= sizeof K->source[0].path) return NULL;
    os_source *s = os_source_open(path, NULL, 0);
    if (!s) return NULL;
    for (int i = 0; i < SOURCES; i++) {
        if (!K->source[i].source) { use = i; break; }
        if (K->source[i].source != K->src && (use < 0 || K->source[i].stamp < K->source[use].stamp)) use = i;
    }
    if (K->source[use].source) os_source_close(K->source[use].source);
    strcpy(K->source[use].path, path);
    K->source[use].source = s; K->source[use].stamp = ++K->source_clock;
    return s;
}

static void source_done(os_source *s, int mine) { if (s && mine) os_source_close(s); }

static struct pack *pack_get(const char *name)
{
    struct pack *use = NULL;
    for (int i = 0; i < PACKS; i++) {
        struct pack *p = &K->pack[i];
        if (p->bytes && !strcasecmp(p->name, name)) { p->stamp = ++K->pack_clock; return p; }
    }
    for (int i = 0; i < PACKS; i++) {               /* an empty place, else the one longest unused */
        struct pack *p = &K->pack[i];
        if (!p->bytes) { use = p; break; }
        if (!use || p->stamp < use->stamp) use = p;
    }
    /* DATA's, else GFX's, else ANIMS's: the first folder that has it */
    static const char *const in[] = { "DATA", "GFX", "ANIMS" };
    char file[40] = "";
    int found = 0;
    for (int i = 0; K->src && i < (K->has_anims ? 3 : 2) && !found; i++) {
        snprintf(file, sizeof file, "%s/%.15s.DAT", in[i], name);
        found = os_source_is(K->src, file) != 0;
    }
    long len = 0;
    unsigned char *b = found ? os_source_read(K->src, file, &len) : NULL;
    if (!b || len < 36) { free(b); return NULL; }
    long dsize = (long)le32(b + len - 4);
    if (dsize <= 0 || dsize % 32 || dsize > len - 4) { free(b); return NULL; }
    free(use->bytes);
    use->bytes = NULL;
    snprintf(use->name, sizeof use->name, "%.15s", name);
    use->bytes = b; use->len = len; use->dir = len - 4 - dsize; use->nent = (int)(dsize / 32);
    use->stamp = ++K->pack_clock;
    return use;
}

/* a file out of a container, held in memory and read like any other file */
#ifndef _WIN32
typedef struct { unsigned char *bytes; long len, at; } membuf;

#ifdef __APPLE__
static int mem_read(void *c, char *out, int n)
#else
static ssize_t mem_read(void *c, char *out, size_t n)
#endif
{
    membuf *m = c;
    long left = m->len - m->at;
    if (left <= 0) return 0;
    size_t count = (size_t)n;
    if (count > (size_t)left) count = (size_t)left;
    memcpy(out, m->bytes + m->at, count);
    m->at += (long)count;
    return count;
}

#ifdef __APPLE__
static fpos_t mem_seek(void *c, fpos_t pos, int whence)
#else
static int mem_seek(void *c, off64_t *pos, int whence)
#endif
{
    membuf *m = c;
#ifdef __APPLE__
    long offset = (long)pos;
#else
    long offset = (long)*pos;
#endif
    long base;
    switch (whence) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = m->at; break;
    case SEEK_END: base = m->len; break;
    default: errno = EINVAL; return -1;
    }
    if ((offset > 0 && base > LONG_MAX - offset) ||
        (offset < 0 && offset < -base)) { errno = EINVAL; return -1; }
    long to = base + offset;
    m->at = to;
#ifdef __APPLE__
    return (fpos_t)to;
#else
    *pos = to;
    return 0;
#endif
}

static int mem_close(void *c)
{
    membuf *m = c;
    free(m->bytes);
    free(m);
    return 0;
}

#endif

/* Bytes held in memory as a stream to read: they are the stream's from here on, and go when it
   is closed (or now, if it cannot be made). */
static FILE *bytes_stream(unsigned char *buf, long real)
{
#ifdef _WIN32
    /* WINDOWS: the bytes in a temporary file ("T": kept in memory if
       it can be; "D": gone when it is closed) */
    char dir[MAX_PATH], name[MAX_PATH];
    FILE *f = NULL;
    if (GetTempPathA(sizeof dir, dir) && GetTempFileNameA(dir, "osc", 0, name)) f = fopen(name, "w+bTD");
    if (f && (fwrite(buf, 1, (size_t)real, f) != (size_t)real || fflush(f) != 0)) { fclose(f); f = NULL; }
    if (f) rewind(f);
    free(buf);
    return f;
#else
    /* a stream over the bytes, which go when it is closed (mem_close) */
    membuf *m = malloc(sizeof *m);
    if (!m) { free(buf); return NULL; }
    m->bytes = buf; m->len = real; m->at = 0;
#ifdef __APPLE__
    FILE *f = funopen(m, mem_read, NULL, mem_seek, mem_close);
#else
    static const cookie_io_functions_t io = { mem_read, NULL, mem_seek, mem_close };
    FILE *f = fopencookie(m, "rb", io);
#endif
    if (!f) { free(buf); free(m); }
    return f;
#endif
}

/* "<CONTAINER>/<FILE>" out of the game's containers, as a stream to read; NULL if it is not there */
static FILE *packed_open(const char *rel)
{
    char cname[16];
    const char *slash = strchr(rel, '/');
    if (!slash || slash == rel || slash - rel >= (long)sizeof cname || !slash[1]) return NULL;
    memcpy(cname, rel, (size_t)(slash - rel));
    cname[slash - rel] = 0;
    struct pack *p = pack_get(cname);
    if (!p) return NULL;
    for (int i = 0; i < p->nent; i++) {
        const unsigned char *r = p->bytes + p->dir + 32L * i;
        char nm[17];
        int k = 0;
        while (k < 16 && r[k] != 0x3a) { nm[k] = (char)(r[k] ^ 0x3a); k++; }
        nm[k] = 0;
        if (!k) break;
        if (strcasecmp(nm, slash + 1)) continue;
        long off = (long)le32(r + 16), stored = (long)le32(r + 20), real = (long)le32(r + 24);
        uint32_t method = le32(r + 28);
        if (off < 0 || stored < 0 || off + stored > p->dir || real < 0 || real > (64L << 20)) return NULL;
        unsigned char *buf = malloc((size_t)real + 1);
        if (!buf) return NULL;
        long got = (method & 2) ? os_lzw_decode(p->bytes + off, stored, buf, real)
                          : (memcpy(buf, p->bytes + off, (size_t)(stored < real ? stored : real)), stored < real ? stored : real);
        if (got != real) {
            fprintf(stderr, "openscreamer: %s is damaged in the game's files (%ld of %ld bytes)\n", rel, got, real);
            free(buf);
            return NULL;
        }
        if (os_option("OS_PACKDUMP")) {             /* testing: write what was read out of the container */
            char dn[900], fn[1000];
            snprintf(dn, sizeof dn, "%s/%s", os_option("OS_PACKDUMP"), cname);
            mkdir(dn, 0755);
            snprintf(fn, sizeof fn, "%s/%s", dn, nm);
            FILE *o = fopen(fn, "wb");
            if (o) { fwrite(buf, 1, (size_t)real, o); fclose(o); }
        }
        return bytes_stream(buf, real);
    }
    return NULL;
}

/* IS THE GAME ALL THERE?  Asked when the program starts, and when another game is chosen: the
   look itself is host/content_look.c's. */
/* the game itself (its DATA and GFX folders, whatever their letters' case), or files unpacked
   from it? */
static void game_dirs_in(keep *k, os_source *src)
{
    k->src = src;
    k->packed = src && os_source_is(src, "DATA") == OS_SOURCE_DIR && os_source_is(src, "GFX") == OS_SOURCE_DIR;
    k->has_anims = k->packed && os_source_is(src, "ANIMS") == OS_SOURCE_DIR;
}

/* The game's source taken in hand.  Of an archive (host/source.h) the version that was asked
   for, or its first in the table's order (engine/releases.c), whatever order it was packed in: a version asked for that it has not is no reason to take another, and
   game_check says so. */
static void game_dirs(void)
{
    K->src = NULL;
    os_source *s = source_get(K->data, NULL);
    K->version_missing = s && os_source_kind(s) == OS_SOURCE_ARCHIVE && K->version[0] && !os_source_version_take(s, K->version);
    if (s && os_source_kind(s) == OS_SOURCE_ARCHIVE && !K->version[0]) {
        const int game = os_content_game(s);
        int first = 0;
        for (int v = 1; v < os_source_versions(s); v++)
            if (os_version_rank(game, os_source_version_id(s, v)) < os_version_rank(game, os_source_version_id(s, first))) first = v;
        os_source_version_take(s, os_source_version_id(s, first));
    }
    game_dirs_in(K, s);
}


/*
 * WHAT A GAME'S FILES ARE is the engine's to say (os_content, engine/engine.h): whoever knows
 * the engines tells this file before the start (main.c), so that it needs none of them.  A game
 * nobody spoke for is not checked.  (Told before os_state_save, so the restore keeps it.)
 */
static const os_content *g_content[OS_GAME_RALLY + 1];
void os_content_tell(int game, const struct os_content *files)
{
    if (game >= 1 && game <= OS_GAME_RALLY) g_content[game] = files;
}

typedef os_content_state content_state;

static void content_scan(const keep *k, const os_content *content, int second, int whole_too, content_state *s)
{
    const os_content_where w = { k->src, k->data, k->game, k->packed, k->has_anims };
    os_content_scan(&w, content, second, whole_too, s);
}

/*
 * WHICH RELEASE THE FILES ARE (engine/releases.h), found from the sums the check just took, and
 * told at every start: by name when a row knows the files; else with the nearest release, by
 * whose rules the game then goes, and the row to add.
 *
 * WHAT A RELEASE KEEPS -- best times, leagues, ghosts, replays, the games' own settings files --
 * is in a folder of its own in the home directory: they only hold on the files they were made
 * with.  The folder is named by the disc's version where the disc is known (an image, an
 * archive), so that two discs of one release keep theirs apart too; by the release for a folder
 * of files, which no disc is known of.  The port's settings (openscreamer.cfg), the launcher's and the
 * music folders stay in the home directory itself, for every release.
 *
 * FILES KEPT BEFORE RELEASES WERE TOLD APART lie in the home directory itself.  The first release
 * of a game that is started there takes a COPY of them -- they were made with the one copy of the
 * game its owner had -- and openscreamer.releases notes which release that was, so that no other
 * release of the game takes them too.  The old files are left as they are.
 */
static int old_file_of(int game, const char *name)
{
    if (strstr(name, ".tmp")) return 0;
    if (game == OS_GAME_RALLY)
        return !strncmp(name, "openscreamer.rally.", 19) && strcmp(name, "openscreamer.rally.cfg") && strcmp(name, "openscreamer.rally.music");
    if (game == OS_GAME_SCREAMER2) return !strncmp(name, "openscreamer.s2", 15) || !strcmp(name, "openscreamer.ghosts");
    return !strcmp(name, "openscreamer.records") || !strcmp(name, "openscreamer.champ") || !strcmp(name, "openscreamer.replays") ||
           !strcmp(name, "openscreamer.ghosts");
}

/* (the two older games' ghosts share a folder: Screamer 2's are the files named s2attack) */
static int old_ghost_of(int game, const char *name)
{
    const int second = !strncasecmp(name, "s2attack", 8);
    return game == OS_GAME_SCREAMER2 ? second : !second;
}

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    char piece[16384];
    size_t n;
    int ok = out != NULL;
    while (ok && (n = fread(piece, 1, sizeof piece, in)) > 0) ok = fwrite(piece, 1, n, out) == n;
    if (in) fclose(in);
    if (out && fclose(out)) ok = 0;
    return ok;
}

/* a folder with all that is in it (folders too, a few deep), but temporary files; `ghosts` 1: of
   the two older games' shared folder only this game's.  How many files */
static int copy_folder(int game, const char *from, const char *to, int ghosts, int deep)
{
    int copied = 0, made = 0;
    DIR *in = opendir(from);
    struct dirent *f;
    while (in && (f = readdir(in))) {
        char a[1400], b[1400];
        if (f->d_name[0] == '.' || strstr(f->d_name, ".tmp") || (ghosts && !old_ghost_of(game, f->d_name))) continue;
        if (snprintf(a, sizeof a, "%s/%s", from, f->d_name) >= (int)sizeof a || snprintf(b, sizeof b, "%s/%s", to, f->d_name) >= (int)sizeof b) continue;
        if (!made) { mkdir(to, 0755); made = 1; }
        if (!is_dir(a)) copied += copy_file(a, b);
        else if (deep < 4) copied += copy_folder(game, a, b, 0, deep + 1);
    }
    if (in) closedir(in);
    return copied;
}

/* what `game` kept in `home` itself, copied into `to`: how many files */
static int old_files_copy(int game, const char *home, const char *to)
{
    int copied = 0;
    DIR *d = opendir(home);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char from[1100], into[1100];
        if (!old_file_of(game, e->d_name)) continue;
        snprintf(from, sizeof from, "%s/%s", home, e->d_name);
        snprintf(into, sizeof into, "%s/%s", to, e->d_name);
        if (!is_dir(from)) copied += copy_file(from, into);
        else copied += copy_folder(game, from, into, !strcmp(e->d_name, "openscreamer.ghosts"), 0);
    }
    if (d) closedir(d);
    return copied;
}

static void release_folder(void)
{
    char notes[900], line[160];
    snprintf(K->release_dir, sizeof K->release_dir, "%s/%s", K->home, K->release_id);
    if (is_dir(K->release_dir)) return;
    mkdir(K->release_dir, 0755);
    snprintf(notes, sizeof notes, "%s/openscreamer.releases", K->home);
    FILE *f = fopen(notes, "r");
    int taken = 0;
    const size_t slug = strlen(os_content_slug(K->game));
    while (f && fgets(line, sizeof line, f)) taken |= !strncmp(line, os_content_slug(K->game), slug) && line[slug] == ' ';
    if (f) fclose(f);
    if (taken) return;
    const int copied = old_files_copy(K->game, K->home, K->release_dir);
    f = fopen(notes, "a");
    if (f) { fprintf(f, "%s %s\n", os_content_slug(K->game), K->release_id); fclose(f); }
    if (copied) printf("%d file%s %s kept in \"%s\" before releases were told apart %s copied to \"%s\"; the old one%s stay%s.\n",
                       copied, copied == 1 ? "" : "s", os_content_name(K->game), K->home, copied == 1 ? "was" : "were", K->release_dir,
                       copied == 1 ? "" : "s", copied == 1 ? "s" : "");
}

/* which disc of a release a source is (engine/releases.h): an archive says the version; an image has its tracks,
   and the file that tells two discs with the same tracks apart; a folder may have that file */
static const os_pressing *pressing_find(const os_release *release, os_source *src)
{
    const os_pressing *found = NULL;
    if (!src) return NULL;
    const uint64_t toc = os_source_toc(src);
    if (os_source_kind(src) == OS_SOURCE_ARCHIVE) found = os_pressing_version(release, os_source_version_id(src, os_source_version(src)));
    if (!found) {
        const char *file = os_pressing_file(release, toc), *name = file && strrchr(file, '/') ? strrchr(file, '/') + 1 : file;
        long n = 0;
        unsigned char *b = file ? os_source_read(src, file, &n) : NULL;
        if (file && !b && !toc) b = os_source_read(src, name, &n);         /* (a folder: the file may lie beside DATA and GFX) */
        found = os_pressing_of(release, toc, b ? os_content_sum((uint64_t)n, b, (size_t)n) : 0);
        (free)(b);
    }
    return found;
}

static void release_take(const content_state *s)
{
    static const char *const letters[] = { "", "s1", "s2", "sr" };
    K->release = NULL; K->release_known = 0; K->release_id[0] = 0; K->release_dir[0] = 0; K->pressing = NULL;
    if (!K->packed) return;                 /* (files unpacked for the tools: no sum, no release) */
    K->release = os_release_of(K->game, K->content);
    K->release_known = K->release != NULL;
    if (K->release_known) {
        printf("Release: %s (%s; on the disc%s %s)\n", K->release->name, K->release->id, strchr(K->release->discs, ';') ? "s" : "", K->release->discs);
        const uint64_t toc = K->src ? os_source_toc(K->src) : 0;
        K->pressing = pressing_find(K->release, K->src);
        /* what it keeps is the version's: two discs of a release keep theirs apart; a folder no disc is known of, the release's */
        snprintf(K->release_id, sizeof K->release_id, "%s", K->pressing ? K->pressing->version : K->release->id);
        if (K->pressing) printf("Disc: %s (%s)\n", K->pressing->discs, K->pressing->version);
        else if (toc) printf("Disc: NOT A KNOWN ONE of this release: its files are the release's, its tracks no known disc's (another cut of the music?).\n"
                             "  the row for engine/releases.c:  { \"%s\", 0x%016llxull, \"VERSION\", \"NAME\", \"DISC\" },\n", K->release->id, (unsigned long long)toc);
    } else {
        int same = 0, of = 0;
        const char *const *t = os_release_telling(K->game);
        K->release = os_release_nearest(K->game, s->telling, &same, &of);
        snprintf(K->release_id, sizeof K->release_id, "%s-unknown-%016llx", letters[K->game], (unsigned long long)K->content);
        if (K->release) printf("Release: NOT A KNOWN ONE. Its files are nearest to %s (%d of the %d containers that tell releases apart are the same): "
                               "the game goes by that release's rules.\n", K->release->name, same, of);
        else printf("Release: NOT A KNOWN ONE, and no release of %s is known.\n", os_content_name(K->game));
        printf("  the row for engine/releases.c:  { %d, \"%s-NAME\", \"NAME\", \"DISCS\", \"LANGUAGE\", 0, 0x%016llxull, {", K->game, letters[K->game],
               (unsigned long long)K->content);
        for (int i = 0; t && t[i]; i++) printf("%s 0x%016llxull", i ? "," : "", (unsigned long long)s->telling[i]);
        printf(" } },\n");
    }
    fflush(stdout);
    release_folder();
}

const os_release *os_release_now(int *known) { if (known) *known = K ? K->release_known : 0; return K ? K->release : NULL; }
const os_pressing *os_pressing_now(void) { return K ? K->pressing : NULL; }
const char *os_release_dir(void) { return K ? (K->release_dir[0] ? K->release_dir : K->home) : "."; }

/* version i of an archive, by the table's name for it: the archive's list has the name of the day it was made */
static const char *packed_version_name(int game, const os_source *s, int i)
{
    const char *name = os_version_name(game, os_source_version_id(s, i));
    return name ? name : os_source_version_name(s, i);
}

/* 3Dfx and 65K colours are the launcher's first choice, and a version may have no files for them: then
   the best it has is drawn, and the player is told.  (Asked for by name, -renderer or -colors, they
   are needed: the check below fails.) */
static void colors_fit(const os_content *content)
{
    content_state s = { .hi = 1 };
    if (!K->colors || (K->game != OS_GAME_SCREAMER2 && K->game != OS_GAME_RALLY)) return;
    content_scan(K, content, content->second_set != 0, 1, &s);
    const int colors = !content->second_set || !s.nbad;     /* (Rally lists both sets as the game) */
    if (K->renderer && (!colors || !s.hi)) { K->renderer = 0; host_notice(OS_NOTICE_NO_3DFX); }
    else if (!colors) host_notice(OS_NOTICE_NO_65K);
    K->colors = colors;
}

/* are the game's files all there and whole?  What it finds is printed; 0: not, and the player was told */
static int game_check(void)
{
    content_state s = { .hi = 1 };
    const os_content *content = g_content[K->game];
    if (content && K->colors_may_fall) colors_fit(content);
    K->release = NULL; K->release_known = 0; K->release_id[0] = 0; K->release_dir[0] = 0; K->pressing = NULL;      /* (not the last game's) */
    if (!content) return 1;
    printf("OpenScreamer %s\n", OS_VERSION);
    printf("Checking %s data in %s ... ", os_content_name(K->game), K->data);
    fflush(stdout);
    if (K->version_missing) {
        char text[1400];
        int at = snprintf(text, sizeof text, "openscreamer: the archive \"%s\" has no version \"%s\". It has:", K->data, K->version);
        for (int i = 0; i < os_source_versions(K->src) && at < (int)sizeof text - 120; i++)
            at += snprintf(text + at, sizeof text - (size_t)at, "%s %s (%s)", i ? "," : "", os_source_version_id(K->src, i), packed_version_name(K->game, K->src, i));
        snprintf(text + at, sizeof text - (size_t)at, ".\n");
        printf("FAILED\n");
        fflush(stdout);
        host_error(text, "This archive does not have the requested version.");
        return 0;
    }
    content_scan(K, content, 0, 1, &s);
    if (content->second_set && K->colors) content_scan(K, content, 1, 1, &s);
    if (s.nbad) {
        printf("FAILED\n");
        fflush(stdout);
        char text[2800], window[2600];
        snprintf(text, sizeof text, "openscreamer: %d of the game's files cannot be used:%s\n"
                 "Say where a complete copy of the game is with -data DIR (the folder that holds its\n"
                 "DATA and GFX folders), or put it next to the program as \"%s\".\n", s.nbad, s.bad, os_content_slug(K->game));
        snprintf(window, sizeof window, "%d of the game's files are missing or damaged:%.1800s\n\nPut a complete copy of the "
                 "original Screamer (the folder that holds DATA and GFX) next to the program, named \"%s\".", s.nbad, s.bad, os_content_slug(K->game));
        host_error(text, window);
        return 0;
    }
    K->content = K->packed ? s.sum : 0;
    if (K->packed) printf("OK (%d containers, %d files", s.packs, s.files);
    else           printf("OK (unpacked files");
    printf("%s)\n", s.hi ? "" : "; no high-resolution files: low resolution only");
    if (os_source_kind(K->src) == OS_SOURCE_ARCHIVE) {  /* read from an archive: which of its versions, and its music */
        const int v = os_source_version(K->src), of = os_source_versions(K->src), tracks = os_source_tracks(K->src, NULL, NULL);
        printf("Read from the archive: version %s (%s), %s", os_source_version_id(K->src, v), packed_version_name(K->game, K->src, v),
               K->version[0] ? "as asked" : of == 1 ? "the one it has" : "the first");
        if (of > 1) {
            printf("%s of the %d it has:", K->version[0] ? "," : "", of);
            for (int i = 0; i < of; i++) printf("%s %s", i ? "," : "", os_source_version_id(K->src, i));
            if (!K->version[0]) printf(" (-version ID takes another)");
        }
        if (tracks) printf("; its music: %d audio tracks\n", tracks);
        else printf("; no audio tracks: no music from it\n");
    }
    if (os_source_kind(K->src) == OS_SOURCE_DISC) {     /* read from an image of the disc: which, and its music */
        int first = 0, last = 0;
        const int tracks = os_source_tracks(K->src, &first, &last);
        printf("Read from the disc's image (%s), volume \"%s\"; ", os_source_form(K->src), os_source_volume(K->src));
        if (tracks) printf("its music: %d audio tracks, %d to %d\n", tracks, first, last);
        else printf("no audio tracks: no music from it\n");
    }
    fflush(stdout);
    release_take(&s);
    return 1;
}

int os_exists(const char *path)
{
    FILE *f = os_fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static void os_help(const char *me)
{
    printf(
"OpenScreamer " OS_VERSION " -- Screamer, Screamer 2 and Screamer Rally.  The original game files are required.\n"
"\n"
"USAGE\n"
"  %s [options]                     the game: intro, menu, races\n"
"  %s [options] build/dec/MAPn n    straight into a race on track n (1-6)\n"
"  %s [options] build/dec/MAPnI n   the same track in reverse\n"
"  %s ... --shot FILE [t]           save one picture (PPM) from sample t of the lap and leave\n"
"\n"
"OPTIONS\n"
"  -h, --help     this text\n"
"  --version      the version\n"
"  -data DIR      the game: its folder (with DATA and GFX) or a zip of it, a disc image (.cue or .chd)\n"
"                 or an archive made by openscreamer-pack (." OS_ARCHIVE_EXTENSION ")\n"
"                 default: $OPENSCREAMER_DATA, ./screamer, <program>/screamer\n"
"  -version ID    the version to play from an archive\n"
"                 default: $OPENSCREAMER_VERSION, the first\n"
"  -game N        1 = Screamer, 2 = Screamer 2, 3 = Screamer Rally\n"
"                 default: the game found, or the launcher if there are several\n"
"  -colors 256|65k            Screamer 2 / Rally: colors in software (default: 256)\n"
"  -renderer software|3dfx    Screamer 2 / Rally: render mode\n"
"  -backend metal|opengl|cpu  what draws 3Dfx (saved by the launcher)\n"
"  -res low|high  320x200 or 640x400 in software, for this run\n"
"  -home DIR      where settings and saves are kept\n"
"                 default: $OPENSCREAMER_HOME, this directory if it already holds them,\n"
#ifdef __APPLE__
"                 else ~/Library/Application Support/openscreamer (existing ~/.config kept)\n"
#else
"                 else ~/.config/openscreamer\n"
#endif
"  -d             developer mode: walk / fly round the track, inspection keys\n"
"\n"
"IN THE MENU\n"
"  UP / DOWN      choose a line           LEFT / RIGHT  change an option, the car, the track\n"
"  ENTER          go on                   ESC           back (on the first page: leave)\n"
"\n"
"IN A RACE (the launcher's CONTROLS page changes the driving keys and buttons)\n"
"  UP / DOWN      accelerate / brake      LEFT / RIGHT  steer\n"
"  ALT / CTRL     gear up / down (A / Z do the same)\n"
"  C              next view               F1 bumper cam  F2 cockpit  F3 near chase  F4 far chase\n"
"  M              radar zoom              P   the CD player (music and volumes)\n"
"  BACKSPACE      back onto the road      ESC leave the race (it asks first)\n"
"  F5             FPS counter             F11 full screen    F12 screenshot (shot_NNN.ppm)\n"
"Screamer 2, second player: W accelerate, X brake, A / D steer, 2 / 1 gear up / down.\n"
"  Views: F1 F3 F4 the first player, F5 F7 F8 the second\n"
"\n"
"GAME CONTROLLER (a second one is the second player's)\n"
"  left stick     steer                   right / left trigger   accelerate / brake\n"
"  d-pad          steer                   A / B                  accelerate / brake\n"
"  shoulders      gear up (right) / down (left)      Y  change view\n"
"  START          pause                   BACK  leave the race (Screamer)\n"
"  In the menus:  d-pad or stick moves, A or START chooses, B or BACK goes back\n"
"\n"
"FILES (in the home directory; all but the settings in a folder for each version of a game)\n"
"  openscreamer.cfg       settings        openscreamer.records   best times, name, what is unlocked\n"
"  openscreamer.champ     championship    openscreamer.replays/  replays of record races\n"
"  openscreamer.ghosts/   time-attack ghosts\n"
"  launcher.cfg           the launcher's OPTIONS   launcher.controls   its CONTROLS\n"
"\n"
"CD MUSIC comes with a disc image or an archive.  With a game's folder, put the tracks in its\n"
"  music folder as track_02.ogg, track_03.ogg ... (.mp3 and .wav work too).\n"
"\n"
"SETTINGS in openscreamer.cfg (the launcher's OPTIONS line, and the switch for one run)\n"
"  music_from=auto|cd|fm  Screamer's music (MUSIC, OS_MUSICFROM)\n"
"  mixer_cd= mixer_fx= mixer_fm=   volumes, 0 to 200 percent (CD, FX, FM VOLUME, OS_MIXER=cd,fx,fm)\n"
"  network_fixes=0|1      fixes of the original network game (NET FIXES, OS_NETFIXES)\n"
"  logo_3dfx=0|1          the 3dfx logo, shown if VOODOO.OVL is in the home directory (LOGO, OS_3DFXLOGO).\n"
"                         It can be taken, for example, from the Screamer Rally disc, HOTCGL folder\n"
"\n"
"SETTINGS in launcher.cfg\n"
"  screamer_physics=30    Screamer: the race's steps a second, 30 (default) or 50 (PHYSICS 1, OS_S1PHYSICS)\n"
"  screamer2_physics=30   Screamer 2: 20, 30 (default) or 40 (PHYSICS 2, OS_S2PHYSICS)\n"
"  rally_physics=30       Screamer Rally: 30 (default), 40 or 50 (PHYSICS R, OS_RALLYPHYSICS)\n"
"  damaged_car_fix=0|1    Screamer 2 and Rally: a damaged car is not thrown off the track (CAR FIX, OS_CARFIX)\n"
"  default_view=0..4      the view races start in: 0 last used, 1 to 4 as F1 to F4 (VIEW, OS_DEFAULTVIEW)\n"
"  rumble=0|1             the controllers vibrate (RUMBLE, OS_NORUMBLE=1)\n"
"\n"
"SWITCHES FOR ONE RUN (environment variables)\n"
"  OS_RES=low|high    OS_DETAIL=0..4    OS_LAPS=n    OS_DIFF=0..3    OS_CAR=n\n"
"  OS_MODE=cones|slalom|attack    OS_NOINTRO=1    OS_NOMUSIC=1    OS_NOSOUND=1\n"
"  OS_S2PLAINMENU=1   Screamer 2 with a plain menu instead of the game's own\n",
        me, me, me, me);
}

#ifdef _WIN32
/* WINDOWS: a program without a console prints nowhere.  Started from a
   terminal, what it prints goes there; else to openscreamer.log in the
   settings folder, and what the player must be told in a box as well (host_error). */
static int win_console;
static void win_attach(void)
{
    _set_fmode(_O_BINARY);                           /* files as they are, as on Linux */
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN) win_console = 1;   /* sent to a file or a pipe */
    else if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout); freopen("CONOUT$", "w", stderr);
        win_console = 1;
    }
    setvbuf(stdout, NULL, _IONBF, 0); setvbuf(stderr, NULL, _IONBF, 0);
}

static void win_output(void)
{
    char log[900];
    if (win_console) return;
    snprintf(log, sizeof log, "%s/openscreamer.log", K->home);
    if (freopen(log, "w", stdout)) freopen(log, "a", stderr);
    setvbuf(stdout, NULL, _IONBF, 0); setvbuf(stderr, NULL, _IONBF, 0);
}

int os_console(void) { return win_console; }
#endif

static int which_game(const char *dir)
{
    int mine;
    os_source *s = source_get(dir, &mine);
    const int game = os_content_game(s);
    source_done(s, mine);
    return game;
}

/* WHAT A FOLDER HOLDS (port.h), asked without a start: nothing of this stays */
int os_look(const char *dir, int whole_too, os_found *found) { return os_look_at(dir, NULL, whole_too, found); }

int os_look_at(const char *dir, const char *version, int whole_too, os_found *found)
{
    memset(found, 0, sizeof *found);
    int mine;
    os_source *src = source_get(dir, &mine);
    /* (an archive of the program's own keeps the version it has in hand: only one opened for this look is turned) */
    if (src && mine && version && os_source_kind(src) == OS_SOURCE_ARCHIVE) os_source_version_take(src, version);
    found->game = os_content_game(src);
    const os_content *content = found->game ? g_content[found->game] : NULL;
    keep *k = content ? calloc(1, sizeof *k) : NULL;
    if (!k) { source_done(src, mine); return found->game; }
    snprintf(k->data, sizeof k->data, "%s", dir);
    k->game = found->game;
    game_dirs_in(k, src);
    content_state s = { .hi = 1 }, second = { .hi = 1 };
    content_scan(k, content, 0, whole_too, &s);
    found->packed = k->packed;
    found->bad = s.nbad;
    found->high = s.hi;
    snprintf(found->list, sizeof found->list, "%s", s.bad);
    if (content->second_set) {
        content_scan(k, content, 1, whole_too, &second);
        found->colors65 = !second.nbad;
        found->high65 = second.hi;
        snprintf(found->list65, sizeof found->list65, "%s", second.bad);
    } else if (found->game != OS_GAME_SCREAMER) {       /* (Rally lists both sets as the game) */
        found->colors65 = !s.nbad;
        found->high65 = s.hi;
    }
    free(k);
    source_done(src, mine);
    return found->game;
}

/* The options of the run, from the environment as the program finds it: every variable that
   begins with OS_ or OPENSCREAMER_.  From here on the environment is not asked for them. */
#ifdef _WIN32
#define os_environ _environ
#else
extern char **environ;
#define os_environ environ
#endif
static void option_from(const char *line)
{
    const char *eq = strchr(line, '=');
    char name[128];
    if (!eq || (strncmp(line, "OS_", 3) && strncmp(line, "OPENSCREAMER_", 13)) || (size_t)(eq - line) >= sizeof name) return;
    memcpy(name, line, (size_t)(eq - line));
    name[eq - line] = 0;
    os_option_set(name, eq + 1);
}

/* ... or, where the host has the switches from elsewhere (a Libretro core: host_switches), the host's. */
static void options_from_environment(void)
{
    os_options_begin(&K->options);
    const char *given = host_switches();
    if (given) { for (const char *p = given; *p; p += strlen(p) + 1) option_from(p); return; }
    for (char **e = os_environ; e && *e; e++) option_from(*e);
}

/* an option, asked now: of the table, or of the host by a part that runs without os_init */
const char *os_option_now(const char *name) { return K ? os_option(name) : host_switch(name); }

/* the start cannot go on: `text` (NULL: it was told already), and what it had begun given back */
static int init_failed(const char *text)
{
    if (text) host_error(text, NULL);
    os_end();
    return OS_INIT_FAILED;
}

int os_init(int argc, char **argv)
{
#ifdef _WIN32
    win_attach();
#endif
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--version")) { printf("OpenScreamer %s\n", OS_VERSION); return OS_INIT_ANSWERED; }
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h") || !strcmp(argv[i], "-help")) {
            const char *me = strrchr(argv[0], '/');
            os_help(me ? me + 1 : argv[0]);
            return OS_INIT_ANSWERED;
        }
    K = calloc(1, sizeof *K);
    if (!K) return init_failed("openscreamer: no memory\n");
    options_from_environment();
    const char *data = os_option("OPENSCREAMER_DATA"), *home = os_option("OPENSCREAMER_HOME");
    int game = os_option("OPENSCREAMER_GAME") ? atoi(os_option("OPENSCREAMER_GAME")) : 0;    /* 0: whichever is found */
    if (os_option("OPENSCREAMER_VERSION")) snprintf(K->version, sizeof K->version, "%s", os_option("OPENSCREAMER_VERSION"));
    K->backend = os_gpu_backend_available(OS_BACKEND_METAL) ? OS_BACKEND_METAL
               : os_gpu_backend_available(OS_BACKEND_OPENGL) ? OS_BACKEND_OPENGL : OS_BACKEND_DEFAULT;
    K->argv[K->argc++] = argv[0];
    for (int i = 1; i < argc && K->argc < 15; i++) {
        if (!strcmp(argv[i], "-d")) K->dev = 1;
        else if (!strcmp(argv[i], "-data") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(argv[i], "-home") && i + 1 < argc) home = argv[++i];
        else if (!strcmp(argv[i], "-version") && i + 1 < argc) snprintf(K->version, sizeof K->version, "%s", argv[++i]);
        else if (!strcmp(argv[i], "-colors") && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "256") && strcmp(v, "65k")) return init_failed("-colors needs 256 or 65k\n");
            K->colors = !strcmp(v, "65k");
        }
        else if (!strcmp(argv[i], "-backend") && i + 1 < argc) {
            const char *v=argv[++i];
            int b=!strcmp(v,"metal")?OS_BACKEND_METAL:!strcmp(v,"opengl")?OS_BACKEND_OPENGL:!strcmp(v,"vulkan")?OS_BACKEND_VULKAN:!strcmp(v,"cpu")?OS_BACKEND_CPU:-1;
            if(!os_gpu_backend_available(b)) return init_failed("-backend needs metal, opengl or cpu, and a build that has it\n");
            K->backend=b;K->backend_cli=1;
        }
        else if (!strcmp(argv[i], "-renderer") && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "software") && strcmp(v, "3dfx")) return init_failed("-renderer needs software or 3dfx\n");
            K->renderer = !strcmp(v, "3dfx");
            if (K->renderer) K->colors = 1;
        }
        else if (!strcmp(argv[i], "-game") && i + 1 < argc) game = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-res") && i + 1 < argc) { i++; if (!strcmp(argv[i], "high") || !strcmp(argv[i], "low")) os_option_set("OS_RES", argv[i]); }
        else K->argv[K->argc++] = argv[i];
    }
    char exe[PATH_MAX] = "";
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe - 1);
    exe[n < sizeof exe ? n : 0] = 0;
    for (char *c = exe; *c; c++) if (*c == '\\') *c = '/';
    { char *s = strrchr(exe, '/'); if (n > 0 && s) *s = 0; else strcpy(exe, "."); }
#elif defined(__APPLE__)
    uint32_t exe_size = sizeof exe;
    if (_NSGetExecutablePath(exe, &exe_size) == 0) {
        char resolved[PATH_MAX];
        if (realpath(exe, resolved) && strlen(resolved) < sizeof exe)
            strcpy(exe, resolved);
        char *slash = strrchr(exe, '/');
        if (slash) *slash = 0; else strcpy(exe, ".");
    } else strcpy(exe, ".");
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) { exe[n] = 0; char *s = strrchr(exe, '/'); if (s) *s = 0; } else strcpy(exe, ".");
#endif
    if (game < 1 || game > OS_GAME_RALLY) game = 0;
    if (data) {
        snprintf(K->data, sizeof K->data, "%s", data);
        const int holds = which_game(K->data);
        if (!game) game = holds;
        else if (holds && holds != game) {          /* another of the three is in that folder: said as it is, not as a list of files missing */
            char text[1200];
            snprintf(text, sizeof text, "openscreamer: \"%s\" holds %s, not %s.\n"
                     "Leave -game out to play what the folder holds, or say where %s is with -data DIR.\n",
                     K->data, os_content_name(holds), os_content_name(game), os_content_name(game));
            return init_failed(text);
        }
    } else {
        /* a copy of the game first, then files already unpacked; Screamer 2's are
           the same places with a 2 at the end of the name */
        static const char *const where[] = { "screamer%s", "%s/screamer%s", "%s/../../screamer%s", "build/dec%s",
                                              "%s/data%s", "%s/../../build/dec%s", "data%s",
#ifdef __APPLE__
                                              "%s/../Resources/screamer%s", "%s/../../../screamer%s",
#endif
                                            };
        char found[4][700] = { "", "", "" };
        for (int g = 1; g <= OS_GAME_RALLY; g++)
            for (size_t i = 0; i < sizeof where / sizeof where[0] && !found[g][0]; i++) {
                char cand[700];
                if (where[i][0] == '%' && where[i][1] == 's' && where[i][2] == '/') snprintf(cand, sizeof cand, where[i], exe, g == OS_GAME_RALLY ? "rally" : g == 2 ? "2" : "");
                else snprintf(cand, sizeof cand, where[i], g == OS_GAME_RALLY ? "rally" : g == 2 ? "2" : "");
                if (is_dir(cand) && which_game(cand) == g) snprintf(found[g], 700, "%s", cand);
            }
        /* THE VERSIONS FOUND of each game (os_versions_from, os_game_places: the core finds them by the same
           two).  A game is a folder or an archive of its versions, and the two are one thing in two forms -- an
           archive unpacked into a folder is that archive.  The places, in the one order they are read in: the
           game's folder found above ("screamer2"); then, where such a folder is looked for, a folder by the
           game's name ("Screamer 2"), then the archive by it ("Screamer 2.gamepak"), then a zip by it.  A version that is in more
           places than one counts once, the first's. */
        static const char *const beside[] = { ".", "%s", "%s/../..",
#ifdef __APPLE__
                                               "%s/../Resources", "%s/../../..",
#endif
                                             };
        int more = 0;
        for (int g = 1; g <= OS_GAME_RALLY; g++) {
            int places = 0;
            if (found[g][0]) places += os_versions_from(g, found[g], K->choice[g], &K->nchoice[g], CHOICES);
            for (size_t i = 0, got = 0; i < sizeof beside / sizeof beside[0] && !got; i++) {
                char dir[600], at[OS_GAME_PLACES][800];
                snprintf(dir, sizeof dir, beside[i], exe);
                if (beside[i][0] == '%' && !exe[0]) continue;
                os_game_places(g, dir, at);
                /* (the folder by the game's short name is the one found above, wherever that was) */
                for (int j = found[g][0] ? 1 : 0; j < OS_GAME_PLACES; j++)
                    if (at[j][0] && !os_same_place(at[j], found[g])) got += (size_t)os_versions_from(g, at[j], K->choice[g], &K->nchoice[g], CHOICES);
                places += (int)got;
            }
            if (places > 1) {
                printf("%s was found in %d places:", os_content_name(g), places);
                for (int i = 0; i < K->nchoice[g]; i++) {
                    int said = 0;
                    for (int j = 0; j < i; j++) said |= !strcmp(K->choice[g][i].path, K->choice[g][j].path);
                    if (!said) printf(" \"%s\"", K->choice[g][i].path);
                }
                printf(". A version in more than one of them counts once.\n");
            }
            /* what is played of it: the version -version names, else the first of the list, wherever it is */
            for (int i = 0; K->version[0] && i < K->nchoice[g]; i++) if (!strcmp(K->choice[g][i].id, K->version)) K->chosen[g] = i;
            if (K->nchoice[g]) snprintf(found[g], sizeof found[g], "%s", K->choice[g][K->chosen[g]].path);
            more |= K->nchoice[g] > 1;
        }
        /* no -game: the one that is there; both there: Screamer (the choice between them is the menu's) */
        if (!game) { K->both = more || (found[1][0]!=0)+(found[2][0]!=0)+(found[3][0]!=0)>1; game = found[1][0] ? 1 : found[2][0] ? 2 : found[3][0] ? 3 : 1; }
        for(int g=1;g<=3;g++)snprintf(K->found[g],sizeof K->found[g],"%s",found[g]);
        snprintf(K->data, sizeof K->data, "%.700s", found[game][0] ? found[game] : os_content_slug(game));
        if (K->both && game<3) snprintf(K->other, sizeof K->other, "%.700s", found[3 - game]);
        /* (of an archive: which of its versions) */
        if (K->nchoice[game] && !K->version[0]) snprintf(K->version, sizeof K->version, "%s", K->choice[game][K->chosen[game]].version);
    }
    K->game = game ? game : 1;
    snprintf(K->found[K->game],sizeof K->found[0],"%s",K->data);
    game_dirs();
    if (home) snprintf(K->home, sizeof K->home, "%s", home);
    else if (is_file(".", "openscreamer.cfg") || is_file(".", "openscreamer.records") || is_file(".", "openscreamer.champ"))
        strcpy(K->home, ".");
    else {
        const char *xdg = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
#ifdef _WIN32
        char appdata[700];
        xdg = getenv("APPDATA");                  /* WINDOWS: %APPDATA%\openscreamer */
        if (xdg && *xdg) {
            snprintf(appdata, sizeof appdata, "%s", xdg);
            for (char *c = appdata; *c; c++) if (*c == '\\') *c = '/';
            xdg = appdata;
        }
        h = NULL;
#endif
        if (xdg && *xdg) snprintf(K->home, sizeof K->home, "%s/openscreamer", xdg);
#ifdef __APPLE__
        else if (h && *h) {
            char legacy[768];
            snprintf(legacy, sizeof legacy, "%s/.config/openscreamer", h);
            /* Preserve an existing pre-port installation without copying saves. */
            if (is_dir(legacy)) snprintf(K->home, sizeof K->home, "%s", legacy);
            else snprintf(K->home, sizeof K->home, "%s/Library/Application Support/openscreamer", h);
        }
#else
        else if (h && *h) snprintf(K->home, sizeof K->home, "%s/.config/openscreamer", h);
#endif
        else strcpy(K->home, ".");
    }
    if (strcmp(K->home, ".")) {
        char up[768];
        snprintf(up, sizeof up, "%s", K->home);
        char *s = strrchr(up, '/');
        if (s && s != up) { *s = 0; mkdir(up, 0755); }
        mkdir(K->home, 0755);
    }
#ifdef _WIN32
    win_output();
#endif
    if (!K->src && stat(K->data, &(struct stat){ 0 }) == 0) {         /* something is there, and it is nothing that is read: said as the source says it */
        char why[500] = "", text[1400];
        os_source *s = os_source_open(K->data, why, sizeof why);
        if (s) os_source_close(s);
        printf("Checking game data ... FAILED\n");
        fflush(stdout);
        snprintf(text, sizeof text, "openscreamer: %s\nUse the game's folder (with DATA and GFX), a disc image (.cue or .chd) or an archive made by openscreamer-pack.\n",
                 why[0] ? why : "the game's files cannot be read.");
        host_error(text, why[0] ? why : "The game's files cannot be read.");
        return init_failed(NULL);
    }
    if (K->src && os_source_kind(K->src) == OS_SOURCE_DISC && !K->packed) {
        char text[1400];
        printf("Checking game data ... FAILED\n");
        fflush(stdout);
        snprintf(text, sizeof text, "openscreamer: the disc in \"%s\" holds none of the three games (no folder with DATA and GFX in it).\n", K->data);
        host_error(text, "None of the three Screamer games was found on this disc.");
        return init_failed(NULL);
    }
    if (!K->src) {
        printf("Checking game data ... FAILED\n");
        fflush(stdout);
        char text[1200];
        snprintf(text, sizeof text, "openscreamer: no game at \"%s\".\n"
                 "Name the game's folder (with DATA and GFX) with -data DIR, or put it next to the program as \"screamer\".\n", K->data);
        host_error(text, "Game not found.\n\nPut the game's folder, the one with DATA and GFX, next to the program as "
                         "\"screamer\", \"screamer2\" or \"screamerrally\".");
        return init_failed(NULL);
    }
    if (K->renderer) K->colors = 1;
    if (K->renderer && (!os_3dfx_available() || (K->game != 2 && K->game != OS_GAME_RALLY)))
        return init_failed("3Dfx needs Screamer 2 or Screamer Rally, on macOS\n");
    return game_check() ? OS_INIT_READY : init_failed(NULL);
}

int os_backend(void) { return K ? K->backend : OS_BACKEND_DEFAULT; }
void os_select_backend(int backend)
{ if(K && os_gpu_backend_available(backend)){K->backend=backend;K->backend_selected=1;} }
void os_configure_backend(int backend)
{ if(K && !K->backend_cli && !K->backend_selected && os_gpu_backend_available(backend))K->backend=backend; }
int os_highcolor(void) { return K && (K->game == 2 || K->game == OS_GAME_RALLY) && K->colors; }
int os_renderer(void) { return K && (K->game == 2 || K->game == OS_GAME_RALLY) ? K->renderer : 0; }
void os_select_renderer(int renderer, int highcolor)
{
    if (K) { K->renderer = renderer != 0; K->colors = renderer || highcolor;
        printf("renderer: %s, colours: %s\n", K->renderer ? os_gpu_backend_name(K->backend) : "software", K->colors ? "65K" : "256"); fflush(stdout); }
}
/* Logical paths remain stable in the game's logic. Graphics dialect selection
 * belongs to the content service; callers may also explicitly request set 2. */
const char *os_graphics_path(const char *path, char *out, size_t cap)
{
    if (!os_highcolor() || strncmp(path, "build/dec/", 10)) return path;
    const char *slash = strchr(path + 10, '/'), *ext = strrchr(path, '.');
    if (!slash || !ext || slash == path + 10 || slash[-1] != '1') return path;
    const char *name = path + 10;
    size_t clen = (size_t)(slash - name);
    if (!((clen == 7 && !strncasecmp(name, "MAP", 3) && (name[4] == 'L' || name[4] == 'H')) ||
        !strncasecmp(name, "CARS", 4) || !strncasecmp(name, "ENVM", 4) || !strncasecmp(name, "ENVP", 4) ||
        !strncasecmp(name, "MENU", 4) || !strncasecmp(name, "GAME", 4) || !strncasecmp(name, "GRAF", 4) ||
        !strncasecmp(name, "LOGO", 4) || !strncasecmp(name, "MAPS", 4) || !strncasecmp(name, "PLATES", 6) ||
        !strncasecmp(name, "SCENE", 5) || !strncasecmp(name, "SCCAR", 5))) return path;
    /* The logic's own font/sprite loaders retain their indexed ABI. The host
     * requests their 65K counterparts explicitly. COL/SMG are only indexed. */
    if (!strcasecmp(ext, ".COL") || !strcasecmp(ext, ".SMG") ||
        !strcasecmp(ext, ".FNT") || !strcasecmp(ext, ".SPR")) return path;
    size_t n = strlen(path);
    if (n >= cap) return path;
    memcpy(out, path, n + 1); out[slash - path - 1] = '2';
    return out;
}
int   os_dev(void)  { return K && K->dev; }
int   os_game(void) { return K ? K->game : 1; }
int   os_both_games(void) { return K && K->both; }
/* BOTH GAMES FOUND (the chooser, main.c): from now on the other one -- its folders, its check,
   and none of the first one's containers kept */
int os_game_available(int g){return K && g>=1 && g<=3 && K->found[g][0];}
/* (the launcher's: with the colours and the renderer chosen, or the best this version has files for) */
int os_select_game_fit(int g)
{
    if (K) K->colors_may_fall = 1;
    const int there = os_select_game(g);
    if (K) K->colors_may_fall = 0;
    return there;
}
int os_select_game(int g)
{
    if(!os_game_available(g))return 1;                    /* (nothing to go to: the game in hand stays) */
    os_drive_own(1); os_drive_rest();                      /* (a game loaded has its own disc in the drive) */
    /* the version of it that is chosen (os_game_version_choose): where it is, and which of an archive's */
    const os_version_found *c = K->nchoice[g] ? &K->choice[g][K->chosen[g]] : NULL;
    if (c) snprintf(K->found[g], sizeof K->found[g], "%s", c->path);
    if (g == K->game && !strcmp(K->data, K->found[g]) && (!c || !strcmp(K->version, c->version))) return game_check();
    snprintf(K->data,sizeof K->data,"%s",K->found[g]);K->game=g;
    if (c) snprintf(K->version, sizeof K->version, "%s", c->version);
    game_dirs();
    for(int i=0;i<PACKS;i++){free(K->pack[i].bytes);memset(&K->pack[i],0,sizeof K->pack[i]);}
    return game_check();
}

/*
 * THE VERSIONS OF A GAME THAT WERE FOUND (port.h): for the launcher's choice (os_init fills them
 * when no -data says where the game is) and for a frontend's, by the same code and in the same
 * order.  A folder of the game's files is one version and an archive is as many as it holds,
 * zipped or unpacked into a folder; they are listed alike, by the version's name.  A folder (or a zip) of
 * files is called by what its files are -- "Italy"; "Unknown version" when no row knows them --
 * which means reading it through: once, when its name is first asked, or as soon as the game is
 * found in another place too, since a version that is in two places counts once.
 * The list stands in the table's order (engine/releases.c: English first), not in that of the
 * places, and files of no known version come last; its first is the one played until another is
 * chosen.  Nothing here needs the program started.
 */
void os_game_places(int game, const char *dir, char out[OS_GAME_PLACES][800])
{
    const char *const name = os_content_name(game);
    const struct { const char *name, *end; } place[OS_GAME_PLACES] = { { os_content_slug(game), "" }, { name, "" }, { name, "." OS_ARCHIVE_EXTENSION }, { name, "." OS_ZIP_EXTENSION } };
    for (int i = 0; i < OS_GAME_PLACES; i++) {
        struct stat st;
        const int n = snprintf(out[i], 800, "%s/%s%s", dir, place[i].name, place[i].end);
        if (n >= 800 || stat(out[i], &st) || (i < 2) != (S_ISDIR(st.st_mode) != 0)) out[i][0] = 0;
    }
    if (out[0][0] && out[1][0] && os_same_place(out[0], out[1])) out[1][0] = 0;        /* ("screamer" and "Screamer", where capitals are not told apart) */
}

static os_version_found *version_add(os_version_found *list, int *n, int room, const char *path, const char *version, const char *name)
{
    if (*n >= room || strlen(path) >= sizeof list[0].path) return NULL;
    os_version_found *c = &list[(*n)++];
    memset(c, 0, sizeof *c);
    snprintf(c->path, sizeof c->path, "%s", path);
    snprintf(c->version, sizeof c->version, "%s", version);
    snprintf(c->id, sizeof c->id, "%s", version);
    snprintf(c->name, sizeof c->name, "%s", name);
    c->named = name[0] != 0;
    return c;
}

/* a folder of files, a disc image: what its files are -- its name, and the version it is known by
   (c->id; "": none, or one of two that the folder's files do not tell apart) */
void os_version_known(int g, os_version_found *c)
{
    if (c->named) return;
    int mine;
    os_source *src = source_get(c->path, &mine);
    keep *k = src && g_content[g] ? calloc(1, sizeof *k) : NULL;
    const os_release *release = NULL;
    const os_pressing *disc = NULL;
    if (k) {
        content_state s = { .hi = 1 };
        snprintf(k->data, sizeof k->data, "%s", c->path);
        k->game = g;
        game_dirs_in(k, src);
        content_scan(k, g_content[g], 0, 1, &s);
        release = k->packed && !s.nbad ? os_release_of(g, s.sum) : NULL;
        disc = release ? pressing_find(release, src) : NULL;
        free(k);
    }
    if (!disc && release) {         /* (a release with one version: that one, whatever disc of it this was) */
        const os_pressing *first = os_pressing_next(release, NULL);
        int one = first != NULL;
        for (const os_pressing *p = first; p; p = os_pressing_next(release, p)) one &= !strcmp(p->version, first->version);
        if (one) snprintf(c->id, sizeof c->id, "%s", first->version);
    } else if (disc) snprintf(c->id, sizeof c->id, "%s", disc->version);
    snprintf(c->name, sizeof c->name, "%s%s", release ? (disc ? disc->name : release->name) : "Unknown version", c->image ? ", disc image" : "");
    source_done(src, mine);
    c->named = 1;
}

static int version_has(const os_version_found *list, int n, const char *id, const os_version_found *but)
{
    for (int i = 0; i < n; i++) if (&list[i] != but && !list[i].image && id[0] && !strcmp(list[i].id, id)) return 1;
    return 0;
}

int os_versions_from(int g, const char *path, os_version_found *list, int *n, int room)
{
    os_source *s = os_source_open(path, NULL, 0);
    const int kind = s ? os_source_kind(s) : 0;
    if ((kind != OS_SOURCE_ARCHIVE && kind != OS_SOURCE_FOLDER) || os_content_game(s) != g) { if (s) os_source_close(s); return 0; }
    /* (another place before this one: what is there has to be known by now) */
    for (int i = 0; i < *n; i++) os_version_known(g, &list[i]);
    if (kind == OS_SOURCE_ARCHIVE) {
        for (int v = 0; v < os_source_versions(s); v++) {
            const char *id = os_source_version_id(s, v);
            if (version_has(list, *n, id, NULL)) printf("%s: version %s of \"%s\" was found before, and counts once.\n", os_content_name(g), id, path);
            else version_add(list, n, room, path, id, packed_version_name(g, s, v));
        }
    } else {
        os_version_found *c = version_add(list, n, room, path, "", "");
        if (c && *n > 1) {
            os_version_known(g, c);
            if (version_has(list, *n, c->id, c)) {
                printf("%s: version %s, the folder \"%s\", was found before, and counts once.\n", os_content_name(g), c->id, path);
                (*n)--;
            }
        }
    }
    os_source_close(s);
    for (int i = 1; i < *n; i++)            /* (those alike in rank, files of no known version, as they were found) */
        for (int j = i; j > 0 && os_version_rank(g, list[j].id) < os_version_rank(g, list[j - 1].id); j--) {
            const os_version_found t = list[j];
            list[j] = list[j - 1]; list[j - 1] = t;
        }
    return 1;
}

int os_game_versions(int g) { return K && g >= 1 && g <= OS_GAME_RALLY ? K->nchoice[g] : 0; }
int os_game_version(int g) { return os_game_versions(g) ? K->chosen[g] : 0; }
void os_game_version_choose(int g, int i) { if (i >= 0 && i < os_game_versions(g)) K->chosen[g] = i; }

const char *os_game_version_name(int g, int i)
{
    if (i < 0 || i >= os_game_versions(g)) return "";
    os_version_known(g, &K->choice[g][i]);
    return K->choice[g][i].name;
}

/* what a settings file keeps a version by: its id, whether it was found in an archive or as a folder of files;
   "folder" for a folder whose files are no one known version; "" for a disc image the player opened, which is
   not kept (it is opened again) */
const char *os_game_version_key(int g, int i)
{
    if (i < 0 || i >= os_game_versions(g)) return "";
    os_version_found *c = &K->choice[g][i];
    if (c->image) return "";
    os_version_known(g, c);
    return c->id[0] ? c->id : "folder";
}

/* A DISC IMAGE THE PLAYER OPENED (the launcher's OPEN DISC IMAGE): the game on it, and it is from now on a
   version of that game, the one chosen.  0: it cannot be read or holds none of the three, and
   `why` says which. */
int os_game_image(const char *path, char *why, size_t why_size)
{
    os_source *s = K ? os_source_open(path, why, why_size) : NULL;
    if (!s) return 0;
    const int kind = os_source_kind(s), g = os_content_game(s);
    os_source_close(s);
    if (kind != OS_SOURCE_DISC) { snprintf(why, why_size, "not a disc image"); return 0; }
    if (!g) { snprintf(why, why_size, "a disc with none of the three games"); return 0; }
    int at = -1;
    for (int i = 0; i < K->nchoice[g]; i++) if (!strcmp(K->choice[g][i].path, path)) at = i;
    if (at < 0) {
        /* (one opened image a game: the one opened before gives its place) */
        for (int i = 0; i < K->nchoice[g] && at < 0; i++) if (K->choice[g][i].image) at = i;
        if (at < 0 && K->nchoice[g] < CHOICES) at = K->nchoice[g]++;
        if (at < 0) at = K->nchoice[g] - 1;
        os_version_found *c = &K->choice[g][at];
        memset(c, 0, sizeof *c);
        snprintf(c->path, sizeof c->path, "%s", path);
        c->image = 1;
    }
    K->chosen[g] = at;
    if (!K->found[g][0]) snprintf(K->found[g], sizeof K->found[g], "%s", path);
    return g;
}
const char *os_startup_argument(void) { return K->argc>1 ? K->argv[1] : NULL; }
int   os_argc(void) { return K->has_next ? K->next_argc : K->argc; }
char **os_argv(void) { return K->has_next ? K->next_argv : K->argv; }
const char *os_data_dir(void) { return K ? K->data : "build/dec"; }
const char *os_home_dir(void) { return K ? K->home : "."; }
int   os_has_next(void) { return K->has_next; }
void  os_next_done(void) { K->has_next = 0; }
void *os_slot(int id) { return K->slot[id & 31]; }
void  os_slot_set(int id, void *p) { K->slot[id & 31] = p; }
void *os_slot_kept(int id, size_t bytes)
{
    void *k = os_slot(id);
    if (!k) { k = os_keep_calloc(1, bytes); if (k) os_slot_set(id, k); }
    return k;
}

uint64_t os_content_identity(void) { return K ? K->content : 0; }

/* The game is read from an image of its disc, and the disc has music: the image, and the first
   and last of its audio tracks.  NULL: the game's music is not on a disc here (common/cdaudio.c
   then looks for the tracks as files). */
const char *os_music_disc(int *first, int *last)
{
    return os_drive_disc() == OS_DRIVE_OWN ? os_music_own(first, last) : os_drive_tracks(first, last);
}

int os_content_image(void) { return K && K->src && os_source_kind(K->src) == OS_SOURCE_DISC; }

struct os_drive *os_drive_now(void) { return K ? &K->drive : NULL; }

const char *os_music_own(int *first, int *last)
{
    if (!K || !K->src || os_source_kind(K->src) == OS_SOURCE_FOLDER) return NULL;
    return os_source_tracks(K->src, first, last) ? K->data : NULL;
}

/* ... and, where that is an archive, the version in hand: whoever opens the music for itself
   takes the same (os_source_version_take).  NULL: an image, which is one disc. */
const char *os_music_version(void)
{
    if (!K || !K->src || os_drive_disc() != OS_DRIVE_OWN || os_source_kind(K->src) != OS_SOURCE_ARCHIVE) return NULL;
    return os_source_version_id(K->src, os_source_version(K->src));
}

int os_once(int id)
{
    unsigned bit = 1u << (id & 31), *w = &K->once[(id >> 5) & 3];
    if (*w & bit) return 0;
    *w |= bit;
    return 1;
}

void os_next(int argc, const char *a1, const char *a2)
{
    K->next_argv[0] = K->argv[0];
    if (a1) { snprintf(K->next_store[0], 768, "%s", a1); K->next_argv[1] = K->next_store[0]; }
    if (a2) { snprintf(K->next_store[1], 768, "%s", a2); K->next_argv[2] = K->next_store[1]; }
    K->next_argv[argc] = NULL;
    K->next_argc = argc;
    K->has_next = argc > 0;
}

const char *os_path(const char *path)
{
    static char buf[8][1024];
    static int at;
    if (!K || !path) return path;
    char *out = buf[at++ & 7];
    /* what the release keeps is in its own folder; the port's settings are every release's (release_take) */
    const char *const kept = os_release_dir();
    const int settings = !strcmp(path, "openscreamer.cfg") || !strcmp(path, "openscreamer.rally.cfg");
    if (!strncmp(path, "build/dec/", 10)) snprintf(out, 1024, "%s/%s", K->data, path + 10);
    else if (!strcmp(path, "build/dec")) snprintf(out, 1024, "%s", K->data);
    else if (!strncmp(path,"openscreamer.",13) && K->game==OS_GAME_RALLY && strncmp(path,"openscreamer.rally.",19))
        snprintf(out,1024,"%s/openscreamer.rally.%s",settings?K->home:kept,path+13);
    else if (!strncmp(path, "openscreamer.", 13)) snprintf(out, 1024, "%s/%s", settings ? K->home : kept, path);
    else if (!strncmp(path, "S2REPLAYS/", 10)) {          /* Screamer 2's replays (the game's REPLAYS folder, its files as they are) */
        snprintf(out, 1024, "%s/openscreamer.s2replays", kept);
        mkdir(out, 0755);
        snprintf(out, 1024, "%s/openscreamer.s2replays/%s", kept, path + 10);
    }
    else if (!strncmp(path, "REPLAYS/", 8)) {            /* time-attack ghosts: the port's own, not the game's directory */
        snprintf(out, 1024, "%s/openscreamer.ghosts", kept);
        mkdir(out, 0755);
        snprintf(out, 1024, "%s/openscreamer.ghosts/%s", kept, path + 8);
    }
    else return path;
    return out;
}

/* a file of the game's CONFIG folder (CONTROLS.CFG), any letter case; NULL when
   the game's source is not a copy of the game or has no such file */
static FILE *open_subfile_of(const char *data,const char *folder,const char *name)
{
    char rel[400], real[1024];
    int mine;
    FILE *f = NULL;
    os_source *s = source_get(data, &mine);
    if (!s || snprintf(rel, sizeof rel, "%s%s%s", folder, *folder ? "/" : "", name) >= (int)sizeof rel) { source_done(s, mine); return NULL; }
    if (os_source_real(s, rel, real, sizeof real)) f = fopen(real, "rb");
    else {                              /* (on a disc, in an archive or a zip: its bytes, as a stream) */
        long len = 0;
        unsigned char *b = os_source_read(s, rel, &len);
        if (b) f = bytes_stream(b, len);
    }
    source_done(s, mine);
    return f;
}

/* a file below the data directory by its whole path, where that directory is a zip of the game's
   folder: 1 if it is there, and its bytes too if they are asked for (the caller frees them) */
int os_data_zipped(const char *path, unsigned char **bytes, long *size)
{
    const size_t len = K ? strlen(K->data) : 0;
    if (!len || !K->src || strcmp(os_source_form(K->src), "zip") || os_source_kind(K->src) != OS_SOURCE_FOLDER ||
        strncmp(path, K->data, len) || path[len] != '/' || os_source_is(K->src, path + len + 1) != OS_SOURCE_FILE) return 0;
    return !bytes || (*bytes = os_source_read(K->src, path + len + 1, size)) != NULL;
}

static FILE *open_game_subfile(const char *folder,const char *name) { return K ? open_subfile_of(K->data,folder,name) : NULL; }

FILE *os_game_config_open(int game,const char *name) { return os_game_available(game) ? open_subfile_of(K->found[game],"CONFIG",name) : NULL; }
FILE *os_game_file_open(const char *name) { return open_game_subfile("",name); }
FILE *os_config_open(const char *name) { return open_game_subfile("CONFIG",name); }
FILE *os_visibility_table_open(void) { return open_game_subfile("TABS","VIS.TAB"); }
FILE *os_replay_open(const char *name) { return open_game_subfile("REPLAYS",name); }

/* While a saved state is loaded the part it stands in is begun again, and nothing of that may
   reach the files the player's game keeps: a file opened for writing is refused, as if the folder
   could not be written (engine/flow.c holds this over the begin). */
void os_writes_held(int on) { if (K) K->writes_held = on; }

FILE *os_fopen(const char *path, const char *mode)
{
    char selected[1024];
    if (K && K->writes_held && mode && mode[0] != 'r') return NULL;
    if (path && mode && mode[0] == 'r') path = os_graphics_path(path, selected, sizeof selected);
    if (K && K->packed && path && mode && mode[0] == 'r' && !strncmp(path, "build/dec/", 10))
        return packed_open(path + 10);
    return fopen(os_path(path), mode);
}

/* (cleared: what a part does not fill of a block is nothing, in every run alike -- two runs at
   the same place of the game then hold the same memory, which is how a state is proved whole:
   tools/state_check.py) */
void *os_malloc(size_t n)
{
    block *b = calloc(1, sizeof *b + n);
    if (!b) return NULL;
    b->size = n; b->magic = MAGIC; b->prev = NULL;
    b->next = K ? K->blocks : NULL;
    if (b->next) b->next->prev = b;
    if (K) K->blocks = b;
    return b + 1;
}

/* memory that outlives the parts (what an os_slot points at): the C library's own, which
   os_state_restore() does not free.  It is noted, for os_end */
void *os_keep_calloc(size_t n, size_t each)
{
    void *p = calloc(n, each);
    if (!p || !K) return p;
    kept *note = malloc(sizeof *note);
    if (!note) { free(p); return NULL; }
    note->memory = p; note->size = n * each; note->next = K->kept; K->kept = note;
    return p;
}

void os_keep_free(void *p)
{
    for (kept **at = K ? &K->kept : NULL; p && at && *at; at = &(*at)->next)
        if ((*at)->memory == p) {
            kept *note = *at;
            *at = note->next;
            free(note);
            break;
        }
    free(p);
}

void *os_calloc(size_t n, size_t each)
{
    return os_malloc(n * each);
}

static void unlink_block(block *b)
{
    if (b->prev) b->prev->next = b->next; else if (K) K->blocks = b->next;
    if (b->next) b->next->prev = b->prev;
}

void os_free(void *p)
{
    if (!p) return;
    block *b = (block *)p - 1;
    if (b->magic != MAGIC) { free(p); return; }          /* not one of ours */
    unlink_block(b);
    b->magic = 0;
    free(b);
}

void *os_realloc(void *p, size_t n)
{
    if (!p) return os_malloc(n);
    block *b = (block *)p - 1;
    if (b->magic != MAGIC) return realloc(p, n);
    void *q = os_malloc(n);
    if (!q) return NULL;
    memcpy(q, p, b->size < n ? b->size : n);
    os_free(p);
    return q;
}

/* ASan poisons padding between globals. A section snapshot deliberately
 * includes that padding, but must not unpoison it for the rest of the game.
 * Only this byte copy bypasses instrumentation; ordinary asset/frame accesses
 * remain checked. Volatile prevents folding it into intercepted memcpy. */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
__attribute__((no_sanitize("address")))
static void state_copy(void *to, const void *from, size_t bytes)
{
    volatile unsigned char *d = to;
    const volatile unsigned char *s = from;
    for (size_t i = 0; i < bytes; ++i) d[i] = s[i];
}
#else
#define state_copy memcpy
#endif
#else
#define state_copy memcpy
#endif

static void state_copy_out(FILE *f, const unsigned char *at, size_t len)
{
    enum { PIECE = 1 << 16 };
    unsigned char *piece = malloc(PIECE);
    for (size_t done = 0; piece && done < len; done += PIECE) {
        const size_t n = len - done < PIECE ? len - done : PIECE;
        state_copy(piece, at + done, n);            /* (under the address checker a section is not read whole by fwrite) */
        fwrite(piece, 1, n, f);
    }
    free(piece);
}

int os_state_save(void)
{
    keep *k = K;
#ifdef __APPLE__
    /* Mach-O keeps zero-fill globals in two sections. Do not snapshot __got,
       __DATA_CONST, or SDL's statics. __dso_handle identifies this image. */
    const char *names[] = { "__data", "__bss", "__common" };
    for (size_t i = 0; i < 3; ++i) {
        unsigned long len = 0;
        unsigned char *at = getsectiondata(&__dso_handle, "__DATA", names[i], &len);
        k->sections[i].at = at;
        k->sections[i].len = len;
        /* (54 MB, from the system and not from malloc: malloc keeps blocks this big for itself when they are freed) */
        void *copy = len ? mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0) : NULL;
        k->sections[i].copy = copy == MAP_FAILED ? NULL : copy;
        if (len && (!at || !k->sections[i].copy)) {
            char text[100];
            snprintf(text, sizeof text, "openscreamer: cannot save initial game state (%s)\n", names[i]);
            host_error(text, NULL);
            return 0;
        }
        if (len) state_copy(k->sections[i].copy, at, len);
    }
#else
    k->data_len = (size_t)(_edata - __data_start);
    k->data_copy = malloc(k->data_len ? k->data_len : 1);
    if (!k->data_copy) { host_error("openscreamer: no memory for the initial game state\n", NULL); return 0; }
    memcpy(k->data_copy, __data_start, k->data_len);
    /* the zero-filled statics: a handful of words are not zero already (the
       C library's stdout / stderr, and this file's own K) -- note which */
    uintptr_t *w = (uintptr_t *)(((uintptr_t)__bss_start + sizeof(uintptr_t) - 1) & ~(sizeof(uintptr_t) - 1));
    uintptr_t *end = (uintptr_t *)((uintptr_t)_end & ~(sizeof(uintptr_t) - 1));
    size_t n = 0, cap = 64;
    k->bss_at = malloc(cap * sizeof *k->bss_at);
    k->bss_val = malloc(cap * sizeof *k->bss_val);
    for (uintptr_t *p = w; p < end; p++) {
        if (!*p) continue;
        if (n == cap) {
            cap *= 2;
            k->bss_at = realloc(k->bss_at, cap * sizeof *k->bss_at);
            k->bss_val = realloc(k->bss_val, cap * sizeof *k->bss_val);
        }
        k->bss_at[n] = (size_t)(p - w); k->bss_val[n] = *p; n++;
    }
    k->bss_n = n;
#endif
    return 1;
}

/*
 * A check's tool: everything the program can write, as it stands, into a file -- the image's
 * writable sections, every block a part allocated (os_malloc, oldest first) and every block that
 * is kept (os_keep_calloc) -- each with the address it is at, so that a reader (tools/
 * state_image.py) can name the variables two such files differ in and tell an address from a
 * number.  It is how a kept state is shown to be whole: two runs that should stand at the same
 * place are held against each other byte by byte.
 */
void os_image_dump(const char *file)
{
    keep *k = K;
    FILE *f = k && file ? fopen(file, "wb") : NULL;
    if (!f) return;
    struct { uint64_t kind, at, len; char name[16]; } one;
    uint64_t count = 0;
    size_t blocks = 0, kept_n = 0;
    for (block *b = k->blocks; b; b = b->next) blocks++;
    for (kept *n = k->kept; n; n = n->next) kept_n++;
    const uint64_t part = k->parts;
    fwrite("OSIMAGE2", 1, 8, f);
    fwrite(&part, sizeof part, 1, f);
#ifdef __APPLE__
    count = 4 + blocks + kept_n;
    fwrite(&count, sizeof count, 1, f);
    {   /* the program's image up to the end of its sections, with no bytes: an address in it (a
           text, a routine, a table that is never written) is told from a number by it */
        uint64_t end = (uint64_t)(uintptr_t)&__dso_handle;
        for (int i = 0; i < 3; i++) if ((uint64_t)(uintptr_t)k->sections[i].at + k->sections[i].len > end) end = (uint64_t)(uintptr_t)k->sections[i].at + k->sections[i].len;
        memset(&one, 0, sizeof one);
        one.kind = 3; one.at = (uint64_t)(uintptr_t)&__dso_handle; one.len = end - one.at;
        snprintf(one.name, sizeof one.name, "image");
        fwrite(&one, sizeof one, 1, f);
    }
    static const char *const names[] = { "__data", "__bss", "__common" };
    for (int i = 0; i < 3; i++) {
        memset(&one, 0, sizeof one);
        one.at = (uint64_t)(uintptr_t)k->sections[i].at; one.len = k->sections[i].len;
        snprintf(one.name, sizeof one.name, "%s", names[i]);
        fwrite(&one, sizeof one, 1, f);
    }
#else
    count = 2 + blocks + kept_n;
    fwrite(&count, sizeof count, 1, f);
    memset(&one, 0, sizeof one);
    one.at = (uint64_t)(uintptr_t)__data_start; one.len = (uint64_t)(_edata - __data_start); snprintf(one.name, sizeof one.name, ".data");
    fwrite(&one, sizeof one, 1, f);
    one.at = (uint64_t)(uintptr_t)__bss_start; one.len = (uint64_t)(_end - __bss_start); snprintf(one.name, sizeof one.name, ".bss");
    fwrite(&one, sizeof one, 1, f);
#endif
    block **list = malloc((blocks ? blocks : 1) * sizeof *list);
    size_t n = blocks;
    for (block *b = k->blocks; b && list; b = b->next) list[--n] = b;      /* (the list has the newest first) */
    for (size_t i = 0; list && i < blocks; i++) {
        memset(&one, 0, sizeof one);
        one.kind = 1; one.at = (uint64_t)(uintptr_t)(list[i] + 1); one.len = list[i]->size;
        fwrite(&one, sizeof one, 1, f);
    }
    kept **keeps = malloc((kept_n ? kept_n : 1) * sizeof *keeps);
    n = kept_n;
    for (kept *note = k->kept; note && keeps; note = note->next) keeps[--n] = note;
    for (size_t i = 0; keeps && i < kept_n; i++) {
        memset(&one, 0, sizeof one);
        one.kind = 2; one.at = (uint64_t)(uintptr_t)keeps[i]->memory; one.len = keeps[i]->size;
        fwrite(&one, sizeof one, 1, f);
    }
#ifdef __APPLE__
    for (int i = 0; i < 3; i++) if (k->sections[i].len) state_copy_out(f, k->sections[i].at, k->sections[i].len);
#else
    fwrite(__data_start, 1, (size_t)(_edata - __data_start), f);
    fwrite(__bss_start, 1, (size_t)(_end - __bss_start), f);
#endif
    for (size_t i = 0; list && i < blocks; i++) fwrite(list[i] + 1, 1, list[i]->size, f);
    for (size_t i = 0; keeps && i < kept_n; i++) fwrite(keeps[i]->memory, 1, keeps[i]->size, f);
    free(list);
    free(keeps);
    fclose(f);
}

/* the image's writable sections, as os_image_dump names them; returns how many */
typedef struct { unsigned char *at; size_t len; const char *name; } image_range;
static int image_ranges(keep *k, image_range r[3])
{
#ifdef __APPLE__
    static const char *const names[] = { "__data", "__bss", "__common" };
    for (int i = 0; i < 3; i++) { r[i].at = k->sections[i].at; r[i].len = k->sections[i].len; r[i].name = names[i]; }
    return 3;
#else
    (void)k;
    r[0].at = (unsigned char *)__data_start; r[0].len = (size_t)(_edata - __data_start); r[0].name = ".data";
    r[1].at = (unsigned char *)__bss_start;  r[1].len = (size_t)(_end - __bss_start);    r[1].name = ".bss";
    return 2;
#endif
}

/*
 * A check's tool beside os_image_dump: which bytes of the sections change from one picture to
 * the next, over a whole run.  Called once a picture, it holds the sections against the copy it
 * made the picture before and marks every byte that differs; a part's first picture only makes
 * the copy, so what a part's begin writes is not marked.  os_image_changes_write puts the marks
 * into a file of os_image_dump's form (the marks in place of the bytes: 1 changed), which
 * tools/state_image.py reads with `changed`.  Its memory is the system's, not a part's.
 */
#define g_changes (K->changes)        /* (kept: the program's own variables are put back between the parts) */

void os_image_changes(void)
{
    keep *k = K;
    image_range r[3];
    if (!k) return;
    const int n = image_ranges(k, r);
    const int first = !g_changes.on || g_changes.part != k->parts;
    for (int i = 0; i < n; i++) {
        if (!r[i].len) continue;
        if (!g_changes.was[i]) { g_changes.was[i] = malloc(r[i].len); g_changes.mark[i] = calloc(1, r[i].len); }
        unsigned char *was = g_changes.was[i], *mark = g_changes.mark[i];
        if (!was || !mark) return;
        if (!first) {
            const unsigned char *now = r[i].at;
            size_t at = 0;
            for (; at + 8 <= r[i].len; at += 8) {
                uint64_t a, b;
                memcpy(&a, now + at, 8); memcpy(&b, was + at, 8);
                if (a != b) for (int j = 0; j < 8; j++) if (now[at + j] != was[at + j]) mark[at + j] = 1;
            }
            for (; at < r[i].len; at++) if (now[at] != was[at]) mark[at] = 1;
        }
        state_copy(was, r[i].at, r[i].len);
    }
    g_changes.on = 1; g_changes.part = k->parts;
}

void os_image_changes_write(const char *file)
{
    keep *k = K;
    image_range r[3];
    FILE *f = k && file && g_changes.on ? fopen(file, "wb") : NULL;
    if (!f) return;
    const int n = image_ranges(k, r);
    struct { uint64_t kind, at, len; char name[16]; } one;
    const uint64_t part = 0, count = (uint64_t)n;
    fwrite("OSIMAGE2", 1, 8, f);
    fwrite(&part, sizeof part, 1, f);
    fwrite(&count, sizeof count, 1, f);
    for (int i = 0; i < n; i++) {
        memset(&one, 0, sizeof one);
        one.at = (uint64_t)(uintptr_t)r[i].at; one.len = r[i].len;
        snprintf(one.name, sizeof one.name, "%s", r[i].name);
        fwrite(&one, sizeof one, 1, f);
    }
    for (int i = 0; i < n; i++) if (r[i].len) fwrite(g_changes.mark[i], 1, r[i].len, f);
    fclose(f);
}

/*
 * A check's tool, the third: places filled with a pattern.  The file names them a line each, as
 * tools/state_check.py writes them from the list of what a picture is drawn with and thrown
 * away:  "S <section> <offset> <bytes>"  a variable;  "P <section> <offset>"  the block a
 * variable points at.  After a state is loaded nothing may depend on what these held.
 */
void os_image_fill(const char *file)
{
    keep *k = K;
    FILE *f = k && file ? fopen(file, "r") : NULL;
    if (!f) return;
    image_range r[3];
    const int n = image_ranges(k, r);
    char kind, section[32];
    unsigned long long at, bytes;
    while (fscanf(f, " %c %31s %llu", &kind, section, &at) == 3) {
        bytes = 0;
        if (kind == 'S' && fscanf(f, "%llu", &bytes) != 1) break;
        for (int i = 0; i < n; i++) {
            if (strcmp(section, r[i].name)) continue;
            if (kind == 'S' && at + bytes <= r[i].len) memset(r[i].at + at, 0xa5, (size_t)bytes);
            if (kind == 'P' && at + sizeof(void *) <= r[i].len) {
                void *p;
                memcpy(&p, r[i].at + at, sizeof p);
                for (block *b = k->blocks; b; b = b->next) if ((void *)(b + 1) == p) memset(p, 0xa5, b->size);
            }
        }
    }
    fclose(f);
}

void os_state_restore(void)
{
    keep *k = K;
    k->parts++;
    while (k->blocks) {                                  /* everything a part allocated */
        block *b = k->blocks;
        k->blocks = b->next;
        b->magic = 0;
        free(b);
    }
#ifdef __APPLE__
    for (size_t i = 0; i < 3; ++i)
        if (k->sections[i].len)
            state_copy(k->sections[i].at, k->sections[i].copy, k->sections[i].len);
#else
    memcpy(__data_start, k->data_copy, k->data_len);
    memset(__bss_start, 0, (size_t)(_end - __bss_start));
    uintptr_t *w = (uintptr_t *)(((uintptr_t)__bss_start + sizeof(uintptr_t) - 1) & ~(sizeof(uintptr_t) - 1));
    for (size_t i = 0; i < k->bss_n; i++) w[k->bss_at[i]] = k->bss_val[i];
#endif
}

/* ---- the options, remembered by the place that asks (port.h) ---- */

#define ENV_SLOTS 1024
static struct { const char *name; const char *value; unsigned age; } env_slot[ENV_SLOTS];
static unsigned env_age = 1;

const char *os_getenv(const char *name)
{
    unsigned at = (unsigned)(((uintptr_t)name >> 2) * 2654435761u) >> 22;
    for (int k = 0; k < 4; k++, at = (at + 1) & (ENV_SLOTS - 1)) {
        if (env_slot[at].name == name && env_slot[at].age == env_age) return env_slot[at].value;
        if (env_slot[at].name == name || !env_slot[at].name || env_slot[at].age != env_age) {
            env_slot[at].name = name;
            env_slot[at].value = os_option_now(name);
            env_slot[at].age = env_age;
            return env_slot[at].value;
        }
    }
    return os_option_now(name);
}

int os_setenv(const char *name, const char *value, int overwrite)
{
    env_age++;
    if (!K) return setenv(name, value, overwrite);
    if (overwrite || !os_option(name)) os_option_set(name, value);
    return 0;
}

int os_unsetenv(const char *name)
{
    env_age++;
    if (!K) return unsetenv(name);
    os_option_set(name, NULL);
    return 0;
}

/* ---- the end (port.h) ---- */

void os_end(void)
{
    if (!K) return;
    keep *k = K;
    while (k->blocks) {
        block *b = k->blocks;
        k->blocks = b->next;
        b->magic = 0;
        free(b);
    }
    while (k->kept) {
        kept *note = k->kept;
        k->kept = note->next;
        free(note->memory);
        free(note);
    }
    for (int i = 0; i < PACKS; i++) free(k->pack[i].bytes);
    for (int i = 0; i < SOURCES; i++) if (k->source[i].source) os_source_close(k->source[i].source);
    for (int i = 0; i < 3; i++) { free(k->changes.was[i]); free(k->changes.mark[i]); }
#ifdef __APPLE__
    for (size_t i = 0; i < 3; ++i) if (k->sections[i].copy) munmap(k->sections[i].copy, k->sections[i].len);
#else
    free(k->data_copy); free(k->bss_at); free(k->bss_val);
#endif
    os_options_end();
    memset(env_slot, 0, sizeof env_slot);        /* (the answers remembered are the table's own text) */
    env_age = 1;
    free(k);
    K = NULL;
}
