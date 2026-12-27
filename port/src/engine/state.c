/* state.c - a game's state in a block: see state.h */

#include <stdio.h>
#include <string.h>

#include "engine/state.h"

enum { SIZE, WRITE, READ };

struct os_state {
    int            mode;
    unsigned char *at;                  /* WRITE, READ: where the next bytes go or come from */
    size_t         count;               /* bytes so far in the piece in hand */
    int            cannot;              /* WRITE: a list said it cannot be written */
};

/* the block's head and a piece's; every field at a fixed place, low byte first as the three
   systems have it */
typedef struct {
    char     mark[8];                   /* "OSSTATE" */
    uint32_t version, game, edition, pieces;
    uint64_t content, length, sum;
} head;
typedef struct {
    char     name[24];
    uint64_t length;                    /* of the bytes that follow; the next piece begins at a whole word of 8 */
} piece_head;

static char g_refused[160];

const char *os_state_refused(void) { return g_refused; }
size_t os_state_head_size(void) { return sizeof (head) + sizeof (piece_head); }

void os_state_bytes(os_state *io, void *at, size_t bytes)
{
    if (io->mode == WRITE) memcpy(io->at, at, bytes);
    else if (io->mode == READ) memcpy(at, io->at, bytes);
    if (io->mode != SIZE) io->at += bytes;
    io->count += bytes;
}

void os_state_pass(os_state *io, const void *from, size_t bytes)
{
    if (io->mode == WRITE) { if (from) memcpy(io->at, from, bytes); else memset(io->at, 0, bytes); }
    if (io->mode != SIZE) io->at += bytes;
    io->count += bytes;
}

void os_state_number(os_state *io, int32_t *n) { os_state_bytes(io, n, sizeof *n); }

/* an address kept as a number: how far into `base`'s `size` bytes it points, counted in `each`
   (a table's rows, or 1 for bytes); -1 for none and for an address that is not in there */
static void address(os_state *io, void *pointer, const void *base, size_t size, size_t each)
{
    int64_t n = -1;
    if (io->mode == WRITE) {
        const unsigned char *p;
        memcpy(&p, pointer, sizeof p);
        if (p && base && p >= (const unsigned char *)base && p <= (const unsigned char *)base + size) n = (int64_t)((size_t)(p - (const unsigned char *)base) / each);
    }
    os_state_bytes(io, &n, sizeof n);
    if (io->mode == READ) {
        const unsigned char *p = n >= 0 && base && (uint64_t)n * each <= size ? (const unsigned char *)base + (size_t)n * each : NULL;
        memcpy(pointer, &p, sizeof p);
    }
}

void os_state_row(os_state *io, void *pointer, const void *table, size_t each, size_t rows)
{
    address(io, pointer, table, each * rows, each);
}

void os_state_place(os_state *io, void *pointer, const void *base, size_t size)
{
    address(io, pointer, base, size, 1);
}

void os_state_self(os_state *io, void *record, size_t size, const size_t *at, size_t count)
{
    unsigned char *to = io->at;
    os_state_bytes(io, record, size);
    for (size_t i = 0; i < count; i++) {
        unsigned char *p;
        uint64_t n;
        if (io->mode == WRITE) {
            memcpy(&p, (unsigned char *)record + at[i], sizeof p);
            n = p && p >= (unsigned char *)record && p < (unsigned char *)record + size ? (uint64_t)(p - (unsigned char *)record) + 1 : 0;
            memcpy(to + at[i], &n, sizeof n);
        } else if (io->mode == READ) {
            memcpy(&n, (unsigned char *)record + at[i], sizeof n);
            p = n && n <= size ? (unsigned char *)record + (n - 1) : NULL;
            memcpy((unsigned char *)record + at[i], &p, sizeof p);
        }
    }
}

void os_state_outside(os_state *io, void *record, size_t size, const size_t *at, size_t count)
{
    unsigned char *to = io->at;
    void *held[16];
    if (count > 16) { os_state_cannot(io, "A record of the game names more things than a state's list allows."); count = 16; }
    if (io->mode == READ) for (size_t i = 0; i < count; i++) memcpy(&held[i], (unsigned char *)record + at[i], sizeof held[i]);
    os_state_bytes(io, record, size);
    for (size_t i = 0; i < count; i++) {
        if (io->mode == WRITE) memset(to + at[i], 0, sizeof (void *));
        else if (io->mode == READ) memcpy((unsigned char *)record + at[i], &held[i], sizeof held[i]);
    }
}

void os_state_block(os_state *io, void *block, size_t bytes)
{
    if (block) os_state_bytes(io, block, bytes);
    else os_state_pass(io, NULL, bytes);
}

void os_state_planes(os_state *io, void *block, size_t count, size_t wide)
{
    const size_t bytes = count * wide;
    unsigned char *numbers = block;
    if (io->mode == WRITE) {
        if (!numbers) memset(io->at, 0, bytes);
        else for (size_t place = 0; place < wide; place++) {
            unsigned char *to = io->at + place * count;
            for (size_t i = 0; i < count; i++) to[i] = numbers[i * wide + place];
        }
    } else if (io->mode == READ && numbers) {
        for (size_t place = 0; place < wide; place++) {
            const unsigned char *from = io->at + place * count;
            for (size_t i = 0; i < count; i++) numbers[i * wide + place] = from[i];
        }
    }
    if (io->mode != SIZE) io->at += bytes;
    io->count += bytes;
}

