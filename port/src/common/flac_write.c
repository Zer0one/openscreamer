/*
 * flac_write.c - sound written as FLAC (flac_write.h): every sample comes back as it went in.
 *
 * A small encoder of the program's own, for the music of a disc kept in an archive (the reading
 * is dr_flac's, which libchdr brings).  It uses the plain half of the format: blocks of 4096
 * frames; for each side of a block the best of the five fixed predictors (the sample itself, or
 * what the last one to four samples do not foretell), or the samples as they are, or one value
 * where a block is all the same; the two sides as they are, or one of them with their
 * difference, or their mean with their difference, whichever is shortest; what is left over
 * written in Rice's code, the block cut in up to 64 parts with a parameter each.  No linear
 * prediction, which spares the search for it and costs size: measured on a song of Screamer 2,
 * 75.7 % of the plain samples here against 69.5 % from the reference encoder at its usual
 * setting.  Any FLAC reader reads the result.
 *
 * A stream: "fLaC", one STREAMINFO block (with the MD5 of the samples, so that any FLAC tool
 * can check the file), then the frames.  Whole numbers only: the same bytes on every system.
 */
#define OS_PORT_IMPL
#include <stdlib.h>
#include <string.h>

#include "common/flac_write.h"

enum { BLOCK = 4096, ORDERS = 5, PARTS_MOST = 6 };      /* frames a block; fixed predictors; a block in up to 2^6 parts */

/* ---- bits, high one first ---- */

typedef struct { unsigned char *b; size_t n, room; uint64_t acc; int bits, bad; } bitsout;

static void out_byte(bitsout *o, unsigned v)
{
    if (o->n == o->room) {
        const size_t room = o->room ? o->room * 2 : 1 << 20;
        unsigned char *more = realloc(o->b, room);
        if (!more) { o->bad = 1; return; }
        o->b = more; o->room = room;
    }
    o->b[o->n++] = (unsigned char)v;
}

static void put(bitsout *o, uint32_t v, int bits)       /* the low `bits` of v, 0 to 32 */
{
    if (!bits) return;
    o->acc = o->acc << bits | (bits < 32 ? v & ((1u << bits) - 1) : v);
    o->bits += bits;
    while (o->bits >= 8) { o->bits -= 8; out_byte(o, (unsigned)(o->acc >> o->bits) & 0xff); }
}

static void put_unary(bitsout *o, uint32_t zeros)       /* so many zeros, then a one */
{
    while (zeros >= 32) { put(o, 0, 32); zeros -= 32; }
    put(o, 1, (int)zeros + 1);
}

static void put_flush(bitsout *o) { if (o->bits) put(o, 0, 8 - o->bits); }

/* ---- the format's two check sums ---- */

static unsigned crc8(const unsigned char *p, size_t n)
{
    unsigned c = 0;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c & 0x80 ? (c << 1 ^ 0x07) & 0xff : c << 1 & 0xff; }
    return c;
}

static unsigned crc16(const unsigned char *p, size_t n)
{
    static unsigned short table[256];
    if (!table[1]) for (unsigned i = 0; i < 256; i++) {
        unsigned c = i << 8;
        for (int k = 0; k < 8; k++) c = c & 0x8000 ? (c << 1 ^ 0x8005) & 0xffff : c << 1 & 0xffff;
        table[i] = (unsigned short)c;
    }
    unsigned c = 0;
    while (n--) c = (c << 8 ^ table[(c >> 8 ^ *p++) & 0xff]) & 0xffff;
    return c;
}

/* ---- MD5 (RFC 1321), for STREAMINFO ---- */

typedef struct { uint32_t h[4]; uint64_t n; unsigned char part[64]; int have; } md5;

static void md5_block(md5 *m, const unsigned char *p)
{
    static const uint32_t k[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1,
        0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453,
        0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942,
        0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
        0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d,
        0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
    static const unsigned char turn[64] = { 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
                                            4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21 };
    uint32_t w[16], a = m->h[0], b = m->h[1], c = m->h[2], d = m->h[3];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] | (uint32_t)p[i * 4 + 1] << 8 | (uint32_t)p[i * 4 + 2] << 16 | (uint32_t)p[i * 4 + 3] << 24;
    for (int i = 0; i < 64; i++) {
        uint32_t f; int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
        else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        const uint32_t x = a + f + k[i] + w[g];
        a = d; d = c; c = b;
        b += x << turn[i] | x >> (32 - turn[i]);
    }
    m->h[0] += a; m->h[1] += b; m->h[2] += c; m->h[3] += d;
}

