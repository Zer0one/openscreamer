/*
 * content_look.c - a look at a game's files, wherever they are (content_look.h).
 *
 * IS THE GAME ALL THERE?  Needed: the containers its engine lists (os_content,
 * engine/contents.h; Screamer's are sixteen of DATA and nine of GFX).  The high-resolution
 * containers are wanted too but the game runs without them (it stays in low resolution).  A
 * container counts when it is there, its list of contents is sound, and EVERY file in it
 * unpacks to the size the list gives -- so a copy cut short or damaged is caught at the start,
 * not half way through a race.  The sums a release is known by are taken on the way.
 *
 * No window, no engine: the program's start asks this (host/port.c), and so does the tool that
 * packs discs into an archive (host/pack/pack.c).
 */
#define OS_PORT_IMPL
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "host/content_look.h"

static uint32_t le32(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

/* the game's own LZW (host/port.c: THE GAME'S CONTAINERS, READ DIRECTLY) */
long os_lzw_decode(const unsigned char *src, long n, unsigned char *out, long want)
{
    static const unsigned mask[13] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x1ff, 0x3ff, 0x7ff, 0xfff };
    short prefix[4096];
    unsigned char suffix[4096], stack[4100];
    long bit = 0, got = 0;
    int width = 9, threshold = 0x200, next = 0x102, prev = -1;
    while (got < want) {
        long at = bit >> 3;
        if (bit + width > n * 8) break;
        unsigned v = src[at] | (at + 1 < n ? (unsigned)src[at + 1] << 8 : 0) | (at + 2 < n ? (unsigned)src[at + 2] << 16 : 0);
        int code = (int)((v >> (bit & 7)) & mask[width]);
        bit += width;
        if (code == 0x101) break;
        if (code == 0x100) { width = 9; threshold = 0x200; next = 0x102; prev = -1; continue; }
        int sp = 0, c = code, first;
        if (code >= next) {                         /* the code about to be made: the last string + its own first byte */
            if (prev < 0 || code > next) return -1;
            c = prev;
        }
        while (c > 0xff) { if (sp >= 4096) return -1; stack[sp++] = suffix[c]; c = prefix[c]; }
        first = c;
        stack[sp++] = (unsigned char)c;
        while (sp > 0 && got < want) out[got++] = stack[--sp];
        if (code >= next && got < want) out[got++] = (unsigned char)first;
        if (prev >= 0 && next < 4096) {
            prefix[next] = (short)prev; suffix[next] = (unsigned char)first;
            next++;
            if (next >= threshold && width != 12) { width++; threshold *= 2; }
        }
        prev = code;
    }
    return got;
}

uint64_t os_content_sum(uint64_t h, const unsigned char *b, size_t n)
{
    for (size_t i = 0; i < n; i += 8) {
        uint64_t w = 0;
        memcpy(&w, b + i, n - i < 8 ? n - i : 8);
        h = (h ^ w) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 29;
    }
    return h;
}
static int pack_whole(os_source *src, const char *name, int *files, uint64_t *sum, uint64_t *own)
{
    long len = 0;
    unsigned char *b = os_source_read(src, name, &len);
    int ok = b && len >= 36;
    long dsize = ok ? (long)le32(b + len - 4) : 0;
    if (ok && (dsize <= 0 || dsize % 32 || dsize > len - 4)) ok = 0;
    long dir = len - 4 - dsize;
    unsigned char *out = NULL;
    long room = 0;
    for (long i = 0; ok && i < dsize / 32; i++) {
        const unsigned char *r = b + dir + 32 * i;
        if (r[0] == 0x3a) continue;                 /* the empty record that ends the list */
        long off = (long)le32(r + 16), stored = (long)le32(r + 20), real = (long)le32(r + 24);
        if (off < 0 || stored < 0 || off + stored > dir || real < 0 || real > (64L << 20)) { ok = 0; break; }
        if (le32(r + 28)) {
            if (real > room) { free(out); out = malloc((size_t)real + 1); room = real; if (!out) { ok = 0; break; } }
            if (os_lzw_decode(b + off, stored, out, real) != real) ok = 0;
        } else if (stored != real) ok = 0;
        (*files)++;
    }
    if (ok && sum) *sum = os_content_sum(*sum ^ (uint64_t)len, b, (size_t)len);
    if (ok && own) *own = os_content_sum((uint64_t)len, b, (size_t)len);     /* (a telling container's, by itself: engine/releases.h) */
    free(out);
    free(b);
    return ok;
}

void os_content_where_of(os_content_where *w, os_source *src, const char *data, int game)
{
    w->src = src; w->data = data; w->game = game;
    w->packed = src && os_source_is(src, "DATA") == OS_SOURCE_DIR && os_source_is(src, "GFX") == OS_SOURCE_DIR;
    w->has_anims = w->packed && os_source_is(src, "ANIMS") == OS_SOURCE_DIR;
}