void os_state_text(os_state *io, char *text, size_t size)
{
    if (io->mode == WRITE) {                    /* (nothing of what stood after the text's end goes into a state) */
        size_t n = strlen(text);
        if (n >= size) n = size - 1;
        memcpy(io->at, text, n);
        memset(io->at + n, 0, size - n);
    } else if (io->mode == READ) {
        memcpy(text, io->at, size);
        text[size - 1] = 0;
    }
    if (io->mode != SIZE) io->at += size;
    io->count += size;
}
int  os_state_reading(const os_state *io) { return io->mode == READ; }
int  os_state_writing(const os_state *io) { return io->mode == WRITE; }

void os_state_cannot(os_state *io, const char *why)
{
    if (io->mode != WRITE) return;
    io->cannot = 1;
    snprintf(g_refused, sizeof g_refused, "%s", why);
}

static size_t whole_words(size_t n) { return (n + 7) & ~(size_t)7; }

/* a piece's length: what its routine lists */
static size_t piece_size(const os_state_piece *p)
{
    os_state io = { SIZE, NULL, 0, 0 };
    p->list(&io);
    return io.count;
}

size_t os_state_size(const os_state_piece *pieces)
{
    size_t n = sizeof (head);
    for (const os_state_piece *p = pieces; p->name; p++) n += sizeof (piece_head) + whole_words(piece_size(p));
    return n;
}

/* a sum over whole words: quick enough to be taken at every picture, and any byte changes it */
static uint64_t sum_of(const unsigned char *at, size_t bytes)
{
    uint64_t h = 0x6f73737461746531ull;
    for (size_t i = 0; i + 8 <= bytes; i += 8) {
        uint64_t w;
        memcpy(&w, at + i, 8);
        h = (h ^ w) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 29;
    }
    return h;
}

int os_state_write(const os_state_piece *pieces, const os_state_whose *whose, void *block, size_t size)
{
    if (size != os_state_size(pieces)) return 0;
    unsigned char *b = block;
    head h;
    memset(&h, 0, sizeof h);
    memcpy(h.mark, "OSSTATE", 8);
    h.version = OS_STATE_VERSION; h.game = whose->game; h.edition = whose->edition; h.content = whose->content;
    h.length = size;
    unsigned char *at = b + sizeof h;
    for (const os_state_piece *p = pieces; p->name; p++, h.pieces++) {
        piece_head ph;
        memset(&ph, 0, sizeof ph);
        snprintf(ph.name, sizeof ph.name, "%s", p->name);
        os_state io = { WRITE, at + sizeof ph, 0, 0 };
        p->list(&io);
        if (io.cannot) return 0;
        ph.length = io.count;
        memset(io.at, 0, whole_words(io.count) - io.count);     /* (no byte of the block is left as it was) */
        memcpy(at, &ph, sizeof ph);
        at += sizeof ph + whole_words(io.count);
        if ((size_t)(at - b) > size) return 0;                  /* (a list that grew between the size and the writing) */
    }
    if ((size_t)(at - b) != size) return 0;
    h.sum = sum_of(b + sizeof h, size - sizeof h);
    memcpy(b, &h, sizeof h);
    return 1;
}

static int refuse(const char *why, const char *what)
{
    snprintf(g_refused, sizeof g_refused, why, what);
    return 0;
}

int os_state_fits(const os_state_piece *pieces, const os_state_whose *whose, const void *block, size_t size)
{
    const unsigned char *b = block;
    head h;
    g_refused[0] = 0;
    if (!b || size < sizeof h) return refuse("This is not a saved state of OpenScreamer%s.", "");
    memcpy(&h, b, sizeof h);
    if (memcmp(h.mark, "OSSTATE", 8)) return refuse("This is not a saved state of OpenScreamer%s.", "");
    if (h.version != OS_STATE_VERSION) return refuse("This state was saved by another version of OpenScreamer%s: it cannot be loaded.", "");
    if (h.game != whose->game) return refuse("This state was saved in another game of the series%s.", "");
    if (h.content != whose->content) return refuse("This state was saved with other files of the game%s.", "");
    if (h.edition != whose->edition) return refuse("This state was saved with other colours, another picture size or another renderer%s: choose those and start again to load it.", "");
    if (h.length != os_state_size(pieces) || size < h.length) return refuse("This saved state is not whole%s.", "");
    if (h.sum != sum_of(b + sizeof h, (size_t)h.length - sizeof h)) return refuse("This saved state is damaged%s.", "");
    const unsigned char *at = b + sizeof h;
    uint32_t count = 0;
    for (const os_state_piece *p = pieces; p->name; p++, count++) {
        piece_head ph;
        memcpy(&ph, at, sizeof ph);
        ph.name[sizeof ph.name - 1] = 0;
        if (strcmp(ph.name, p->name) || ph.length != piece_size(p))
            return refuse("This saved state does not fit this version of OpenScreamer (its part \"%s\").", p->name);
        at += sizeof ph + whole_words((size_t)ph.length);
    }
    if (h.pieces != count) return refuse("This saved state is damaged%s.", "");
    return 1;
}

int os_state_read(const os_state_piece *pieces, const os_state_whose *whose, const void *block, size_t size)
{
    if (!os_state_fits(pieces, whose, block, size)) return 0;
    const unsigned char *at = (const unsigned char *)block + sizeof (head);
    for (const os_state_piece *p = pieces; p->name; p++) {
        piece_head ph;
        memcpy(&ph, at, sizeof ph);
        os_state io = { READ, (unsigned char *)(uintptr_t)(at + sizeof ph), 0, 0 };     /* (only read from) */
        p->list(&io);
        at += sizeof ph + whole_words((size_t)ph.length);
    }
    return 1;
}
