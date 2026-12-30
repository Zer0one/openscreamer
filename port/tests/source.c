/*
 * source.c - a check of the sources (host/source.c) without a game: a small disc is made here,
 * a file system with a few files on its first track and two tracks of sound after it, and kept
 * in every form a source opens -- a folder; a CHD; cue sheets with a
 * file a track as Redump cuts them (the gap before a track at the head of its own file), with
 * one file for the whole disc, with mode 1 and mode 2 sectors, with the game's folder at the
 * root and below it, under names that say what they are and names that do not.  Every form
 * must give the same files and the same sound, to the byte, as the disc was made with.  What
 * cannot be opened must say why.
 *
 * The discs are made in a folder of the system's temporary ones and removed at the end.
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

#include "host/source.h"
#include "host/source_disc.h"

enum { RAW = 2352, COOKED = 2048, GAP = 150, FRAMES = 588 };

/* the files of the made disc */
typedef struct { const char *dir, *name; long size; unsigned seed; } made;
static const made g_files[] = {
    { "DATA", "GEN.DAT", 5000, 11 }, { "DATA", "LOCAL.DAT", 1, 12 }, { "GFX", "GAME.DAT", 3 * COOKED, 13 },
    { "GFX", "MAP1L.DAT", 70001, 14 }, { "CONFIG", "CONTROLS.CFG", 10, 15 }, { "", "README", 300, 16 },
};
enum { NFILES = sizeof g_files / sizeof g_files[0] };
static const long g_sound[2] = { 400, 333 };            /* sectors of the two tracks of sound, from their INDEX 01 */

static unsigned char byte_of(unsigned seed, long i) { return (unsigned char)((unsigned)i * 2654435761u >> 13 ^ seed * 97u ^ (unsigned)(i >> 8)); }

static void both(unsigned char *p, uint32_t v)          /* a number low byte first, then high byte first */
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
    p[4] = p[3]; p[5] = p[2]; p[6] = p[1]; p[7] = p[0];
}

/* one record of a folder's list; how long it is */
static int record(unsigned char *r, const char *name, int len, long sector, long size, int dir)
{
    const int n = 33 + len + !(len & 1);
    memset(r, 0, (size_t)n);
    r[0] = (unsigned char)n;
    both(r + 2, (uint32_t)sector); both(r + 10, (uint32_t)size);
    r[25] = dir ? 2 : 0;
    r[28] = 1; r[31] = 1;
    r[32] = (unsigned char)len;
    memcpy(r + 33, name, (size_t)len);
    return n;
}

/* The first track's file system as sectors of 2048 bytes: `top` "" for the game's folders at the
   root, or the name of a folder they lie in.  Returns the sectors, *count how many. */