static const char *const none[]  = { NULL };
/* the sets: their folder; read through (1) or only looked for (0); 4 the optional one */
static const char *const folder[] = { "DATA", "GFX", "GFX", "ANIMS", "GFX" };
static const int whole[] = { 1, 1, 0, 0, 1 };


/* which of the game's telling containers `name` is, or -1 */
static int telling_place(int game, const char *name)
{
    const char *const *t = os_release_telling(game);
    for (int i = 0; t && t[i]; i++) if (!strcasecmp(t[i], name)) return i;
    return -1;
}

/* One pass over the lists of a game in the folder `k` names: the lists as they are (`second` 0),
   or, for the 65K-colour form, every name of the four lists after `data` that ends in 1 with a 2
   in its place (`second` 1).  `whole` 0: a container is only looked for, not read through. */
void os_content_scan(const os_content_where *k, const os_content *content, int second, int whole_too, os_content_state *s)
{
    char path[1024], file[48];
    const char *const *const sets[5] = { content->data ? content->data : none, content->gfx ? content->gfx : none,
        content->there ? content->there : none, content->anims ? content->anims : none, content->high ? content->high : none };
    if (!second) for (int set = 0; set < 5; set++) {             /* DATA, GFX, more GFX, ANIMS, the optional high-resolution files */
        const char *const *list = sets[set];
        if (k->packed && set == 3 && !k->has_anims && list[0]) {      /* no ANIMS folder at all: said once, not file by file */
            size_t at = strlen(s->bad);
            snprintf(s->bad + at, sizeof s->bad - at, "\n  %s/  missing (the whole folder)", folder[set]);
            s->nbad++;
            continue;
        }
        for (int i = 0; list[i]; i++) {
            int ok;
            const char *what = "missing";
            if (k->packed) {
                snprintf(file, sizeof file, "%s/%s.DAT", folder[set], list[i]);
                ok = os_source_is(k->src, file) != 0;
                /* (the identity: the containers every form of the game has, DATA's and GFX's, in the lists' order) */
                const int tells = set < 2 ? telling_place(k->game, list[i]) : -1;
                if (ok && whole[set] && whole_too && !pack_whole(k->src, file, &s->files, set < 2 ? &s->sum : NULL, tells >= 0 ? &s->telling[tells] : NULL)) { ok = 0; what = "damaged"; }
            } else {                                /* files unpacked by tools/extract.sh: the folder must be there */
                snprintf(path, sizeof path, "%s/%s", k->data, list[i]);
                ok = is_dir(path);
            }
            if (ok) { s->packs++; continue; }
            if (set == 4) { s->hi = 0; continue; }
            size_t at = strlen(s->bad);
            snprintf(s->bad + at, sizeof s->bad - at, "\n  %s/%s%s  %s", folder[set], list[i],
                     k->packed ? ".DAT" : " (unpacked folder)", what);
            s->nbad++;
        }
    }
    else for (int set = 1; set < 5; ++set) {
        const char *const *list = sets[set];
        for (int i = 0; list[i]; ++i) {
            char name2[32]; snprintf(name2, sizeof name2, "%s", list[i]);
            size_t len = strlen(name2); if (!len || name2[len - 1] != '1') continue;
            name2[len - 1] = '2'; int ok;
            if (k->packed) {
                snprintf(file, sizeof file, "%s/%s.DAT", folder[set], name2);
                ok = (set != 3 || k->has_anims) && os_source_is(k->src, file) != 0;
                if (ok && whole[set] && whole_too) ok = pack_whole(k->src, file, &s->files, NULL, NULL);
            } else {
                snprintf(path, sizeof path, "%s/%s", k->data, name2); ok = is_dir(path);
            }
            if (ok) { ++s->packs; continue; }
            if (set == 4) { s->hi = 0; continue; }
            size_t at = strlen(s->bad);
            snprintf(s->bad + at, sizeof s->bad - at, "\n  %s/%s  missing or damaged (65K colours)", folder[set], name2);
            ++s->nbad;
        }
    }
}

/* which game a data directory holds: Screamer 2's tracks are MAP1L01 (track, resolution,
   look, colours), Screamer's MAP1L.  0 = neither */
int os_content_game(os_source *s)
{
    if (!s) return 0;
    if (os_source_is(s, "GFX") == OS_SOURCE_DIR) {
        if (os_source_is(s, "GFX/MAP11.DAT") && os_source_is(s, "GFX/GRAF2.DAT")) return OS_GAME_RALLY;
        if (os_source_is(s, "GFX/MAP1L01.DAT")) return 2;
        if (os_source_is(s, "GFX/MAP1L.DAT")) return 1;
    }
    if (os_source_is(s, "MAP11") == OS_SOURCE_DIR && os_source_is(s, "GRAF2") == OS_SOURCE_DIR) return OS_GAME_RALLY;
    if (os_source_is(s, "MAP1L01") == OS_SOURCE_DIR) return 2;
    if (os_source_is(s, "MAP1L") == OS_SOURCE_DIR) return 1;
    return 0;
}

