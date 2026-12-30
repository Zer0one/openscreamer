/*
 * gravis_patches.c - what LOADPATS does (Gravis's program for games that have a driver for the UltraSound,
 * run before the game): the instruments of the player's *.PAT files into the
 * card's memory, and the table the driver finds them by.  Read from its code, and compared: of 145 samples it loads
 * all are the same here, but for where in the memory each lies.
 *
 * WHICH FILE FOR WHICH INSTRUMENT.  A card's memory does not hold all its files (1 MB, and they come to 5.4), so
 * LOADPATS loads what a list says, and Gravis's advice for the list is the instruments that the songs use and no other.
 * No list came with Screamer.  Below are the 13 instruments and 17 drums of its songs, each with the file that
 * the card's own numbering gives it (ULTRASND.INI): 46 samples, 452 KB.  LOADPATS with this list loads the same
 * in DOS, and the driver, which has room for 100 samples (gusmidi.com 0x40f1), has them all.
 *
 * A FILE: a header of 129 bytes that begins "GF1PATCH110", an instrument (63), a layer (47), then its
 * samples, a header of 96 bytes and the sound for each.  A sample of 16 bits is loaded as its upper 8.
 */
#include <stdio.h>
#include <string.h>
#include "common/gf1.h"
#include "common/gravis_patches.h"
#include "host/gravis_files.h"
#include "host/host.h"
#include "host/port.h"

enum { INSTRUMENTS = 256, SAMPLES = 100, KEPT = 16 };                       /* KEPT: the os_slot */

static const struct { uint8_t instrument; const char *file; } choice[] = {
    { 28, "MUTEGTR.PAT" }, { 29, "ODGUITAR.PAT" }, { 30, "DISTGTR.PAT" }, { 31, "GTRHARM.PAT" }, { 35, "FRETLESS.PAT" }, { 36, "SLAPBAS1.PAT" },
    { 37, "SLAPBAS2.PAT" }, { 38, "SYNBASS1.PAT" }, { 49, "SLOWSTR.PAT" }, { 81, "SAWWAVE.PAT" }, { 84, "CHARANG.PAT" }, { 87, "BASSLEAD.PAT" },
    { 90, "POLYSYN.PAT" },
    { 128 + 36, "KICK2.PAT" }, { 128 + 38, "SNARE1.PAT" }, { 128 + 40, "SNARE2.PAT" }, { 128 + 41, "TOMLO2.PAT" }, { 128 + 42, "HIHATCL.PAT" },
    { 128 + 43, "TOMLO1.PAT" }, { 128 + 44, "HIHATPD.PAT" }, { 128 + 45, "TOMMID2.PAT" }, { 128 + 46, "HIHATOP.PAT" }, { 128 + 47, "TOMMID1.PAT" },
    { 128 + 48, "TOMHI2.PAT" }, { 128 + 49, "CYMCRSH1.PAT" }, { 128 + 50, "TOMHI1.PAT" }, { 128 + 52, "CYMCHINA.PAT" }, { 128 + 53, "CYMBELL.PAT" },
    { 128 + 57, "CYMCRSH2.PAT" }, { 128 + 60, "BONGOHI.PAT" }
};
enum { CHOICES = sizeof choice / sizeof *choice };

/* what is loaded, kept from the first song that asks for it to the program's end */
typedef struct {
    int           loaded, samples;
    struct { int first, count; } instrument[INSTRUMENTS];
    gravis_sample sample[SAMPLES];
    int8_t        memory[GF1_MEMORY];
} bank;

static bank *g_gravis_bank;

static unsigned u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }

/* a file's samples after those that are there; how many, 0: it cannot be played.  *at: the first free byte of the memory */
static int patch_load(bank *b, const uint8_t *file, long size, uint32_t *at)
{
    enum { FILE_HEAD = 129, INSTRUMENT_HEAD = 63, LAYER_HEAD = 47, SAMPLE_HEAD = 96 };
    long p = FILE_HEAD + INSTRUMENT_HEAD + LAYER_HEAD;
    if (size < p || memcmp(file, "GF1PATCH110", 12)) return 0;
    const int count = file[FILE_HEAD + INSTRUMENT_HEAD + 6];
    if (!count || b->samples + count > SAMPLES) return 0;
    for (int i = 0; i < count; i++) {
        const uint8_t *h = file + p, *sound = h + SAMPLE_HEAD;
        if (size - p < SAMPLE_HEAD) return 0;
        uint32_t bytes = u32(h + 8), loop_start = u32(h + 12), loop_end = u32(h + 16);
        const unsigned rate = u16(h + 20), modes = h[55], wide = modes & 1;
        if ((uint32_t)(size - p - SAMPLE_HEAD) < bytes || !rate || !u32(h + 30)) return 0;
        p += SAMPLE_HEAD + (long)bytes;
        bytes >>= wide; loop_start >>= wide; loop_end >>= wide;
        if (!bytes || loop_start > bytes || loop_end > bytes || *at + bytes > GF1_MEMORY) return 0;
        for (uint32_t k = 0; k < bytes; k++) {
            const uint8_t s = wide ? sound[k * 2 + 1] : sound[k];
            b->memory[*at + k] = (int8_t)(modes & 2 ? s ^ 0x80 : s);        /* (2: zero is in the middle) */
        }
        gravis_sample *g = &b->sample[b->samples + i];
        g->low = u32(h + 22);
        g->high = u32(h + 26);
        g->root = u32(h + 30);
        g->start = *at << 9;
        g->loop_start = (*at + loop_start) << 9 | (h[7] & 15u) << 5;        /* (and sixteenths) */
        g->loop_end = (*at + loop_end) << 9 | (uint32_t)(h[7] >> 4) << 5;
        g->end = (*at + bytes - 1) << 9;
        g->scale_note = (uint16_t)u16(h + 56);
        g->scale = (uint16_t)u16(h + 58);
        g->rate = (uint16_t)((GF1_RATE * 512u + rate / 2) / rate);
        g->pan = h[36];
        memcpy(g->step, h + 37, 6);
        memcpy(g->level, h + 43, 6);
        g->tremolo_sweep = h[49]; g->tremolo_rate = h[50]; g->tremolo_depth = h[51];
        g->vibrato_sweep = h[52]; g->vibrato_rate = h[53]; g->vibrato_depth = h[54];
        g->modes = (uint8_t)(modes & ~1u);
        if (!g->rate) return 0;
        *at = (*at + bytes + 31) & ~31u;
    }
    return count;
}

int gravis_patches_load(void)
{
    bank *b = g_gravis_bank = os_slot_kept(KEPT, sizeof *b);
    if (!b) return 0;
    if (b->loaded) { gf1_memory = b->memory; return 1; }
    os_gravis_file file[CHOICES];
    int files = 0, of[CHOICES], ok = 1;
    for (int i = 0; i < CHOICES; i++) {
        for (of[i] = 0; of[i] < files && strcmp(file[of[i]].name, choice[i].file); of[i]++) { }
        if (of[i] == files) file[files++].name = choice[i].file;
    }
    char where[1200];
    if (!os_gravis_files_read(host_system_dir(), file, files, where, sizeof where)) return 0;
    uint32_t at = 0;
    b->samples = 0;
    memset(b->memory, 0, sizeof b->memory);
    memset(b->instrument, 0, sizeof b->instrument);
    for (int f = 0; f < files && ok; f++) {
        const int first = b->samples, count = patch_load(b, file[f].bytes, file[f].size, &at);
        if (!count) printf("music: %s of \"%s\" is no instrument that can be played\n", file[f].name, where);
        ok = count > 0;
        b->samples += count;
        for (int i = 0; i < CHOICES; i++)
            if (of[i] == f) { b->instrument[choice[i].instrument].first = first; b->instrument[choice[i].instrument].count = count; }
    }
    os_gravis_files_free(file, files);
    if (!ok) { b->samples = 0; return 0; }
    printf("music: the Gravis UltraSound's instruments are from \"%s\"\n", where);
    b->loaded = 1;
    gf1_memory = b->memory;
    return 1;
}

int gravis_patch(int program, const gravis_sample **samples)
{
    if (!g_gravis_bank || program < 0 || program >= INSTRUMENTS) return 0;
    *samples = g_gravis_bank->sample + g_gravis_bank->instrument[program].first;
    return g_gravis_bank->instrument[program].count;
}

int gravis_sample_number(const gravis_sample *s) { return s && g_gravis_bank ? (int)(s - g_gravis_bank->sample) : -1; }

const gravis_sample *gravis_sample_at(int number)
{
    return g_gravis_bank && number >= 0 && number < g_gravis_bank->samples ? &g_gravis_bank->sample[number] : NULL;
}