static unsigned char *make_files(const char *top, long *count)
{
    static const char *const dirs[] = { "DATA", "GFX", "CONFIG" };
    const int deep = top[0] != 0;
    /* 16 the volume, 17 the end of the volumes, 18 the root, 19 the top folder if any, then the three folders, then the files */
    long at = 18 + 1 + deep + 3, where[NFILES];
    for (int i = 0; i < NFILES; i++) { where[i] = at; at += (g_files[i].size + COOKED - 1) / COOKED; }
    *count = at + 8;
    unsigned char *iso = calloc((size_t)*count, COOKED);
    assert(iso);
    unsigned char *pvd = iso + 16 * COOKED;
    memcpy(pvd, "\1CD001\1", 7);
    memset(pvd + 8, ' ', 32 + 32);
    memcpy(pvd + 40, "MADE_DISC", 9);
    both(pvd + 80, (uint32_t)*count);
    record(pvd + 156, "\0", 1, 18, COOKED, 1);
    memcpy(iso + 17 * COOKED, "\377CD001\1", 7);
    const long root = 18, topdir = 19, first = 18 + 1 + deep;
    for (int level = 0; level <= deep; level++) {       /* the root, and the folder below it */
        unsigned char *d = iso + (level ? topdir : root) * COOKED;
        int k = 0;
        k += record(d + k, "\0", 1, level ? topdir : root, COOKED, 1);
        k += record(d + k, "\1", 1, root, COOKED, 1);
        if (deep && !level) { k += record(d + k, top, (int)strlen(top), topdir, COOKED, 1); }
        if (level == deep) for (int i = 0; i < 3; i++) k += record(d + k, dirs[i], (int)strlen(dirs[i]), first + i, COOKED, 1);
        for (int i = 0; i < NFILES; i++) if (!g_files[i].dir[0] && level == deep) {
            char name[40];
            snprintf(name, sizeof name, "%s.;1", g_files[i].name);         /* (a name without a dot is kept with one) */
            k += record(d + k, name, (int)strlen(name), where[i], g_files[i].size, 0);
        }
    }
    for (int j = 0; j < 3; j++) {
        unsigned char *d = iso + (first + j) * COOKED;
        int k = 0;
        k += record(d + k, "\0", 1, first + j, COOKED, 1);
        k += record(d + k, "\1", 1, deep ? topdir : root, COOKED, 1);
        for (int i = 0; i < NFILES; i++) if (!strcmp(g_files[i].dir, dirs[j])) {
            char name[40];
            snprintf(name, sizeof name, "%s;1", g_files[i].name);
            k += record(d + k, name, (int)strlen(name), where[i], g_files[i].size, 0);
        }
    }
    for (int i = 0; i < NFILES; i++)
        for (long b = 0; b < g_files[i].size; b++) iso[where[i] * COOKED + b] = byte_of(g_files[i].seed, b);
    return iso;
}

/* The whole disc as sectors of 2352 bytes: the first track in mode 1 or 2, then for each track
   of sound a gap of silence and its samples.  starts[]: the tracks' INDEX 01, in sectors. */
static unsigned char *make_disc(const unsigned char *iso, long count, int mode, long *sectors, long starts[4])
{
    *sectors = count + GAP + g_sound[0] + GAP + g_sound[1];
    unsigned char *disc = calloc((size_t)*sectors, RAW);
    assert(disc);
    for (long i = 0; i < count; i++) {
        unsigned char *s = disc + i * RAW;
        memset(s + 1, 0xff, 10);
        s[15] = (unsigned char)mode;
        memcpy(s + (mode == 2 ? 24 : 16), iso + i * COOKED, COOKED);
    }
    starts[0] = 0; starts[1] = count + GAP; starts[2] = starts[1] + g_sound[0] + GAP; starts[3] = *sectors;
    for (int t = 0; t < 2; t++)
        for (long b = 0; b < g_sound[t] * RAW; b++) disc[starts[t + 1] * RAW + b] = byte_of(40u + (unsigned)t, b);
    return disc;
}

static void put(const char *path, const void *bytes, size_t n)
{
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
}

static char g_dir[600];
static const char *in(const char *name)
{
    static char path[8][900];
    static int at;
    char *p = path[at++ & 7];
    snprintf(p, 900, "%s/%s", g_dir, name);
    return p;
}

