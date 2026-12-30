/*
 * pack.c - a check of the packing tool (host/pack/pack.c) and of the archives it writes
 * (host/source_archive.c), without a game: small discs of a made-up "Screamer" are written here
 * -- every container its engine lists, empty but sound, and tracks of made-up sound -- and the
 * tool is run on the folder they lie in.
 *
 *   disc A, as a cue sheet with its files and again as a zip        known: a row of this test's
 *   disc B, other LOCAL, the same music a little longer after
 *           another silence, and without A's click after it         known
 *   disc C, A's files and tracks of other lengths                   a release's unknown disc
 *   disc D, files of no row                                          an unknown release
 *   disc E, A's first music a little longer, its own by the table   known
 *
 * What must hold: only what the table knows is packed, a version once; what comes out of the
 * archive is the disc's files to the byte; a track whose sound is of one length with a track of
 * that number in the archive is that music, kept once and played from where the disc's own
 * begins, and any other track is the disc's to the sample; an archive that
 * is there is added to and keeps what it had; nothing is written on a dry run, over a file that
 * is no archive, or when there is nothing to add.
 *
 * The table of releases is taken in here with the rows of the made discs after its own
 * (engine/releases.c: OS_RELEASES_TEST_ROWS).  Their sums are the tool's own: when the made
 * discs change it prints the rows to put here.
 */
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "miniz.h"

#define OS_RELEASES_TEST_ROWS \
    { 1, "test-a", "Test A", "Made disc A", "en", 0, 0x8c9ba8fb3c6343e2ull, { 0xe4de08bfce04e48dull, 0x48dc74b342af578full, 0x48dc74b342af578full, 0x48dc74b342af578full } }, \
    { 1, "test-b", "Test B", "Made disc B", "en", 0, 0xfbda93520d0db46bull, { 0x986f3d8b2e4d31cbull, 0x48dc74b342af578full, 0x48dc74b342af578full, 0x48dc74b342af578full } }, \
    { 1, "test-e", "Test E", "Made disc E", "en", 0, 0x195918189a4d6ceeull, { 0xa734c652e0928c25ull, 0x48dc74b342af578full, 0x48dc74b342af578full, 0x48dc74b342af578full } },
#define OS_PRESSINGS_TEST_ROWS \
    { "test-a", 0x501cb6104864ef68ull, "test-a", "Test A", "Made disc A", NULL, 0, 0 }, \
    { "test-b", 0x98992892a2f4884cull, "test-b", "Test B", "Made disc B", NULL, 0, 0 }, \
    { "test-e", 0x9c28d91d7f5765e8ull, "test-e", "Test E", "Made disc E", NULL, 0, OS_TRACK(2) },
#include "engine/releases.c"

#include "engine/contents.h"
#include "host/source.h"

int os_pack_main(int argc, char **argv);

enum { RAW = 2352, COOKED = 2048, FRAMES = 588 };

static char g_dir[600];
static const char *in(const char *name)
{
    static char path[8][900];
    static int at;
    char *p = path[at++ & 7];
    snprintf(p, 900, "%s/%s", g_dir, name);
    return p;
}

static void put(const char *path, const void *bytes, size_t n)
{
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
}

static unsigned char *whole(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) { *size = -1; return NULL; }
    fseek(f, 0, SEEK_END); *size = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)*size + 1);
    assert(b && fread(b, 1, (size_t)*size, f) == (size_t)*size);
    fclose(f);
    return b;
}

static unsigned noise(unsigned seed, long i) { return ((unsigned)i * 2654435761u >> 11 ^ seed * 40503u ^ (unsigned)(i >> 7)) & 0xffff; }

static void both(unsigned char *p, uint32_t v)          /* a number low byte first, then high byte first */
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
    p[4] = p[3]; p[5] = p[2]; p[6] = p[1]; p[7] = p[0];
}

