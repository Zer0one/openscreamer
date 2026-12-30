/*
 * pack.c - openscreamer-pack: the discs of a game, found in a folder, into one archive.
 *
 *     openscreamer-pack FOLDER [--out DIR] [--dry-run] [--force] [--verbose]
 *
 * FOLDER is read through, the folders in it too, and never written to.  Every image of a disc
 * in it is looked at -- a .cue file with its .bin files, a .chd, and a zip with the cue sheet
 * and its files in it, as Redump's sets are passed on (the program itself does not read such a
 * zip; this tool does) -- and known by what is in it, not by its name: which of the three games
 * it holds, which release its files are (engine/releases.h), which disc of that release its
 * tracks are.  For each game found an archive is written into DIR (the current folder if none
 * is named): "Screamer.gamepak", "Screamer 2.gamepak", "Screamer Rally.gamepak".  An archive is a zip and holds the
 * game's versions, each distinct file and each piece of music once
 * (host/source_archive.h has its form), and the program and the core start any of them from it.
 *
 * WHAT IS PACKED.  Of a disc the game's folders CONFIG, DATA, GFX and ANIMS, file for file, of
 * Screamer's its music driver HMIMDRV.386 too (common/music_awe32.c), and
 * its audio tracks as FLAC: the sound from the first sample that is not silence to the last.
 * The files come out of the archive as the disc had them, to the byte; every version is read
 * back and set against its disc before the archive takes its name.
 *
 * THE SAME MUSIC ONCE.  The discs of a game carry the same recordings, pressed again with other
 * silences, a few samples' shift, a splice of some milliseconds; an archive keeps a recording
 * once.  Two versions' tracks of one number are the same music WHEN THEIR SOUND IS OF ONE
 * LENGTH, and by nothing else: the sound of a track being its longest stretch without half a
 * second of digital silence in it (so that the silence before and after does not count, nor a
 * click that some pressings have seconds after the music), and one length being within a tenth
 * of a second (MUSIC_NEAR; the discs known need 62 ms, and the nearest tracks that are another
 * cut of the music differ by 213 ms).  The version that comes first -- the table's order -- has
 * its track kept, to the sample; the others play that one where their own sound begins.  So
 * from an archive a version may play another pressing's samples of its music; from the disc's
 * image it plays its own.  A track that the table of releases marks as its disc's own
 * (os_pressing.own_tracks: one length with another disc's, and measured to be another transfer)
 * is kept as that disc has it and is no other version's.
 *
 * WHAT IS NOT.  A disc the table of releases does not know -- files of no row, or a known
 * release on a disc whose tracks no row has -- is REPORTED, with the row to add to the table,
 * and not packed: the program starts such a disc from its image with a notice, and an archive
 * holds only what is known.  The same version found twice (a .cue and a .chd of one disc; two
 * discs measured to carry the same music) is taken once.  A disc with files missing or damaged
 * is reported and left out.
 *
 * AN ARCHIVE THAT IS THERE is added to: the versions it has stay as they are, those newly found
 * come in, and the new file takes the old one's place only when it is whole and checked.  A
 * file of that name that is no archive is never written over, and neither is an archive thrown
 * away for a new one, unless --force says so.  --dry-run says what would be done and writes
 * nothing.  Before 0.6.280b an archive was named .zip: one that lies there is not added to, and a
 * line says that renaming it is all it needs.
 *
 * The same code that the program knows a game by: host/source.c reads the images,
 * host/content_look.c looks at the files, engine/releases.c is the table.
 */
#define OS_PORT_IMPL
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "miniz.h"

#include "common/flac_write.h"
#include "engine/contents.h"
#include "engine/releases.h"
#include "host/content_look.h"
#include "host/source.h"
#include "host/source_archive.h"
#include "host/source_disc.h"

enum { SEEN_NOTHING, SEEN_UNREAD, SEEN_NO_GAME, SEEN_INCOMPLETE, SEEN_NEW_RELEASE, SEEN_NEW_DISC, SEEN_TWICE, SEEN_IN_ARCHIVE, SEEN_TAKEN };

typedef struct {
    char path[1024];
    int  state, game, twin;                 /* twin: SEEN_TWICE: the entry that was taken in its place */
    const os_release *release, *nearest;
    const os_pressing *disc;
    int  near_same, near_of, rank;          /* rank: the disc's place among its release's rows */
    uint64_t content, toc, telling[OS_RELEASE_TELLING];
    int  tracks;
    char why[2600];
} entry;

typedef struct { char name[80]; uint64_t size; uint32_t crc; } member;

/* a track's music as the archive has it: the member, its length, and the sound in it (see THE SAME MUSIC ONCE) */
enum { MUSIC_GAP = 22050, MUSIC_NEAR = 4410 };
typedef struct music { int number, own; char member[80], of[48]; long frames, from, sound; } music;