static void md5_add(md5 *m, const unsigned char *p, size_t n)
{
    m->n += n;
    while (n) {
        if (!m->have && n >= 64) { md5_block(m, p); p += 64; n -= 64; continue; }
        const size_t take = n < (size_t)(64 - m->have) ? n : (size_t)(64 - m->have);
        memcpy(m->part + m->have, p, take);
        m->have += (int)take; p += take; n -= take;
        if (m->have == 64) { md5_block(m, m->part); m->have = 0; }
    }
}

static void md5_end(md5 *m, unsigned char out[16])
{
    const uint64_t bits = m->n * 8;
    unsigned char pad[72] = { 0x80 };
    const size_t n = (size_t)((m->have < 56 ? 56 : 120) - m->have);
    for (int i = 0; i < 8; i++) pad[n + (size_t)i] = (unsigned char)(bits >> (8 * i));
    md5_add(m, pad, n + 8);
    for (int i = 0; i < 16; i++) out[i] = (unsigned char)(m->h[i / 4] >> (8 * (i % 4)));
}

/* ---- one side of a block ---- */

/* what order `order`'s predictor leaves of x[i] (i >= order) */
static inline int32_t left_over(const int32_t *x, long i, int order)
{
    switch (order) {
    case 0: return x[i];
    case 1: return x[i] - x[i - 1];
    case 2: return x[i] - 2 * x[i - 1] + x[i - 2];
    case 3: return x[i] - 3 * x[i - 1] + 3 * x[i - 2] - x[i - 3];
    default: return x[i] - 4 * x[i - 1] + 6 * x[i - 2] - 4 * x[i - 3] + x[i - 4];
    }
}

static inline uint32_t fold(int32_t v) { return (uint32_t)v << 1 ^ (uint32_t)(v >> 31); }      /* 0, -1, 1, -2 ... as 0, 1, 2, 3 */

/* the Rice parameter that writes `n` values whose folded sum is `sum` shortest, and in *bits how long */
static int rice_of(uint64_t sum, long n, uint64_t *bits)
{
    int best = 0; uint64_t least = ~0ull;
    for (int k = 0; k <= 14; k++) {
        const uint64_t b = (uint64_t)n * (unsigned)(k + 1) + (sum >> k);
        if (b < least) { least = b; best = k; }
    }
    *bits = least;
    return best;
}

typedef struct { int kind, order, parts; uint64_t bits; int k[1 << PARTS_MOST]; } plan;     /* kind: 0 one value, 1 as they are, 2 a predictor */

/* how to write a side of `n` samples of `bps` bits shortest */
static void plan_side(const int32_t *x, long n, int bps, plan *p)
{
    memset(p, 0, sizeof *p);
    int all_same = 1;
    for (long i = 1; i < n && all_same; i++) all_same = x[i] == x[0];
    if (all_same) { p->kind = 0; p->bits = 8 + (unsigned)bps; return; }
    p->kind = 1; p->bits = 8 + (uint64_t)n * (unsigned)bps;
    if (n <= ORDERS) return;
    /* the order whose leftovers are smallest in sum */
    int order = 0; uint64_t least = ~0ull;
    for (int o = 0; o < ORDERS; o++) {
        uint64_t sum = 0;
        for (long i = ORDERS - 1; i < n; i++) { const int32_t r = left_over(x, i, o); sum += (uint64_t)(r < 0 ? -(int64_t)r : r); }
        if (sum < least) { least = sum; order = o; }
    }
    /* the cut in parts: the sums of the finest cut, joined two by two for each coarser one */
    int finest = 0;
    while (finest < PARTS_MOST && !(n & ((1L << (finest + 1)) - 1)) && (n >> (finest + 1)) > order) finest++;
    uint64_t sums[1 << PARTS_MOST] = { 0 };
    const long each = n >> finest;
    for (long i = order; i < n; i++) sums[i / each] += fold(left_over(x, i, order));
    uint64_t best_bits = ~0ull; int best_parts = 0, best_k[1 << PARTS_MOST] = { 0 };
    for (int parts = finest; parts >= 0; parts--) {
        const int count = 1 << parts;
        uint64_t total = 0; int k[1 << PARTS_MOST] = { 0 };
        for (int j = 0; j < count; j++) {
            uint64_t b;
            k[j] = rice_of(sums[j], (n >> parts) - (j ? 0 : order), &b);
            total += 4 + b;
        }
        if (total < best_bits) { best_bits = total; best_parts = parts; memcpy(best_k, k, sizeof k); }
        for (int j = 0; j < count / 2; j++) sums[j] = sums[2 * j] + sums[2 * j + 1];
    }
    const uint64_t bits = 8 + (uint64_t)order * (unsigned)bps + 6 + best_bits;
    if (bits < p->bits) { p->kind = 2; p->order = order; p->parts = best_parts; p->bits = bits; memcpy(p->k, best_k, sizeof best_k); }
}