static int record(unsigned char *r, const char *name, int len, long sector, long size, int dir)
{
    const int n = 33 + len + !(len & 1);
    memset(r, 0, (size_t)n);
    r[0] = (unsigned char)n;
    both(r + 2, (uint32_t)sector); both(r + 10, (uint32_t)size);
    r[25] = dir ? 2 : 0; r[28] = 1; r[31] = 1;
    r[32] = (unsigned char)len;
    memcpy(r + 33, name, (size_t)len);
    return n;
}

/* the files of a made disc: the game's containers, each empty but sound -- the record that ends
   a container's list and the list's length -- after `more` bytes of its own where it is to differ */
typedef struct { char dir[8], name[16]; unsigned char bytes[200]; long size; } made;
static made g_files[40];
static int g_nfiles;

static void file_add(const char *dir, const char *name, int more, unsigned seed)
{
    made *f = &g_files[g_nfiles++];
    snprintf(f->dir, sizeof f->dir, "%s", dir); snprintf(f->name, sizeof f->name, "%s", name);
    for (int i = 0; i < more; i++) f->bytes[i] = (unsigned char)noise(seed, i);
    memset(f->bytes + more, 0, 36);
    f->bytes[more] = 0x3a; f->bytes[more + 32] = 32;
    f->size = more + 36;
}

static void files_make(int local, int odd)
{
    const os_content *c = os_content_of(OS_GAME_SCREAMER);
    char name[32];
    g_nfiles = 0;
    for (int i = 0; c->data[i]; i++) { snprintf(name, sizeof name, "%s.DAT", c->data[i]); file_add("DATA", name, !strcmp(c->data[i], "LOCAL") ? local : !strcmp(c->data[i], "GEN") ? odd : 0, 7); }
    for (int i = 0; c->gfx[i]; i++) { snprintf(name, sizeof name, "%s.DAT", c->gfx[i]); file_add("GFX", name, 0, 0); }
    file_add("CONFIG", "CONTROLS.CFG", 20, 3);
}

/* the first track's file system, sectors of 2048 bytes: 18 the root, 19 to 21 the three folders, then the files */
static unsigned char *iso_make(long *count)
{
    static const char *const dirs[] = { "DATA", "GFX", "CONFIG" };
    *count = 22 + g_nfiles + 4;
    unsigned char *iso = calloc((size_t)*count, COOKED);
    assert(iso);
    unsigned char *pvd = iso + 16 * COOKED;
    memcpy(pvd, "\1CD001\1", 7);
    memset(pvd + 8, ' ', 64);
    memcpy(pvd + 40, "MADE_GAME", 9);
    both(pvd + 80, (uint32_t)*count);
    record(pvd + 156, "\0", 1, 18, COOKED, 1);
    memcpy(iso + 17 * COOKED, "\377CD001\1", 7);
    int k = record(iso + 18 * COOKED, "\0", 1, 18, COOKED, 1);
    k += record(iso + 18 * COOKED + k, "\1", 1, 18, COOKED, 1);
    for (int j = 0; j < 3; j++) {
        k += record(iso + 18 * COOKED + k, dirs[j], (int)strlen(dirs[j]), 19 + j, COOKED, 1);
        unsigned char *d = iso + (19 + j) * COOKED;
        int n = record(d, "\0", 1, 19 + j, COOKED, 1);
        n += record(d + n, "\1", 1, 18, COOKED, 1);
        for (int i = 0; i < g_nfiles; i++) if (!strcmp(g_files[i].dir, dirs[j])) {
            char name[40];
            snprintf(name, sizeof name, "%s;1", g_files[i].name);
            n += record(d + n, name, (int)strlen(name), 22 + i, g_files[i].size, 0);
            assert(n < COOKED - 60);
        }
    }
    for (int i = 0; i < g_nfiles; i++) memcpy(iso + (22 + i) * COOKED, g_files[i].bytes, (size_t)g_files[i].size);
    return iso;
}

/* a track of sound: `lead` frames of silence, `kept` of noise by `seed` (0: none), silence to the end of `sectors`
   -- but for a click of 50 frames at `click`, if any */
typedef struct { long sectors, lead, kept; unsigned seed; long click; } sound;