static struct {
    int dry, force, verbose;
    char out[1024];
    entry *seen; int nseen, room;
    char **path; int npaths, proom;
    member *made; int nmade, mroom;
    struct music *music; int nmusic, muroom;
} P;

static void fail(const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    fprintf(stderr, "openscreamer-pack: ");
    vfprintf(stderr, format, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

/* ---- the folder ---- */

static int is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
static int is_file(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }

static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* every file under `dir` that may be a disc's image, by how its name ends: the look inside decides */
static void walk(const char *dir, int deep)
{
    DIR *d = deep < 32 ? opendir(dir) : NULL;
    struct dirent *e;
    char **name = NULL; int n = 0, room = 0;
    while (d && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        if (n == room) { room = room ? room * 2 : 64; name = realloc(name, (size_t)room * sizeof *name); if (!name) exit(1); }
        name[n++] = strdup(e->d_name);
    }
    if (d) closedir(d);
    qsort(name, (size_t)n, sizeof *name, by_name);
    for (int i = 0; i < n; i++) {
        char path[1024];
        const char *dot = strrchr(name[i], '.');
        if (snprintf(path, sizeof path, "%s/%s", dir, name[i]) < (int)sizeof path) {
            if (is_dir(path)) walk(path, deep + 1);
            else if (dot && (!strcasecmp(dot, ".cue") || !strcasecmp(dot, ".chd") || !strcasecmp(dot, ".zip"))) {
                if (P.npaths == P.proom) { P.proom = P.proom ? P.proom * 2 : 64; P.path = realloc(P.path, (size_t)P.proom * sizeof *P.path); if (!P.path) exit(1); }
                P.path[P.npaths++] = strdup(path);
            }
        }
        free(name[i]);
    }
    free(name);
}

/* ---- a look at one image ---- */

static const char *letters_of(int game) { return game == OS_GAME_RALLY ? "sr" : game == OS_GAME_SCREAMER2 ? "s2" : "s1"; }

static entry *entry_new(const char *path)
{
    if (P.nseen == P.room) { P.room = P.room ? P.room * 2 : 64; P.seen = realloc(P.seen, (size_t)P.room * sizeof *P.seen); if (!P.seen) exit(1); }
    entry *e = &P.seen[P.nseen++];
    memset(e, 0, sizeof *e);
    snprintf(e->path, sizeof e->path, "%s", path);
    return e;
}

static void look(const char *path)
{
    char why[500] = "";
    os_source *s = os_source_open(path, why, sizeof why);
    if (s && os_source_kind(s) == OS_SOURCE_ARCHIVE) { os_source_close(s); return; }       /* (an archive of ours: no disc) */
    entry *e = entry_new(path);
    if (!s) { e->state = SEEN_UNREAD; snprintf(e->why, sizeof e->why, "%s", why); return; }
    e->game = os_content_game(s);
    if (!e->game) { e->state = SEEN_NO_GAME; os_source_close(s); return; }
    const os_content *content = os_content_of(e->game);
    os_content_where where;
    os_content_where_of(&where, s, path, e->game);
    os_content_state found = { .hi = 1 };
    os_content_scan(&where, content, 0, 1, &found);
    e->toc = os_source_toc(s);
    e->tracks = os_source_tracks(s, NULL, NULL);
    e->content = found.sum;
    memcpy(e->telling, found.telling, sizeof e->telling);
    e->release = found.nbad ? NULL : os_release_of(e->game, e->content);
    if (e->release && e->toc) {         /* which disc of the release: by its tracks, and by the file that tells two with the same tracks apart */
        const char *file = os_pressing_file(e->release, e->toc);
        long n = 0;
        unsigned char *b = file ? os_source_read(s, file, &n) : NULL;
        e->disc = os_pressing_of(e->release, e->toc, b ? os_content_sum((uint64_t)n, b, (size_t)n) : 0);
        if (file && !e->disc) snprintf(e->why, sizeof e->why, "its tracks are a known disc's, its %s is not", file);
        free(b);
    }
    os_source_close(s);
    if (found.nbad) { e->state = SEEN_INCOMPLETE; snprintf(e->why, sizeof e->why, "%d of the game's files are missing or damaged:%s", found.nbad, found.bad); return; }
    if (!e->release) { e->state = SEEN_NEW_RELEASE; e->nearest = os_release_nearest(e->game, e->telling, &e->near_same, &e->near_of); return; }
    if (!e->disc) { e->state = SEEN_NEW_DISC; return; }
    for (const os_pressing *p = os_pressing_next(e->release, NULL); p && p != e->disc; p = os_pressing_next(e->release, p)) e->rank++;
    e->state = SEEN_TAKEN;
}

/* ---- the archive written ---- */

static const member *made_find(const char *name)
{
    for (int i = 0; i < P.nmade; i++) if (!strcmp(P.made[i].name, name)) return &P.made[i];
    return NULL;
}

/* A member of this name and these bytes into the archive, once.  0: it could not be written, or
   another file is there under the name. */
static int member_put(mz_zip_archive *zip, mz_zip_archive *old, const char *name, const void *bytes, size_t size)
{
    const uint32_t crc = (uint32_t)mz_crc32(MZ_CRC32_INIT, bytes, size);
    const member *m = made_find(name);
    uint64_t has_size = 0; uint32_t has_crc = 0; int has = 0;
    if (m) { has = 1; has_size = m->size; has_crc = m->crc; }
    else if (old) {
        const int at = mz_zip_reader_locate_file(old, name, NULL, MZ_ZIP_FLAG_CASE_SENSITIVE);
        mz_zip_archive_file_stat st;
        if (at >= 0 && mz_zip_reader_file_stat(old, (mz_uint)at, &st)) { has = 1; has_size = st.m_uncomp_size; has_crc = st.m_crc32; }
    }
    if (has) {
        if (has_size == size && has_crc == crc) return 1;
        fail("two different files would be kept as \"%s\": nothing is written (please report this)", name);
        return 0;
    }
    /* (miniz is built without the clock: no member carries a date, and the same discs make the same archive) */
    if (!mz_zip_writer_add_mem_ex_v2(zip, name, bytes, size, NULL, 0, MZ_NO_COMPRESSION, 0, 0, NULL, NULL, 0, NULL, 0)) {
        fail("\"%s\" could not be written into the archive (%s)", name, mz_zip_get_error_string(mz_zip_get_last_error(zip)));
        return 0;
    }
    if (P.nmade == P.mroom) { P.mroom = P.mroom ? P.mroom * 2 : 256; P.made = realloc(P.made, (size_t)P.mroom * sizeof *P.made); if (!P.made) exit(1); }
    member *n = &P.made[P.nmade++];
    snprintf(n->name, sizeof n->name, "%s", name);
    n->size = size; n->crc = crc;
    return 1;
}

typedef struct { char *text; size_t n, room; } text;

static void text_add(text *t, const char *format, ...)
{
    char line[1400];
    va_list ap;
    va_start(ap, format);
    const int n = vsnprintf(line, sizeof line, format, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof line) return;
    if (t->n + (size_t)n + 1 > t->room) { t->room = (t->room + (size_t)n + 1) * 2; t->text = realloc(t->text, t->room); if (!t->text) exit(1); }
    memcpy(t->text + t->n, line, (size_t)n + 1);
    t->n += (size_t)n;
}

/* lines as they stand, of any length; a line's end is put where there is none */
static void text_cat(text *t, const char *lines)
{
    const size_t n = strlen(lines);
    if (t->n + n + 2 > t->room) { t->room = (t->room + n + 2) * 2; t->text = realloc(t->text, t->room); if (!t->text) exit(1); }
    memcpy(t->text + t->n, lines, n + 1);
    t->n += n;
    if (n && lines[n - 1] != '\n') { t->text[t->n++] = '\n'; t->text[t->n] = 0; }
}

typedef struct { char **name; int n, room; } names;
static void name_add(void *ctx, const char *name, long size)
{
    names *l = ctx;
    (void)size;
    if (l->n == l->room) { l->room = l->room ? l->room * 2 : 128; l->name = realloc(l->name, (size_t)l->room * sizeof *l->name); if (!l->name) exit(1); }
    l->name[l->n++] = strdup(name);
}

/* the names of what is packed of a disc: the game's folders, and Screamer's music driver beside them (common/music_awe32.c) */
static void names_of(os_source *s, int game, names *l)
{
    static const char *const folders[] = { "CONFIG", "DATA", "GFX", "ANIMS" };
    for (int f = 0; f < 4; f++) os_source_list(s, folders[f], name_add, l);
    if (game == OS_GAME_SCREAMER && os_source_is(s, "HMIMDRV.386")) name_add(l, "HMIMDRV.386", 0);
}

/* The sound of a track: its longest stretch with no half second of digital silence in it. */
static void sound_of(const int16_t *pcm, long frames, long *from, long *length)
{
    long start = -1, last = -1, zeros = MUSIC_GAP;
    *from = 0; *length = 0;
    for (long i = 0; i <= frames; i++) {
        if (i < frames && (pcm[i * 2] || pcm[i * 2 + 1])) {
            if (zeros >= MUSIC_GAP) {
                if (start >= 0 && last + 1 - start > *length) { *from = start; *length = last + 1 - start; }
                start = i;
            }
            zeros = 0; last = i;
        } else zeros++;
    }
    if (start >= 0 && last + 1 - start > *length) { *from = start; *length = last + 1 - start; }
}

/* (own: the track is its disc's own by the table, and no other version's music) */
static void music_add(int number, const char *member, const char *of, long frames, long from, long sound, int own)
{
    for (int i = 0; i < P.nmusic; i++) {
        music *m = &P.music[i];
        if (m->number == number && !strcmp(m->member, member) && m->own == own && (!own || !strcmp(m->of, of))) { if (frames > m->frames) m->frames = frames; return; }
    }
    if (P.nmusic == P.muroom) { P.muroom = P.muroom ? P.muroom * 2 : 64; P.music = realloc(P.music, (size_t)P.muroom * sizeof *P.music); if (!P.music) exit(1); }
    music *m = &P.music[P.nmusic++];
    memset(m, 0, sizeof *m);
    m->number = number; m->frames = frames; m->from = from; m->sound = sound; m->own = own;
    snprintf(m->member, sizeof m->member, "%s", member); snprintf(m->of, sizeof m->of, "%s", of);
}

/* the table's row of a version of the game; NULL: a version of a table with other rows */
static const os_pressing *disc_of(int game, const char *id)
{
    for (const os_release *r = os_release_next(game, NULL); r; r = os_release_next(game, r))
        for (const os_pressing *p = os_pressing_next(r, NULL); p; p = os_pressing_next(r, p)) if (!strcmp(p->version, id)) return p;
    return NULL;
}

/* the music of the versions an archive has, from their lines of its list */
static void music_of(int game, const char *id, const char *lines)
{
    const os_pressing *disc = disc_of(game, id);
    for (const char *l = lines; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        int number = 0; long frames = 0, lead = 0, kept = 0, from = 0, sound = 0; char member[80];
        if (sscanf(l, "track %d %ld %ld %ld %79s %ld %ld", &number, &frames, &lead, &kept, member, &from, &sound) == 7)
            music_add(number, member, id, kept, from, sound, disc && number < 32 && (disc->own_tracks >> number & 1));
    }
}

/* the music in the archive that a track of this number and this length of sound is: the nearest in length */
static const music *music_like(int number, long sound)
{
    const music *best = NULL;
    long off = MUSIC_NEAR + 1;
    for (int i = 0; i < P.nmusic; i++) {
        const music *m = &P.music[i];
        const long d = m->sound > sound ? m->sound - sound : sound - m->sound;
        if (m->number == number && !m->own && d < off) { best = m; off = d; }
    }
    return best;
}

/* a track's samples, all of them; NULL: unread */
static int16_t *track_whole(os_source *s, int track, long frames)
{
    int16_t *pcm = malloc((size_t)(frames ? frames : 1) * 4);
    long at = 0, got = 1;
    while (pcm && at < frames && got > 0) { got = os_source_track_read(s, track, at, pcm + at * 2, frames - at < 44100 ? frames - at : 44100); at += got; }
    if (pcm && at != frames) { free(pcm); pcm = NULL; }
    return pcm;
}

/* One disc into the archive: its files and its music as members, and its lines of the list. */
static int version_put(mz_zip_archive *zip, mz_zip_archive *old, const entry *e, text *list)
{
    char why[500] = "";
    os_source *s = os_source_open(e->path, why, sizeof why);
    if (!s) { fail("\"%s\" cannot be read again: %s", e->path, why); return 0; }
    int ok = 1;
    char name[200];
    os_version_name(e->release, e->disc->version, name, sizeof name);          /* (as it is chosen: by all its discs' names) */
    text_add(list, "version %s\nname %s\nrelease %s\ntoc %016llx\n", e->disc->version, name, e->release->id, (unsigned long long)e->toc);
    names files = { 0 };
    names_of(s, e->game, &files);
    qsort(files.name, (size_t)files.n, sizeof *files.name, by_name);
    uint64_t bytes_in = 0;
    for (int i = 0; ok && i < files.n; i++) {
        long size = 0;
        unsigned char *b = os_source_read(s, files.name[i], &size);
        if (!b) { fail("\"%s\" of \"%s\" cannot be read", files.name[i], e->path); ok = 0; break; }
        const char *slash = strrchr(files.name[i], '/');
        char name[80];
        if (strchr(files.name[i], ' ') || snprintf(name, sizeof name, "files/%016llx-%s", (unsigned long long)os_content_sum((uint64_t)size, b, (size_t)size),
                                                   slash ? slash + 1 : files.name[i]) >= (int)sizeof name) {
            fail("\"%s\" of \"%s\": a name the archive's list cannot hold", files.name[i], e->path); ok = 0;
        } else {
            ok = member_put(zip, old, name, b, (size_t)size);
            text_add(list, "file %s %ld %s\n", files.name[i], size, name);
            bytes_in += (uint64_t)size;
        }
        free(b);
    }
    printf("    %d files, %.1f MB\n", files.n, (double)bytes_in / 1048576.0);
    fflush(stdout);
    for (int i = 0; i < files.n; i++) free(files.name[i]);
    free(files.name);
    int first = 0, last = 0, stored = 0, shared = 0;
    os_source_tracks(s, &first, &last);
    for (int t = first; ok && t && t <= last; t++) {
        const long frames = os_source_track_frames(s, t);
        if (!frames) continue;
        int16_t *pcm = track_whole(s, t, frames);
        if (!pcm) { fail("track %d of \"%s\" cannot be read", t, e->path); ok = 0; break; }
        long lead = 0, end = frames, from = 0, sound = 0;
        while (lead < frames && !pcm[lead * 2] && !pcm[lead * 2 + 1]) lead++;
        while (end > lead && !pcm[end * 2 - 2] && !pcm[end * 2 - 1]) end--;
        const long kept = end - lead;
        sound_of(pcm, frames, &from, &sound);
        const int own = t < 32 && (e->disc->own_tracks >> t & 1);
        const music *like = kept && !own ? music_like(t, sound) : NULL;
        if (!kept) text_add(list, "track %d %ld 0 0 -\n", t, frames);
        else if (like) {
            /* the music is in the archive: played from where this disc's sound begins, as far as the track goes */
            long at = from - like->from, take = like->frames;
            if (at < 0) at = 0;
            if (take > frames - at) take = frames - at;
            printf("    track %2d: %7.1f s, the music of %s's track %d (its sound %+ld samples against that one's)\n", t, (double)frames / 44100.0, like->of, t, sound - like->sound);
            text_add(list, "track %d %ld %ld %ld %s %ld %ld\n", t, frames, at, take, like->member, like->from, like->sound);
            shared++;
        } else {
            char name[80];
            snprintf(name, sizeof name, "music/%016llx.flac", (unsigned long long)os_content_sum((uint64_t)kept, (const unsigned char *)(pcm + lead * 2), (size_t)kept * 4));
            const int there = made_find(name) || (old && mz_zip_reader_locate_file(old, name, NULL, MZ_ZIP_FLAG_CASE_SENSITIVE) >= 0);
            if (!there) {
                size_t size = 0;
                unsigned char *flac = os_flac_encode(pcm + lead * 2, kept, 2, 44100, &size);
                if (!flac) { fail("track %d of \"%s\": no memory to pack it", t, e->path); ok = 0; }
                else ok = member_put(zip, old, name, flac, size);
                printf("    track %2d: %7.1f s, %5.1f MB as FLAC%s\n", t, (double)frames / 44100.0, (double)size / 1048576.0, own ? " (this disc's own, by the table)" : "");
                free(flac);
                stored++;
            } else { printf("    track %2d: %7.1f s, to the sample a track already in the archive\n", t, (double)frames / 44100.0); shared++; }
            music_add(t, name, e->disc->version, kept, from - lead, sound, own);
            text_add(list, "track %d %ld %ld %ld %s %ld %ld\n", t, frames, lead, kept, name, from - lead, sound);
        }
        fflush(stdout);
        free(pcm);
    }
    if (ok && stored + shared) printf("    music: %d tracks kept, %d that the archive has\n", stored, shared);
    os_source_close(s);
    return ok;
}

/* A version of the written archive set against the disc it was packed from: every file to the
   byte; every track of the disc's length, and its music the disc's by the rule it was packed
   by -- to the sample where the track is this disc's own, of one length of sound where it is
   another version's. */
static int version_check(const char *archive, const entry *e)
{
    char why[500] = "";
    os_source *a = os_source_open(archive, why, sizeof why), *d = os_source_open(e->path, NULL, 0);
    int ok = a && d && os_source_version_take(a, e->disc->version) && os_source_toc(a) == os_source_toc(d);
    names files = { 0 }, packed = { 0 };
    if (ok) { names_of(d, e->game, &files); names_of(a, e->game, &packed); }
    ok = ok && files.n == packed.n;
    for (int i = 0; ok && i < files.n; i++) {
        long n1 = 0, n2 = 0;
        unsigned char *b1 = os_source_read(d, files.name[i], &n1), *b2 = os_source_read(a, files.name[i], &n2);
        ok = b1 && b2 && n1 == n2 && !memcmp(b1, b2, (size_t)n1);
        free(b1); free(b2);
    }
    for (int i = 0; i < files.n; i++) free(files.name[i]);
    for (int i = 0; i < packed.n; i++) free(packed.name[i]);
    free(files.name); free(packed.name);
    int first = 0, last = 0, first2 = 0, last2 = 0;
    ok = ok && os_source_tracks(d, &first, &last) == os_source_tracks(a, &first2, &last2) && first == first2 && last == last2;
    for (int t = first; ok && t && t <= last; t++) {
        const long frames = os_source_track_frames(d, t);
        ok = frames == os_source_track_frames(a, t);
        int16_t *x = ok ? track_whole(d, t, frames) : NULL, *y = ok ? track_whole(a, t, frames) : NULL;
        ok = ok && x && y;
        if (ok && memcmp(x, y, (size_t)frames * 4)) {
            long from = 0, sound = 0, from2 = 0, sound2 = 0;
            sound_of(x, frames, &from, &sound); sound_of(y, frames, &from2, &sound2);
            ok = sound && sound2 && sound - sound2 <= MUSIC_NEAR && sound2 - sound <= MUSIC_NEAR;
            if (!ok) snprintf(why, sizeof why, "track %d is not the disc's music", t);
        }
        free(x); free(y);
    }
    if (a) os_source_close(a);
    if (d) os_source_close(d);
    if (!ok) fail("version %s read back from the archive is not what \"%s\" has%s%s: the archive is not kept", e->disc->version, e->path, why[0] ? ": " : "", why);
    return ok;
}

static int version_in(os_archive *a, const char *id)
{
    for (int i = 0; a && i < os_archive_versions(a); i++) if (!strcmp(os_archive_version_id(a, i), id)) return i;
    return -1;
}

/* The archive of one game: what is there kept, `add` put in.  1: written (or nothing to do). */
static int archive_write(int game, entry **add, int nadd, const char *path, os_archive *old)
{
    char part[1100];
    mz_zip_archive zip, from;
    int have_old = 0, ok = 1;
    snprintf(part, sizeof part, "%s.part", path);
    remove(part);
    memset(&zip, 0, sizeof zip); memset(&from, 0, sizeof from);
    P.nmade = 0; P.nmusic = 0;
    for (int i = 0; old && i < os_archive_versions(old); i++) music_of(game, os_archive_version_id(old, i), os_archive_version_text(old, i));
    if (!mz_zip_writer_init_file_v2(&zip, part, 0, 0)) { fail("\"%s\" cannot be written (%s)", part, mz_zip_get_error_string(mz_zip_get_last_error(&zip))); return 0; }
    if (old) {
        have_old = mz_zip_reader_init_file(&from, path, 0);
        ok = have_old;
        for (mz_uint i = 0; ok && i < mz_zip_reader_get_num_files(&from); i++) {
            char name[300];
            mz_zip_reader_get_filename(&from, i, name, sizeof name);
            if (strcmp(name, OS_ARCHIVE_LIST)) ok = mz_zip_writer_add_from_zip_reader(&zip, &from, i);
        }
        if (!ok) fail("\"%s\" cannot be read through to add to it", path);
    }
    /* the list: the versions in the table's order, a new one's lines made here, an old one's as they stand */
    text list = { 0 }, *made = calloc((size_t)(nadd ? nadd : 1), sizeof *made);
    text_add(&list, "%s\ngame %s\n", OS_ARCHIVE_HEAD, os_content_slug(game));
    for (int i = 0; ok && i < nadd; i++) {
        printf("  %s: %s (%s)\n", add[i]->disc->version, add[i]->disc->name, add[i]->path);
        fflush(stdout);
        ok = version_put(&zip, have_old ? &from : NULL, add[i], &made[i]);
    }
    char *told = calloc(old ? (size_t)os_archive_versions(old) + 1 : 1, 1);
    for (const os_release *r = os_release_next(game, NULL); ok && r; r = os_release_next(game, r))
        for (const os_pressing *p = os_pressing_next(r, NULL); p; p = os_pressing_next(r, p)) {
            int at = -1;
            for (int i = 0; i < nadd; i++) if (add[i]->disc == p) at = i;
            if (at >= 0) { text_cat(&list, made[at].text); continue; }
            const int was = version_in(old, p->version);
            if (was >= 0 && !told[was]) { text_cat(&list, os_archive_version_text(old, was)); told[was] = 1; }
        }
    for (int i = 0; ok && old && i < os_archive_versions(old); i++)         /* (versions of a table that had other rows: kept, after the rest) */
        if (!told[i]) text_cat(&list, os_archive_version_text(old, i));
    ok = ok && mz_zip_writer_add_mem_ex_v2(&zip, OS_ARCHIVE_LIST, list.text, list.n, NULL, 0, MZ_NO_COMPRESSION, 0, 0, NULL, NULL, 0, NULL, 0);
    ok = ok && mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    if (have_old) mz_zip_reader_end(&from);
    for (int i = 0; i < nadd; i++) free(made[i].text);
    free(made); free(list.text); free(told);
    if (ok) {
        printf("  checking what was written against the discs ...\n");
        fflush(stdout);
        for (int i = 0; ok && i < nadd; i++) ok = version_check(part, add[i]);
    }
    if (!ok) { remove(part); return 0; }
#ifdef _WIN32
    remove(path);
#endif
    if (rename(part, path)) { fail("\"%s\" is written and checked, and cannot be given the name \"%s\"", part, path); return 0; }
    return 1;
}

/* ---- what was found, said ---- */

static void report(void)
{
    int none = 0;
    for (int i = 0; i < P.nseen; i++) {
        const entry *e = &P.seen[i];
        switch (e->state) {
        case SEEN_UNREAD:
            if (P.verbose) printf("%s\n    not read: %s\n", e->path, e->why);
            none++; break;
        case SEEN_NO_GAME:
            if (P.verbose) printf("%s\n    a disc with none of the three games on it\n", e->path);
            none++; break;
        case SEEN_INCOMPLETE:
            printf("%s\n    %s, NOT PACKED: %s\n", e->path, os_content_name(e->game), e->why); break;
        case SEEN_NEW_RELEASE: {
            const char *const *t = os_release_telling(e->game);
            printf("%s\n    %s, NOT PACKED: its files are no known release's", e->path, os_content_name(e->game));
            if (e->nearest) printf(" (nearest: %s, %d of the %d containers that tell releases apart are the same)", e->nearest->name, e->near_same, e->near_of);
            printf(".\n    The program starts it from the image with a notice. The rows for engine/releases.c:\n");
            printf("      { %d, \"%s-NAME\", \"NAME\", \"DISCS\", \"LANGUAGE\", 0, 0x%016llxull, {", e->game, letters_of(e->game), (unsigned long long)e->content);
            for (int k = 0; t && t[k]; k++) printf("%s 0x%016llxull", k ? "," : "", (unsigned long long)e->telling[k]);
            printf(" } },\n      { \"%s-NAME\", 0x%016llxull, \"VERSION\", \"NAME\", \"DISC\" },\n", letters_of(e->game), (unsigned long long)e->toc);
            break; }
        case SEEN_NEW_DISC:
            printf("%s\n    %s, release %s, NOT PACKED: ", e->path, os_content_name(e->game), e->release->name);
            if (!e->toc) printf("it has no audio tracks, and a disc is known by them.\n");
            else if (e->why[0]) printf("%s: another disc with the same game files and tracks' lengths.\n"
                                       "    The program starts it from the image with a notice. A row for it in engine/releases.c names that file's sum.\n", e->why);
            else printf("its files are the release's, its tracks no known disc's (another cut of the music?).\n"
                        "    The program starts it from the image with a notice. The row for engine/releases.c:\n"
                        "      { \"%s\", 0x%016llxull, \"VERSION\", \"NAME\", \"DISC\" },\n", e->release->id, (unsigned long long)e->toc);
            break;
        case SEEN_TWICE:
            printf("%s\n    %s, %s (%s): the same version as \"%s\", taken once\n", e->path, os_content_name(e->game), e->disc->name, e->disc->version, P.seen[e->twin].path); break;
        case SEEN_IN_ARCHIVE:
            printf("%s\n    %s, %s (%s): already in the archive\n", e->path, os_content_name(e->game), e->disc->name, e->disc->version); break;
        case SEEN_TAKEN:
            printf("%s\n    %s, %s (%s), %d audio tracks\n", e->path, os_content_name(e->game), e->disc->name, e->disc->version, e->tracks); break;
        default: break;
        }
    }
    if (none && !P.verbose) printf("%d other file%s no disc with one of the three games (--verbose names them)\n", none, none == 1 ? " is" : "s are");
    fflush(stdout);
}

static int usage(int code)
{
    printf("openscreamer-pack FOLDER [--out DIR] [--dry-run] [--force] [--verbose]\n\n"
           "Looks through FOLDER, and the folders in it, for images of the discs of Screamer, Screamer 2\n"
           "and Screamer Rally -- .cue with its .bin files, .chd, and zips with a cue sheet and its files\n"
           "(Redump's sets) -- and writes one archive a game into DIR (the current folder if none is\n"
           "named): \"Screamer." OS_ARCHIVE_EXTENSION "\", \"Screamer 2." OS_ARCHIVE_EXTENSION "\", \"Screamer Rally." OS_ARCHIVE_EXTENSION "\", each with every version\n"
           "of the game that was found. OpenScreamer starts a game from its archive.\n\n"
           "FOLDER is only read. A disc is known by what is on it, not by its name; one the program's\n"
           "table of releases does not know is reported and not packed. An archive that is there is\n"
           "added to.\n\n"
           "  --out DIR    where the archives go\n"
           "  --dry-run    say what would be done, write nothing\n"
           "  --force      write an archive anew from what is found now, over whatever has its name\n"
           "  --verbose    also name the files that are no disc of the three games\n");
    return code;
}

int os_pack_main(int argc, char **argv)
{
    const char *folder = NULL;
    for (int i = 0; i < P.npaths; i++) free(P.path[i]);
    free(P.path); free(P.seen); free(P.made);
    memset(&P, 0, sizeof P);
    strcpy(P.out, ".");
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) return usage(0);
        else if (!strcmp(argv[i], "--dry-run")) P.dry = 1;
        else if (!strcmp(argv[i], "--force")) P.force = 1;
        else if (!strcmp(argv[i], "--verbose")) P.verbose = 1;
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) snprintf(P.out, sizeof P.out, "%s", argv[++i]);
        else if (argv[i][0] == '-' || folder) { fail("\"%s\": not understood", argv[i]); return usage(2); }
        else folder = argv[i];
    }
    if (!folder) return usage(2);
    if (!is_dir(folder)) { fail("\"%s\" is no folder", folder); return 1; }
    if (!is_dir(P.out)) { fail("\"%s\" is no folder: the archives are written into one that is there", P.out); return 1; }
    os_disc_zip_allow();
    walk(folder, 0);
    for (int i = 0; i < P.npaths; i++) look(P.path[i]);

    int code = 0, wrote = 0;
    char line[3][1400] = { "", "", "" }, renamed[3][1300] = { "", "", "" };
    entry **add = calloc((size_t)(P.nseen ? P.nseen : 1), sizeof *add);
    for (int game = OS_GAME_SCREAMER; game <= OS_GAME_RALLY; game++) {
        char path[1100], why[500] = "";
        int is_archive = 0, nadd = 0, found = 0;
        snprintf(path, sizeof path, "%s/%s." OS_ARCHIVE_EXTENSION, P.out, os_content_name(game));
        os_archive *old = is_file(path) ? os_archive_open(path, &is_archive, why, sizeof why) : NULL;
        const int there = is_file(path), ours = old != NULL;
        if (old && (P.force || strcmp(os_archive_game(old), os_content_slug(game)))) {
            if (!P.force) { os_archive_close(old); old = NULL; }        /* (an archive of another game under this name: as no archive of ours) */
            else { os_archive_close(old); old = NULL; }
        }
        /* which entries go in: the best-placed disc of each version, unless the archive has it */
        for (int i = 0; i < P.nseen; i++) {
            entry *e = &P.seen[i];
            if (e->game != game || e->state != SEEN_TAKEN) continue;
            found++;
            if (version_in(old, e->disc->version) >= 0) { e->state = SEEN_IN_ARCHIVE; continue; }
            int twin = -1;
            for (int k = 0; k < nadd; k++) if (!strcmp(add[k]->disc->version, e->disc->version)) twin = k;
            if (twin < 0) { add[nadd++] = e; continue; }
            if (e->rank < add[twin]->rank) { add[twin]->state = SEEN_TWICE; add[twin]->twin = i; add[twin] = e; }
            else { e->state = SEEN_TWICE; e->twin = (int)(add[twin] - P.seen); }
        }
        /* (in the table's order, whatever the files are called) */
        for (int a = 1; a < nadd; a++)
            for (int b = a; b > 0 && (add[b]->release < add[b - 1]->release || (add[b]->release == add[b - 1]->release && add[b]->rank < add[b - 1]->rank)); b--) {
                entry *t = add[b]; add[b] = add[b - 1]; add[b - 1] = t;
            }
        if (!there) {                   /* (an archive of ours by the name they had before) */
            char zip[1100];
            snprintf(zip, sizeof zip, "%s/%s." OS_ZIP_EXTENSION, P.out, os_content_name(game));
            os_archive *before = is_file(zip) ? os_archive_open(zip, &is_archive, why, sizeof why) : NULL;
            if (before) { snprintf(renamed[game - 1], sizeof renamed[0], "%s: an archive by its old name. Rename it to .%s to add to it.", zip, OS_ARCHIVE_EXTENSION); os_archive_close(before); }
        }
        char *l = line[game - 1];
        const size_t ln = sizeof line[0];
        if (!found && !nadd) { if (old) os_archive_close(old); continue; }
        if (!nadd) snprintf(l, ln, "%s: nothing to add, it has every version that was found", path);
        else if (there && !old && !P.force) {
            snprintf(l, ln, "%s: NOT WRITTEN. A file of that name is there and %s: --force writes over it", path,
                     ours ? "is an archive of another game" : is_archive ? "is an archive that cannot be read" : "is no archive of OpenScreamer's");
            code = 1; nadd = 0;
        } else {
            size_t at = (size_t)snprintf(l, ln, "%s: %s", path, P.dry ? (old ? "would be added to:" : "would be written with:") : old ? "added" : "written with");
            for (int k = 0; k < nadd && at < ln; k++) at += (size_t)snprintf(l + at, ln - at, "%s %s", k ? "," : "", add[k]->disc->version);
            if (old && at < ln) snprintf(l + at, ln - at, " (it had %d version%s)", os_archive_versions(old), os_archive_versions(old) == 1 ? "" : "s");
        }
        if (nadd && !P.dry) {
            printf("%s\n", path);
            if (!archive_write(game, add, nadd, path, old)) { snprintf(l, ln, "%s: NOT WRITTEN (see above)%s", path, there ? "; the file that was there is as it was" : ""); code = 1; }
            else wrote++;
        }
        if (old) os_archive_close(old);
    }
    free(add);
    if (wrote) printf("\n");
    report();
    printf("\n");
    int said = 0;
    for (int g = 0; g < 3; g++) if (line[g][0]) { printf("%s\n", line[g]); said++; }
    for (int g = 0; g < 3; g++) if (renamed[g][0]) printf("%s\n", renamed[g]);
    if (!said) printf("No disc of Screamer, Screamer 2 or Screamer Rally that can be packed was found in \"%s\".\n", folder);
    fflush(stdout);
    return code;
}

#ifndef OS_PACK_NO_MAIN
int main(int argc, char **argv) { return os_pack_main(argc, argv); }
#endif