static void put_signed(bitsout *o, int32_t v, int bits) { put(o, (uint32_t)v, bits); }

static void write_side(bitsout *o, const int32_t *x, long n, int bps, const plan *p)
{
    if (p->kind == 0) { put(o, 0x00, 8); put_signed(o, x[0], bps); return; }
    if (p->kind == 1) { put(o, 0x01 << 1, 8); for (long i = 0; i < n; i++) put_signed(o, x[i], bps); return; }
    put(o, (uint32_t)(0x08 | p->order) << 1, 8);
    for (int i = 0; i < p->order; i++) put_signed(o, x[i], bps);
    put(o, 0, 2);                           /* Rice's code, parameters of four bits */
    put(o, (uint32_t)p->parts, 4);
    const long each = n >> p->parts;
    for (int j = 0; j < 1 << p->parts; j++) {
        const int k = p->k[j];
        put(o, (uint32_t)k, 4);
        for (long i = j ? j * each : p->order; i < (j + 1) * each; i++) {
            const uint32_t u = fold(left_over(x, i, p->order));
            put_unary(o, u >> k);
            put(o, u, k);
        }
    }
}

/* ---- a stream ---- */

unsigned char *os_flac_encode(const int16_t *samples, long frames, int channels, int rate, size_t *size)
{
    if (size) *size = 0;
    if (!samples || frames < 0 || (channels != 1 && channels != 2) || rate <= 0 || rate >= 1 << 20) return NULL;
    bitsout o = { 0 };
    const unsigned char head[8] = { 'f', 'L', 'a', 'C', 0x80, 0, 0, 34 };      /* the one block of metadata, the last: STREAMINFO */
    for (int i = 0; i < 8; i++) out_byte(&o, head[i]);
    const size_t info = o.n;
    for (int i = 0; i < 34; i++) out_byte(&o, 0);
    md5 sum = { { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 }, 0, { 0 }, 0 };
    int32_t *side[4];                       /* left, right, their mean, their difference */
    for (int c = 0; c < 4; c++) side[c] = malloc(BLOCK * sizeof(int32_t));
    unsigned char *bytes = malloc((size_t)BLOCK * 4);
    size_t least = ~(size_t)0, most = 0;
    if (!side[0] || !side[1] || !side[2] || !side[3] || !bytes) o.bad = 1;
    uint32_t number = 0;
    for (long at = 0; at < frames && !o.bad; at += BLOCK, number++) {
        const long n = frames - at < BLOCK ? frames - at : BLOCK;
        for (long i = 0; i < n; i++) {
            const int32_t l = samples[(at + i) * channels], r = channels == 2 ? samples[(at + i) * 2 + 1] : l;
            side[0][i] = l; side[1][i] = r; side[2][i] = (l + r) >> 1; side[3][i] = l - r;
            for (int c = 0; c < channels; c++) {
                const int v = samples[(at + i) * channels + c];
                bytes[(i * channels + c) * 2] = (unsigned char)v; bytes[(i * channels + c) * 2 + 1] = (unsigned char)(v >> 8);
            }
        }
        md5_add(&sum, bytes, (size_t)(n * channels * 2));
        plan p[4];
        plan_side(side[0], n, 16, &p[0]);
        int way = 0;                        /* 0 one side; 1 left and right; 8 left and difference; 9 difference and right; 10 mean and difference */
        if (channels == 2) {
            plan_side(side[1], n, 16, &p[1]); plan_side(side[2], n, 16, &p[2]); plan_side(side[3], n, 17, &p[3]);
            uint64_t shortest = p[0].bits + p[1].bits;
            way = 1;
            if (p[0].bits + p[3].bits < shortest) { shortest = p[0].bits + p[3].bits; way = 8; }
            if (p[3].bits + p[1].bits < shortest) { shortest = p[3].bits + p[1].bits; way = 9; }
            if (p[2].bits + p[3].bits < shortest) { way = 10; }
        }
        const size_t frame = o.n;
        put(&o, 0xfff8, 16);                /* the mark of a frame; blocks of one length */
        put(&o, n == BLOCK ? 12 : 7, 4);    /* 4096, or the length follows in 16 bits */
        put(&o, rate == 44100 ? 9 : 0, 4);
        put(&o, (uint32_t)way, 4);
        put(&o, 4 << 1, 4);                 /* 16 bits a sample */
        if (number < 0x80) put(&o, number, 8);                      /* the frame's number, written as UTF-8 writes a character */
        else if (number < 0x800) { put(&o, 0xc0 | number >> 6, 8); put(&o, 0x80 | (number & 0x3f), 8); }
        else if (number < 0x10000) { put(&o, 0xe0 | number >> 12, 8); put(&o, 0x80 | (number >> 6 & 0x3f), 8); put(&o, 0x80 | (number & 0x3f), 8); }
        else if (number < 0x200000) { put(&o, 0xf0 | number >> 18, 8); put(&o, 0x80 | (number >> 12 & 0x3f), 8); put(&o, 0x80 | (number >> 6 & 0x3f), 8); put(&o, 0x80 | (number & 0x3f), 8); }
        else { put(&o, 0xf8 | number >> 24, 8); put(&o, 0x80 | (number >> 18 & 0x3f), 8); put(&o, 0x80 | (number >> 12 & 0x3f), 8); put(&o, 0x80 | (number >> 6 & 0x3f), 8); put(&o, 0x80 | (number & 0x3f), 8); }
        if (n != BLOCK) put(&o, (uint32_t)(n - 1), 16);
        if (o.bad) break;
        put(&o, crc8(o.b + frame, o.n - frame), 8);
        switch (way) {
        case 0:  write_side(&o, side[0], n, 16, &p[0]); break;
        case 1:  write_side(&o, side[0], n, 16, &p[0]); write_side(&o, side[1], n, 16, &p[1]); break;
        case 8:  write_side(&o, side[0], n, 16, &p[0]); write_side(&o, side[3], n, 17, &p[3]); break;
        case 9:  write_side(&o, side[3], n, 17, &p[3]); write_side(&o, side[1], n, 16, &p[1]); break;
        default: write_side(&o, side[2], n, 16, &p[2]); write_side(&o, side[3], n, 17, &p[3]); break;
        }
        put_flush(&o);
        if (o.bad) break;
        put(&o, crc16(o.b + frame, o.n - frame), 16);
        const size_t len = o.n - frame;
        if (len < least) least = len;
        if (len > most) most = len;
    }
    for (int c = 0; c < 4; c++) free(side[c]);
    free(bytes);
    if (o.bad) { free(o.b); return NULL; }
    /* STREAMINFO, now that everything in it is known */
    unsigned char *s = o.b + info;
    if (least > most) least = most = 0;
    s[0] = BLOCK >> 8; s[1] = BLOCK & 0xff; s[2] = BLOCK >> 8; s[3] = BLOCK & 0xff;
    s[4] = (unsigned char)(least >> 16); s[5] = (unsigned char)(least >> 8); s[6] = (unsigned char)least;
    s[7] = (unsigned char)(most >> 16); s[8] = (unsigned char)(most >> 8); s[9] = (unsigned char)most;
    const uint64_t total = (uint64_t)frames;
    s[10] = (unsigned char)(rate >> 12); s[11] = (unsigned char)(rate >> 4);
    s[12] = (unsigned char)((rate & 0xf) << 4 | (channels - 1) << 1 | 0);       /* (16 bits a sample: 15, its high bit here) */
    s[13] = (unsigned char)(15u << 4 | (unsigned)(total >> 32 & 0xf));
    s[14] = (unsigned char)(total >> 24); s[15] = (unsigned char)(total >> 16); s[16] = (unsigned char)(total >> 8); s[17] = (unsigned char)total;
    md5_end(&sum, s + 18);
    if (size) *size = o.n;
    return o.b;
}