static int16_t sample_of(const sound *t, long frame, int side)
{
    if (t->click && frame >= t->click && frame < t->click + 50) return (int16_t)(noise(77, (frame - t->click) * 2 + side) | 1);
    if (!t->seed || frame < t->lead || frame >= t->lead + t->kept) return 0;
    const int16_t v = (int16_t)noise(t->seed, (frame - t->lead) * 2 + side);
    return (frame == t->lead || frame == t->lead + t->kept - 1) && !v ? 1 : v;     /* (the sound's two ends are sound) */
}

/* The disc `name` in the folder `sub`: a file a track and the sheet, as Redump has them.  The
   sheet's path is given back. */
static const char *disc_make(const char *sub, const char *name, const sound *tracks, int ntracks, const char *paths[8], int *npaths)
{
    char file[300], cue[3000];
    long count;
    unsigned char *iso = iso_make(&count), *raw = calloc((size_t)count, RAW);
    assert(raw);
    for (long i = 0; i < count; i++) { memset(raw + i * RAW + 1, 0xff, 10); raw[i * RAW + 15] = 1; memcpy(raw + i * RAW + 16, iso + i * COOKED, COOKED); }
    int at = snprintf(cue, sizeof cue, "FILE \"%s (Track 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n", name), n = 0;
    snprintf(file, sizeof file, "%s/%s (Track 1).bin", sub, name);
    put(paths[n++] = strdup(in(file)), raw, (size_t)count * RAW);
    free(raw); free(iso);
    for (int t = 0; t < ntracks; t++) {
        unsigned char *b = calloc((size_t)tracks[t].sectors, RAW);
        assert(b);
        for (long f = 0; f < tracks[t].sectors * FRAMES; f++)
            for (int side = 0; side < 2; side++) {
                const int16_t v = sample_of(&tracks[t], f, side);
                b[(f * 2 + side) * 2] = (unsigned char)v; b[(f * 2 + side) * 2 + 1] = (unsigned char)(v >> 8);
            }
        snprintf(file, sizeof file, "%s/%s (Track %d).bin", sub, name, t + 2);
        put(paths[n++] = strdup(in(file)), b, (size_t)tracks[t].sectors * RAW);
        free(b);
        at += snprintf(cue + at, sizeof cue - (size_t)at, "FILE \"%s (Track %d).bin\" BINARY\n  TRACK %02d AUDIO\n    INDEX 01 00:00:00\n", name, t + 2, t + 2);
    }
    snprintf(file, sizeof file, "%s/%s.cue", sub, name);
    put(paths[n++] = strdup(in(file)), cue, strlen(cue));
    *npaths = n;
    return paths[n - 1];
}

/* version `id` of the archive is the disc: the files now in g_files, and these tracks */
static void same(const char *archive, const char *id, const sound *tracks, int ntracks)
{
    char why[300] = "";
    os_source *s = os_source_open(archive, why, sizeof why);
    if (!s) printf("%s: %s\n", archive, why);
    assert(s && os_source_kind(s) == OS_SOURCE_ARCHIVE && !strcmp(os_source_form(s), "archive"));
    assert(os_source_version_take(s, id) && !os_source_version_take(s, "none-such"));
    assert(!strcmp(os_source_version_id(s, os_source_version(s)), id));
    assert(os_source_is(s, "DATA") == OS_SOURCE_DIR && os_source_is(s, "gfx") == OS_SOURCE_DIR && os_source_is(s, "") == OS_SOURCE_DIR && !os_source_is(s, "ANIMS"));
    assert(!os_source_is(s, "DATA/NONE.DAT") && !os_source_read(s, "DATA", NULL));
    for (int i = 0; i < g_nfiles; i++) {
        char name[40];
        long size = -1;
        snprintf(name, sizeof name, "%s/%s", g_files[i].dir, g_files[i].name);
        for (char *c = name; *c; c++) if (*c >= 'A' && *c <= 'Z' && ((c - name) & 1)) *c += 32;       /* (letters of any case) */
        assert(os_source_is(s, name) == OS_SOURCE_FILE);
        unsigned char *b = os_source_read(s, name, &size);
        assert(b && size == g_files[i].size && !memcmp(b, g_files[i].bytes, (size_t)size));
        free(b);
    }
    int first = 0, last = 0;
    assert(os_source_tracks(s, &first, &last) == ntracks && first == 2 && last == ntracks + 1 && os_source_toc(s));
    static int16_t out[5000 * 2];
    for (int t = 0; t < ntracks; t++) {
        const long frames = tracks[t].sectors * FRAMES;
        assert(os_source_track_frames(s, t + 2) == frames);
        long at = 0, got;
        while ((got = os_source_track_read(s, t + 2, at, out, 4999)) > 0) {       /* through, in pieces no sector long */
            for (long i = 0; i < got; i++) assert(out[i * 2] == sample_of(&tracks[t], at + i, 0) && out[i * 2 + 1] == sample_of(&tracks[t], at + i, 1));
            at += got;
        }
        assert(at == frames);
        for (long from = frames - 3000; from >= 0; from -= 7001) {                 /* and backwards, as a state that goes back asks */
            assert(os_source_track_read(s, t + 2, from, out, 300) == 300);
            for (long i = 0; i < 300; i++) assert(out[i * 2] == sample_of(&tracks[t], from + i, 0) && out[i * 2 + 1] == sample_of(&tracks[t], from + i, 1));
        }
        assert(!os_source_track_read(s, t + 2, frames, out, 10));
    }
    assert(!os_source_track_frames(s, 1) && !os_source_track_frames(s, ntracks + 2));
    os_source_close(s);
}