/* the source gives the made disc's files; `music`: its two tracks of sound too, else none */
static void same(const char *path, int music, const unsigned char *disc, const long starts[4], const char *form, int kind)
{
    char why[300] = "?";
    os_source *s = os_source_open(path, why, sizeof why);
    if (!s) printf("%s: %s\n", path, why);
    assert(s && !why[0]);
    assert(os_source_kind(s) == kind && !strcmp(os_source_form(s), form) && !strcmp(os_source_path(s), path));
    assert(!strcmp(os_source_volume(s), kind == OS_SOURCE_DISC ? "MADE_DISC" : ""));
    assert(os_source_is(s, "DATA") == OS_SOURCE_DIR && os_source_is(s, "gfx") == OS_SOURCE_DIR && os_source_is(s, "") == OS_SOURCE_DIR);
    assert(!os_source_is(s, "DATA/NONE.DAT") && !os_source_is(s, "NONE/GEN.DAT") && !os_source_read(s, "DATA", NULL));
    for (int i = 0; i < NFILES; i++) {
        char name[80], other[80];
        long size = -1;
        snprintf(name, sizeof name, "%s%s%s", g_files[i].dir, g_files[i].dir[0] ? "/" : "", g_files[i].name);
        snprintf(other, sizeof other, "%s", name);
        for (char *c = other; *c; c++) if (*c >= 'A' && *c <= 'Z' && ((c - other) & 1)) *c += 32;     /* (letters of any case) */
        assert(os_source_is(s, name) == OS_SOURCE_FILE && os_source_is(s, other) == OS_SOURCE_FILE);
        unsigned char *b = os_source_read(s, other, &size);
        assert(b && size == g_files[i].size);
        for (long k = 0; k < size; k++) assert(b[k] == byte_of(g_files[i].seed, k));
        free(b);
        char real[900];
        assert(os_source_real(s, name, real, sizeof real) == !strcmp(form, "folder"));
    }
    int first = -1, last = -1;
    assert(os_source_tracks(s, &first, &last) == (music ? 2 : 0) && first == (music ? 2 : 0) && last == (music ? 3 : 0));
    assert(!os_source_track_frames(s, 1) && !os_source_track_frames(s, 4));
    for (int t = 0; music && t < 2; t++) {
        /* a track ends where the next begins: the gap before the next one is its end */
        const long sectors = starts[t + 2] - starts[t + 1], frames = sectors * FRAMES;
        const unsigned char *bytes = disc + starts[t + 1] * RAW;
        assert(os_source_track_frames(s, t + 2) == frames);
        static int16_t out[3000 * 2];
        /* in pieces of a length that is no sector's, from the start to past the end */
        long at = 0, got;
        while ((got = os_source_track_read(s, t + 2, at, out, 1777)) > 0) {
            for (long i = 0; i < got * 2; i++) assert(out[i] == (int16_t)(bytes[(at * 2 + i) * 2] | bytes[(at * 2 + i) * 2 + 1] << 8));
            at += got;
        }
        assert(at == frames);
        /* and from the middle, as a state that goes back asks */
        assert(os_source_track_read(s, t + 2, 100000, out, 3000) == 3000);
        for (long i = 0; i < 6000; i++) assert(out[i] == (int16_t)(bytes[(200000 + i) * 2] | bytes[(200000 + i) * 2 + 1] << 8));
        assert(os_source_track_read(s, t + 2, frames - 10, out, 3000) == 10 && !os_source_track_read(s, t + 2, frames, out, 10));
    }
    assert(!os_source_track_read(s, 1, 0, (int16_t[4]){ 0 }, 1));
    os_source_close(s);
}

static void refused(const char *path, const char *word)
{
    char why[300] = "";
    os_source *s = os_source_open(path, why, sizeof why);
    if (s || !strstr(why, word)) printf("%s: \"%s\" (expected: %s)\n", path, why, word);
    assert(!s && strstr(why, word));
}

/* the files of a cue sheet and the sheet, packed in a zip as Redump's are */
static void make_zip(const char *zip, const char *const *paths, int n)
{
    mz_zip_archive z;
    memset(&z, 0, sizeof z);
    assert(mz_zip_writer_init_file(&z, zip, 0));
    for (int i = 0; i < n; i++) {
        const char *base = strrchr(paths[i], '/') + 1;
        assert(mz_zip_writer_add_file(&z, base, paths[i], NULL, 0, i & 1 ? MZ_BEST_SPEED : MZ_NO_COMPRESSION));
    }
    assert(mz_zip_writer_finalize_archive(&z) && mz_zip_writer_end(&z));
}

