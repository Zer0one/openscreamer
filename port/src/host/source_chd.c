/*
 * source_chd.c - a disc kept as a CHD, MAME's compressed form (source_disc.h), read with libchdr.
 *
 * A CHD of a CD is its sectors in order, 2448 bytes each (2352 and the 96 of the subcode), in
 * hunks of a few sectors packed one by one; its metadata has a line a track: the kind, how many
 * sectors, how many of them are the gap before the track's beginning and whether those are kept
 * in the file.  After each track the file has empty sectors up to a multiple of four.  The
 * samples of sound are kept high byte first.
 *
 * A track begins after its gap and ends where the next one begins, as source.c has it for a cue
 * sheet: a CHD made from a Redump set gives the same tracks to the sample.
 */
#define OS_PORT_IMPL
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libchdr/chd.h>
#include <libchdr/cdrom.h>

#include "host/source_disc.h"

enum { RAW = 2352, COOKED = 2048 };

typedef struct {
    chd_file *chd;
    long per_hunk, hunks;               /* sectors a hunk, hunks in the file */
    unsigned hunk_bytes;
    unsigned char *hunk[OS_DISC_READERS];   /* each reader's hunk unpacked last, and which it is */
    long have[OS_DISC_READERS];
    int  ntracks;
    struct { long first, sectors, in_file; } part[OS_DISC_TRACKS];     /* a track's sectors as kept: the disc's number of the first, how many, where in the file */
} chd_keep;

static void chd_close_disc(os_disc *d)
{
    chd_keep *k = d->impl;
    if (!k) return;
    if (k->chd) chd_close(k->chd);
    for (int w = 0; w < OS_DISC_READERS; w++) free(k->hunk[w]);
    free(k);
    d->impl = NULL;
}

static int chd_sector(os_disc *d, int who, const os_disc_track *t, long sector, unsigned char *out)
{
    chd_keep *k = d->impl;
    for (int i = 0; i < k->ntracks; i++) {
        if (sector < k->part[i].first || sector >= k->part[i].first + k->part[i].sectors) continue;
        const long at = k->part[i].in_file + (sector - k->part[i].first), hunk = at / k->per_hunk;
        if (hunk >= k->hunks) return 0;
        if (!k->hunk[who]) { k->hunk[who] = malloc(k->hunk_bytes); k->have[who] = -1; }
        if (!k->hunk[who]) return 0;
        if (k->have[who] != hunk) {
            k->have[who] = -1;
            if (chd_read(k->chd, (uint32_t)hunk, k->hunk[who]) != CHDERR_NONE) return 0;
            k->have[who] = hunk;
        }
        const unsigned char *in = k->hunk[who] + (at % k->per_hunk) * CD_FRAME_SIZE;
        if (!t->audio) { memcpy(out, in + t->user, COOKED); return 1; }
        for (int b = 0; b < RAW; b += 2) { out[b] = in[b + 1]; out[b + 1] = in[b]; }     /* (kept high byte first) */
        return 1;
    }
    return 0;
}

int os_disc_chd_open(os_disc *d, const char *path, char *why, size_t n)
{
    chd_keep *k = calloc(1, sizeof *k);
    if (!k) return 0;
    d->impl = k; d->sector = chd_sector; d->close = chd_close_disc;
    snprintf(d->form, sizeof d->form, "chd");
    const chd_error err = chd_open(path, CHD_OPEN_READ, NULL, &k->chd);
    if (err != CHDERR_NONE) {
        k->chd = NULL;
        if (why && n) snprintf(why, n, "\"%s\" cannot be read as a CHD (%s)%s.", path, chd_error_string(err),
                               err == CHDERR_REQUIRES_PARENT ? ": it is a difference from another CHD, which is not read" : "");
        return 0;
    }
    const chd_header *head = chd_get_header(k->chd);
    if (!head->hunkbytes || head->hunkbytes % CD_FRAME_SIZE) {
        if (why && n) snprintf(why, n, "\"%s\" is a CHD, but not of a CD.", path);
        return 0;
    }
    k->hunk_bytes = head->hunkbytes;
    k->per_hunk = head->hunkbytes / CD_FRAME_SIZE;
    k->hunks = (long)head->totalhunks;
    long in_file = 0, on_disc = 0;
    for (int i = 0; i < OS_DISC_TRACKS; i++) {
        char text[256], type[32] = "", sub[32] = "", pgtype[32] = "", pgsub[32] = "";
        int number = 0, frames = 0, pregap = 0, postgap = 0;
        uint32_t len = 0;
        if (chd_get_metadata(k->chd, CDROM_TRACK_METADATA2_TAG, (uint32_t)i, text, sizeof text - 1, &len, NULL, NULL) == CHDERR_NONE) {
            text[len < sizeof text ? len : sizeof text - 1] = 0;
            if (sscanf(text, CDROM_TRACK_METADATA2_FORMAT, &number, type, sub, &frames, &pregap, pgtype, pgsub, &postgap) < 4) break;
        } else if (chd_get_metadata(k->chd, CDROM_TRACK_METADATA_TAG, (uint32_t)i, text, sizeof text - 1, &len, NULL, NULL) == CHDERR_NONE) {
            text[len < sizeof text ? len : sizeof text - 1] = 0;
            if (sscanf(text, CDROM_TRACK_METADATA_FORMAT, &number, type, sub, &frames) < 4) break;
        } else break;
        if (frames <= 0) break;
        const int gap = pgtype[0] == 'V' ? pregap : 0;         /* (the gap's sectors are in the file only when its kind begins with V) */
        os_disc_track *t = &d->track[d->ntracks++];
        memset(t, 0, sizeof *t);
        t->number = number; t->audio = !strcmp(type, "AUDIO");
        t->start = on_disc + gap;
        k->part[k->ntracks].first = on_disc; k->part[k->ntracks].sectors = frames; k->part[k->ntracks].in_file = in_file;
        k->ntracks++;
        on_disc += frames;
        in_file += (frames + 3L) / 4 * 4;
    }
    if (!d->ntracks) {
        if (why && n) snprintf(why, n, "\"%s\" is a CHD without the tracks of a CD.", path);
        return 0;
    }
    for (int i = 0; i < d->ntracks; i++) d->track[i].sectors = (i + 1 < d->ntracks ? d->track[i + 1].start : on_disc) - d->track[i].start;
    return 1;
}