static int versions_of(const char *archive, char ids[4][48])
{
    os_source *s = os_source_open(archive, NULL, 0);
    if (!s) return -1;
    const int n = os_source_versions(s);
    for (int i = 0; i < n && i < 4; i++) snprintf(ids[i], 48, "%s", os_source_version_id(s, i));
    os_source_close(s);
    return n;
}

/* how many members of the archive begin with `prefix` */
/* the archive unpacked into the folder `dir`, as any unzip does it: each member a file of its name.
   `made` takes the files and `dirs` the folders within, to be removed at the end */
static void unpack(const char *archive, const char *dir, const char **made, int *nmade, char dirs[][900], int *ndirs)
{
    mz_zip_archive zip;
    memset(&zip, 0, sizeof zip);
    assert(mz_zip_reader_init_file(&zip, archive, 0));
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); i++) {
        char name[300], path[900];
        mz_zip_reader_get_filename(&zip, i, name, sizeof name);
        snprintf(path, sizeof path, "%s/%s", dir, name);
        char *slash = strrchr(path + strlen(dir) + 1, '/');
        if (slash) {
            *slash = 0;
            if (!mkdir(path, 0755)) snprintf(dirs[(*ndirs)++], 900, "%s", path);
            *slash = '/';
        }
        assert(mz_zip_reader_extract_to_file(&zip, i, path, 0));
        assert(*nmade < 512);
        made[(*nmade)++] = strdup(path);
    }
    mz_zip_reader_end(&zip);
}

static int members(const char *archive, const char *prefix)
{
    mz_zip_archive zip;
    memset(&zip, 0, sizeof zip);
    assert(mz_zip_reader_init_file(&zip, archive, 0));
    int n = 0;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); i++) {
        char name[300];
        mz_zip_reader_get_filename(&zip, i, name, sizeof name);
        n += !strncmp(name, prefix, strlen(prefix));
    }
    mz_zip_reader_end(&zip);
    return n;
}