static void be32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static void be64(unsigned char *p, uint64_t v) { be32(p, (uint32_t)(v >> 32)); be32(p + 4, (uint32_t)v); }

/*
 * The disc as a CHD, version 5, not packed (the packed ones are libchdr's own business): a
 * track's sectors with 96 bytes of subcode each, the samples high byte first, every track
 * filled up to four sectors; the gap before a track of sound is in the file and named so.
 */
static void make_chd(const char *path, const unsigned char *disc, const long starts[4], int mode)
{
    enum { UNIT = 2448, PER = 8, HUNK = UNIT * PER };
    long first[3], frames[3], in_file[3], total = 0;
    for (int t = 0; t < 3; t++) {
        first[t] = t ? starts[t] - GAP : 0;
        frames[t] = (t < 2 ? starts[t + 1] - GAP : starts[3]) - first[t];
        in_file[t] = total;
        total += (frames[t] + 3) / 4 * 4;
    }
    const long hunks = (total + PER - 1) / PER, map_at = 124, data_at = ((map_at + hunks * 4) / HUNK + 1) * (long)HUNK;
    const long meta_at = data_at + hunks * HUNK;
    unsigned char *file = calloc((size_t)meta_at + 3 * 200, 1);
    assert(file);
    memcpy(file, "MComprHD", 8);
    be32(file + 8, 124); be32(file + 12, 5);
    be64(file + 32, (uint64_t)hunks * HUNK); be64(file + 40, (uint64_t)map_at); be64(file + 48, (uint64_t)meta_at);
    be32(file + 56, HUNK); be32(file + 60, UNIT);
    for (long h = 0; h < hunks; h++) be32(file + map_at + h * 4, (uint32_t)(data_at / HUNK + h));
    for (int t = 0; t < 3; t++)
        for (long i = 0; i < frames[t]; i++) {
            unsigned char *out = file + data_at + (in_file[t] + i) * UNIT;
            const unsigned char *sector = disc + (first[t] + i) * RAW;
            if (!t) memcpy(out, sector, RAW);
            else for (int b = 0; b < RAW; b += 2) { out[b] = sector[b + 1]; out[b + 1] = sector[b]; }
        }
    long at = meta_at;
    for (int t = 0; t < 3; t++) {
        char text[160];
        const int len = 1 + snprintf(text, sizeof text, "TRACK:%d TYPE:%s SUBTYPE:NONE FRAMES:%ld PREGAP:%d PGTYPE:%s PGSUB:NONE POSTGAP:0",
                                     t + 1, t ? "AUDIO" : mode == 2 ? "MODE2_RAW" : "MODE1_RAW", frames[t], t ? GAP : 0, t ? "VAUDIO" : "MODE1");
        memcpy(file + at, "CHT2", 4);
        be32(file + at + 4, (uint32_t)len | 1u << 24);
        be64(file + at + 8, t < 2 ? (uint64_t)(at + 16 + len) : 0);
        memcpy(file + at + 16, text, (size_t)len);
        at += 16 + len;
    }
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(file, 1, (size_t)at, f) == (size_t)at && !fclose(f));
    free(file);
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    snprintf(g_dir, sizeof g_dir, "%s/os-source-test-XXXXXX", tmp && tmp[0] ? tmp : "/tmp");
    assert(mkdtemp(g_dir));
    char cue[4000];
    int made_files = 0;
    const char *names[160];
#define KEEP(p) (names[made_files++] = strdup(p))

    for (int deep = 0; deep < 2; deep++) {
        long count, sectors, starts[4];
        unsigned char *iso = make_files(deep ? "SCREAMER" : "", &count);
        for (int mode = 1; mode <= 2; mode++) {
            unsigned char *disc = make_disc(iso, count, mode, &sectors, starts);
            char tag[16];
            snprintf(tag, sizeof tag, "%d%d", deep, mode);
            /* a file a track, the gap before a track of sound at the head of its own file */
            char t1[80], t2[80], t3[80], sheet[80], whole[80];
            snprintf(t1, sizeof t1, "Disc %s (Track 1).bin", tag); snprintf(t2, sizeof t2, "Disc %s (Track 2).bin", tag);
            snprintf(t3, sizeof t3, "Disc %s (Track 3).bin", tag); snprintf(sheet, sizeof sheet, "Disc %s.cue", tag);
            put(KEEP(in(t1)), disc, (size_t)count * RAW);
            put(KEEP(in(t2)), disc + count * RAW, (size_t)(GAP + g_sound[0]) * RAW);
            put(KEEP(in(t3)), disc + (starts[1] + g_sound[0]) * RAW, (size_t)(GAP + g_sound[1]) * RAW);
            snprintf(cue, sizeof cue, "REM made for a test\r\nFILE \"%s\" BINARY\r\n  TRACK 01 MODE%d/2352\r\n    INDEX 01 00:00:00\r\n"
                     "FILE \"%s\" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n"
                     "FILE \"%s\" BINARY\r\n  TRACK 03 AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n", t1, mode, t2, t3);
            put(KEEP(in(sheet)), cue, strlen(cue));
            same(in(sheet), 1, disc, starts, "cue/bin", OS_SOURCE_DISC);
            /* ... the same four files packed in a zip: not read, until who wants zips read says so (the packing tool) */
            {
                char zip[80], paths[4][700];
                snprintf(zip, sizeof zip, "Disc %s.zip", tag);
                snprintf(paths[0], 700, "%s", in(t3)); snprintf(paths[1], 700, "%s", in(sheet));
                snprintf(paths[2], 700, "%s", in(t1)); snprintf(paths[3], 700, "%s", in(t2));
                const char *const list[4] = { paths[0], paths[1], paths[2], paths[3] };
                make_zip(KEEP(in(zip)), list, 4);
                if (!os_disc_zip_reader) { refused(in(zip), "not read from a zip"); os_disc_zip_allow(); }
                same(in(zip), 1, disc, starts, "zip", OS_SOURCE_DISC);
            }
            /* ... and the disc as a CHD */
            {
                char chd[80];
                snprintf(chd, sizeof chd, "Disc %s.chd", tag);
                make_chd(KEEP(in(chd)), disc, starts, mode);
                same(in(chd), 1, disc, starts, "chd", OS_SOURCE_DISC);
            }
            /* one file for the whole disc */
            snprintf(whole, sizeof whole, "Whole %s.bin", tag); snprintf(sheet, sizeof sheet, "Whole %s.cue", tag);
            put(KEEP(in(whole)), disc, (size_t)sectors * RAW);
            const long i0 = count, i1 = starts[1], j0 = starts[1] + g_sound[0], j1 = starts[2];
            snprintf(cue, sizeof cue, "FILE \"%s\" BINARY\n  TRACK 01 MODE%d/2352\n    INDEX 01 00:00:00\n"
                     "  TRACK 02 AUDIO\n    INDEX 00 %02ld:%02ld:%02ld\n    INDEX 01 %02ld:%02ld:%02ld\n"
                     "  TRACK 03 AUDIO\n    INDEX 00 %02ld:%02ld:%02ld\n    INDEX 01 %02ld:%02ld:%02ld\n", whole, mode,
                     i0 / 4500, i0 / 75 % 60, i0 % 75, i1 / 4500, i1 / 75 % 60, i1 % 75, j0 / 4500, j0 / 75 % 60, j0 % 75, j1 / 4500, j1 / 75 % 60, j1 % 75);
            put(KEEP(in(sheet)), cue, strlen(cue));
            same(in(sheet), 1, disc, starts, "cue/bin", OS_SOURCE_DISC);
            /* the first track's file by itself, whole sectors: not a disc */
            refused(in(t1), "one track of a disc by itself");
            free(disc);
        }
        /* sectors of 2048 bytes: such a track by itself (an .iso) is not a disc, a cue sheet over one is */
        char name[80], sheet[80];
        snprintf(name, sizeof name, "Files %d.iso", deep); snprintf(sheet, sizeof sheet, "Files %d.cue", deep);
        put(KEEP(in(name)), iso, (size_t)count * COOKED);
        refused(in(name), "one track of a disc by itself");
        snprintf(cue, sizeof cue, "FILE \"%s\" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n", name);
        put(KEEP(in(sheet)), cue, strlen(cue));
        same(in(sheet), 0, NULL, NULL, "cue/bin", OS_SOURCE_DISC);
        /* a file is known by what is in it: the same two under names that say nothing */
        snprintf(name, sizeof name, "image %d", deep); snprintf(sheet, sizeof sheet, "sheet %d.txt", deep);
        put(KEEP(in(name)), iso, (size_t)count * COOKED);
        refused(in(name), "one track of a disc by itself");
        put(KEEP(in(sheet)), cue, strlen(cue));
        same(in(sheet), 0, NULL, NULL, "cue/bin", OS_SOURCE_DISC);
        free(iso);
    }

    /* the same files as a folder, its names in small letters */
    char folder[700];
    snprintf(folder, sizeof folder, "%s", in("folder"));
    assert(!mkdir(folder, 0755) && !mkdir(in("folder/data"), 0755) && !mkdir(in("folder/Gfx"), 0755) && !mkdir(in("folder/CONFIG"), 0755));
    for (int i = 0; i < NFILES; i++) {
        char rel[120];
        snprintf(rel, sizeof rel, "folder/%s%s%s", !strcmp(g_files[i].dir, "DATA") ? "data" : !strcmp(g_files[i].dir, "GFX") ? "Gfx" : g_files[i].dir,
                 g_files[i].dir[0] ? "/" : "", g_files[i].name);
        if (i & 1) for (char *c = strrchr(rel, '/') + 1; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        unsigned char *b = malloc((size_t)g_files[i].size);
        for (long k = 0; k < g_files[i].size; k++) b[k] = byte_of(g_files[i].seed, k);
        put(KEEP(in(rel)), b, (size_t)g_files[i].size);
        free(b);
    }
    same(folder, 0, NULL, NULL, "folder", OS_SOURCE_FOLDER);

    /* that folder in a zip: at its top, or below other folders beside what is no game's; two of them are not chosen between */
    {
        static const char *const top[3][2] = { { "", NULL }, { "Games/Screamer (1995)/", NULL }, { "One/", "Two/" } };
        for (int k = 0; k < 3; k++) {
            char zip[40];
            mz_zip_archive z;
            memset(&z, 0, sizeof z);
            snprintf(zip, sizeof zip, "folder %d.zip", k);
            assert(mz_zip_writer_init_file(&z, KEEP(in(zip)), 0));
            assert(mz_zip_writer_add_mem(&z, "readme.txt", "hello", 5, MZ_BEST_SPEED));
            assert(mz_zip_writer_add_mem(&z, "__MACOSX/Games/Screamer (1995)/DATA/._GEN.DAT", "x", 1, MZ_BEST_SPEED));
            assert(mz_zip_writer_add_mem(&z, "__MACOSX/Games/Screamer (1995)/GFX/._GAME.DAT", "x", 1, MZ_BEST_SPEED));
            for (int t = 0; t < 2 && top[k][t]; t++)
                for (int i = 0; i < NFILES; i++) {
                    char name[200];
                    unsigned char *b = malloc((size_t)g_files[i].size + 1);
                    for (long at = 0; at < g_files[i].size; at++) b[at] = byte_of(g_files[i].seed, at);
                    snprintf(name, sizeof name, "%s%s%s%s", top[k][t], g_files[i].dir, g_files[i].dir[0] ? "/" : "", g_files[i].name);
                    if (i & 1) for (char *c = name + strlen(top[k][t]); *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
                    assert(mz_zip_writer_add_mem(&z, name, b, (size_t)g_files[i].size, i & 2 ? MZ_BEST_SPEED : MZ_NO_COMPRESSION));
                    free(b);
                }
            assert(mz_zip_writer_finalize_archive(&z) && mz_zip_writer_end(&z));
            if (k < 2) same(in(zip), 0, NULL, NULL, "zip", OS_SOURCE_FOLDER);
            else refused(in(zip), "more than one game's folder");
        }
    }

    /* what is not read says why */
    refused(in("nothing.cue"), "not there");
    put(KEEP(in("empty.cue")), "REM nothing\n", 12);
    refused(in("empty.cue"), "not a cue sheet");
    put(KEEP(in("lost.cue")), "FILE \"gone.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n", 66);
    refused(in("lost.cue"), "not beside it");
    put(KEEP(in("wave.cue")), "FILE \"Files 0.iso\" WAVE\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n", 62);
    refused(in("wave.cue"), "not BINARY");
    memset(cue, 7, sizeof cue);
    put(KEEP(in("noise.iso")), cue, sizeof cue);
    refused(in("noise.iso"), "no kind of disc image");
    memcpy(cue, "MComprHD", 8);
    put(KEEP(in("noise.chd")), cue, sizeof cue);
    refused(in("noise.chd"), "cannot be read as a CHD");
    {
        char one[700], two[700];
        snprintf(one, sizeof one, "%s", in("Files 0.iso")); snprintf(two, sizeof two, "%s", in("Files 1.iso"));
        const char *const no_sheet[2] = { one, two };
        make_zip(KEEP(in("files.zip")), no_sheet, 2);
        refused(in("files.zip"), "without a cue sheet");
        snprintf(one, sizeof one, "%s", in("Disc 01.cue")); snprintf(two, sizeof two, "%s", in("Disc 02.cue"));
        make_zip(KEEP(in("sheets.zip")), no_sheet, 2);
        refused(in("sheets.zip"), "holds 2 cue sheets");
        snprintf(two, sizeof two, "%s", in("Disc 01 (Track 1).bin"));
        make_zip(KEEP(in("short.zip")), no_sheet, 2);
        refused(in("short.zip"), "not in the zip with it");
    }
    /* a track's file cut short: the files before the cut are read, one past it is not there to read -- never a crash */
    {
        long count, sectors, starts[4];
        unsigned char *iso = make_files("", &count), *disc = make_disc(iso, count, 1, &sectors, starts);
        put(KEEP(in("Cut (Track 1).bin")), disc, (size_t)count * RAW / 2);
        snprintf(cue, sizeof cue, "FILE \"Cut (Track 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n");
        put(KEEP(in("Cut.cue")), cue, strlen(cue));
        os_source *s = os_source_open(in("Cut.cue"), NULL, 0);
        long size = -1;
        unsigned char *whole = s ? os_source_read(s, "DATA/GEN.DAT", &size) : NULL;
        assert(s && whole && size == g_files[0].size && os_source_is(s, "GFX/MAP1L.DAT") == OS_SOURCE_FILE);
        assert(!os_source_read(s, "GFX/MAP1L.DAT", &size) && !size);           /* (it lies past the cut) */
        free(whole);
        os_source_close(s);
        free(disc); free(iso);
    }

    for (int i = 0; i < made_files; i++) { assert(!unlink(names[i])); free((char *)names[i]); }
    assert(!rmdir(in("folder/data")) && !rmdir(in("folder/Gfx")) && !rmdir(in("folder/CONFIG")) && !rmdir(folder) && !rmdir(g_dir));
    printf("source: a folder, cue sheets and a CHD give the same files and the same sound; so does the folder in a zip, and a disc in a zip for the packing tool alone\n");
    return 0;
}