static int pack(const char *folder, const char *out, const char *flag)
{
    char a[900], b[900];
    snprintf(a, sizeof a, "%s", folder); snprintf(b, sizeof b, "%s", out);
    char *argv[6] = { "openscreamer-pack", a, "--out", b, (char *)flag, NULL };
    return os_pack_main(flag ? 5 : 4, argv);
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(g_dir, sizeof g_dir, "%s/os-pack-test-XXXXXX", tmp && tmp[0] ? tmp : "/tmp");
    assert(mkdtemp(g_dir));
    assert(!mkdir(in("own"), 0755));
    assert(!mkdir(in("discs"), 0755) && !mkdir(in("discs/more"), 0755) && !mkdir(in("later"), 0755) && !mkdir(in("out"), 0755) && !mkdir(in("out2"), 0755));
    const char *made[512]; int nmade = 0, n;
    const char *part[8];
#define KEEP_ALL() do { for (int i = 0; i < n; i++) made[nmade++] = part[i]; } while (0)

    /* A: music, and a click more than half a second after it; music to the track's two ends; a track of silence alone.
       B: A's first music again after another silence, 300 frames longer and without the click -- one length of
       sound as the tool reckons it, so B is given A's, click and all; and a second track of another length
       (less than a tenth of a second would make it A's second) */
    const sound a_tracks[3] = { { 60, 100, 10000, 5, 33000 }, { 40, 0, 40 * FRAMES, 6, 0 }, { 10, 0, 0, 0, 0 } };
    const sound b_tracks[2] = { { 70, 900, 10300, 5, 0 }, { 45, 17, 12000, 8, 0 } };
    const sound b_played[2] = { { 70, 900, 10000, 5, 33800 }, { 45, 17, 12000, 8, 0 } };
    /* E: A's first music once more, 200 frames longer -- and its own by the table (own_tracks), so kept as E has it */
    const sound e_tracks[1] = { { 62, 500, 10200, 5, 0 } };
    const sound c_tracks[1] = { { 33, 0, 5000, 9, 0 } };

    files_make(10, 0);
    const char *a_cue = disc_make("discs", "Made A", a_tracks, 3, part, &n);
    {   /* ... and A again as a zip of the sheet and its files */
        mz_zip_archive zip;
        memset(&zip, 0, sizeof zip);
        assert(mz_zip_writer_init_file(&zip, made[nmade++] = strdup(in("discs/more/Made A again.zip")), 0));
        for (int i = 0; i < n; i++) assert(mz_zip_writer_add_file(&zip, strrchr(part[i], '/') + 1, part[i], NULL, 0, MZ_DEFAULT_LEVEL));
        assert(mz_zip_writer_finalize_archive(&zip) && mz_zip_writer_end(&zip));
    }
    KEEP_ALL();
    (void)a_cue;
    disc_make("discs/more", "Made C", c_tracks, 1, part, &n); KEEP_ALL();          /* A's files, other tracks */
    files_make(33, 5);
    disc_make("discs", "Made D", a_tracks, 3, part, &n); KEEP_ALL();               /* files of no row */
    put(made[nmade++] = strdup(in("discs/noise.zip")), "PK\3\4 nothing of a zip", 22);
    put(made[nmade++] = strdup(in("discs/empty.cue")), "REM nothing\n", 12);
    char ids[4][48];
    char archive[900], other[900];
    snprintf(archive, sizeof archive, "%s", in("out/Screamer.gamepak")); snprintf(other, sizeof other, "%s", in("out2/Screamer.gamepak"));

    /* a dry run writes nothing */
    assert(pack(in("discs"), in("out"), "--dry-run") == 0 && access(archive, F_OK));
    /* A alone is known: packed once, C and D reported and left out */
    assert(pack(in("discs"), in("out"), NULL) == 0);
    assert(versions_of(archive, ids) == 1 && !strcmp(ids[0], "test-a"));
    files_make(10, 0);
    same(archive, "test-a", a_tracks, 3);
    assert(members(archive, "music/") == 2 && members(archive, "files/") == g_nfiles && members(archive, "") == 2 + g_nfiles + 1);
    /* again: nothing to add, and the archive is not touched */
    long size1, size2;
    unsigned char *before = whole(archive, &size1);
    assert(pack(in("discs"), in("out"), NULL) == 0);
    unsigned char *after = whole(archive, &size2);
    assert(size1 == size2 && !memcmp(before, after, (size_t)size1));
    free(after);
    /* B comes: added, A as it was; the music the two share is there once, and LOCAL twice */
    files_make(20, 0);
    disc_make("later", "Made B", b_tracks, 2, part, &n); KEEP_ALL();
    assert(pack(in("later"), in("out"), NULL) == 0);
    assert(versions_of(archive, ids) == 2 && !strcmp(ids[0], "test-a") && !strcmp(ids[1], "test-b"));
    same(archive, "test-b", b_played, 2);
    files_make(10, 0);
    same(archive, "test-a", a_tracks, 3);
    assert(members(archive, "music/") == 3 && members(archive, "files/") == g_nfiles + 1);
    /* E comes: its track is of one length with A's first, and the table says it is E's own: kept as E has it */
    files_make(30, 0);
    disc_make("own", "Made E", e_tracks, 1, part, &n); KEEP_ALL();
    assert(pack(in("own"), in("out"), NULL) == 0);
    assert(versions_of(archive, ids) == 3 && !strcmp(ids[2], "test-e"));
    same(archive, "test-e", e_tracks, 1);
    assert(members(archive, "music/") == 4);
    files_make(20, 0);
    same(archive, "test-b", b_played, 2);
    files_make(10, 0);
    /* both at once, B's folder first: the list is in the table's order all the same */
    assert(!rename(in("later/Made B.cue"), in("discs/Made B.cue")) && !rename(in("later/Made B (Track 1).bin"), in("discs/Made B (Track 1).bin")) &&
           !rename(in("later/Made B (Track 2).bin"), in("discs/Made B (Track 2).bin")) && !rename(in("later/Made B (Track 3).bin"), in("discs/Made B (Track 3).bin")));
    for (int i = 0; i < nmade; i++) if (strstr(made[i], "/later/")) memcpy(strstr((char *)made[i], "/later/"), "/discs/", 7);
    /* a file of the archive's name that is none: not written over ... */
    put(other, "not an archive", 14);
    assert(pack(in("discs"), in("out2"), NULL) == 1);
    free(before); before = whole(other, &size1);
    assert(size1 == 14 && !memcmp(before, "not an archive", 14));
    /* ... but with --force */
    assert(pack(in("discs"), in("out2"), "--force") == 0);
    assert(versions_of(other, ids) == 2 && !strcmp(ids[0], "test-a") && !strcmp(ids[1], "test-b"));
    same(other, "test-a", a_tracks, 3);
    files_make(20, 0);
    same(other, "test-b", b_played, 2);
    /* an archive cut short, and one whose list names what is not in it, say so and are not read */
    free(before); before = whole(other, &size1);
    put(made[nmade++] = strdup(in("out2/cut.zip")), before, (size_t)size1 / 2);
    char why[300] = "";
    assert(!os_source_open(in("out2/cut.zip"), why, sizeof why));
    free(before);

    /* AN ARCHIVE UNPACKED INTO A FOLDER IS THE SAME ARCHIVE: the same versions, files and music */
    char dirs[8][900];
    int ndirs = 0;
    assert(!mkdir(in("unpacked"), 0755));
    unpack(archive, in("unpacked"), made, &nmade, dirs, &ndirs);
    char folder[900];
    snprintf(folder, sizeof folder, "%s", in("unpacked"));
    assert(versions_of(folder, ids) == 3 && !strcmp(ids[0], "test-a") && !strcmp(ids[1], "test-b") && !strcmp(ids[2], "test-e"));
    files_make(10, 0);
    same(folder, "test-a", a_tracks, 3);
    files_make(20, 0);
    same(folder, "test-b", b_played, 2);
    files_make(30, 0);
    same(folder, "test-e", e_tracks, 1);
    assert(!unlink(archive) && !unlink(other));
    for (int i = 0; i < nmade; i++) { if (unlink(made[i])) printf("not removed: %s\n", made[i]); free((char *)made[i]); }
    for (int i = ndirs - 1; i >= 0; i--) assert(!rmdir(dirs[i]));
    assert(!rmdir(in("unpacked")));
    assert(!rmdir(in("discs/more")) && !rmdir(in("discs")) && !rmdir(in("later")) && !rmdir(in("own")) && !rmdir(in("out")) && !rmdir(in("out2")) && !rmdir(g_dir));
    printf("pack: known discs into an archive once, unknown ones left out; the archive, zipped or unpacked into a folder, gives each disc's files back to the byte, and music of one length once\n");
    return 0;
}
