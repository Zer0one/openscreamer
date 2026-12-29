/* music_disc.c - the drive the music comes from: see music_disc.h */
#include <stdio.h>
#include <string.h>

#include "host/host.h"
#include "host/link.h"
#include "host/music_disc.h"
#include "host/port.h"
#include "host/source.h"

int os_drive_disc(void)
{
    const os_drive *d = os_drive_now();
    return !d ? OS_DRIVE_OWN : d->open ? OS_DRIVE_NOTHING : d->in;
}

const char *os_drive_tracks(int *first, int *last)
{
    const os_drive *d = os_drive_now();
    if (os_drive_disc() != OS_DRIVE_OTHER || !d->first) return NULL;
    if (first) *first = d->first;
    if (last) *last = d->last;
    return d->path;
}

uint32_t os_drive_id(void)
{
    const int in = os_drive_disc();
    return in == OS_DRIVE_OWN ? 0 : in == OS_DRIVE_NOTHING ? 1 : os_drive_now()->id;
}

static int ends_in(const char *path, const char *ending)
{
    const size_t n = strlen(path), e = strlen(ending);
    if (n < e) return 0;
    for (size_t i = 0; i < e; i++) if ((path[n - e + i] | 0x20) != ending[i]) return 0;
    return 1;
}

int os_drive_look(const char *path, os_drive *found)
{
    char why[400] = "";
    if (strlen(path) >= sizeof found->path || !(ends_in(path, ".cue") || ends_in(path, ".chd"))) return 0;
    os_source *s = os_source_open_music(path, why, sizeof why);
    if (!s || os_source_kind(s) != OS_SOURCE_DISC) {
        fprintf(stderr, "music disc: \"%s\" cannot be read%s%s\n", path, why[0] ? ": " : "", why);
        os_source_close(s);
        return 0;
    }
    memset(found, 0, sizeof *found);
    found->in = OS_DRIVE_OTHER;
    snprintf(found->path, sizeof found->path, "%s", path);
    if (!os_source_tracks(s, &found->first, &found->last)) found->first = found->last = 0;
    uint32_t id = 2166136261u;                          /* (FNV-1a over the numbers) */
    for (int t = found->first; t && t <= found->last; t++) id = ((id ^ (uint32_t)t) * 16777619u ^ (uint32_t)os_source_track_frames(s, t)) * 16777619u;
    found->id = id | 2;                                 /* (0 and 1 are taken: os_drive_id) */
    os_source_close(s);
    return 1;
}

int os_drive_put(const char *path)
{
    os_drive *d = os_drive_now(), found;
    if (!d) return 0;
    const char *own = os_music_own(NULL, NULL);
    if (own && os_same_place(own, path)) { os_drive_own(); return 1; }      /* (the disc the game was loaded from) */
    if (!os_drive_look(path, &found)) { host_notice("This disc image cannot be read."); return 0; }
    *d = found;
    if (d->first) printf("music disc: \"%s\", audio tracks %d to %d\n", d->path, d->first, d->last);
    else host_notice("This disc has no audio tracks.");
    return 1;
}

static void drive_set(int in)
{
    os_drive *d = os_drive_now();
    if (!d) return;
    memset(d, 0, sizeof *d);
    d->in = in;
}

void os_drive_own(void)   { drive_set(OS_DRIVE_OWN); }
/* (from an image the disc is the thing itself; a folder's or an archive's music lies in no drive) */
void os_drive_empty(void) { drive_set(os_content_image() ? OS_DRIVE_NOTHING : OS_DRIVE_OWN); }

void os_drive_tray(int open) { if (os_drive_now()) os_drive_now()->open = open != 0; }
int  os_drive_tray_open(void) { return os_drive_now() && os_drive_now()->open; }

void os_drive_eject(void)
{
    static const char *const endings[] = { "cue", "chd", NULL };
    char path[1024];
    /* (nobody is kept waiting for a window in a network game) */
    const int window = host_file_window() && !link_here();
    if (os_drive_tray_open()) {
        if (window) os_drive_own(); else os_drive_tray(0);
        return;
    }
    os_drive_tray(1);
    if (!window || host_file_pick("An audio CD to play instead of the game's music: a .cue file with its .bin files, or a .chd",
                                  endings, NULL, path, sizeof path) <= 0) return;
    if (!os_drive_put(path)) os_drive_tray(0);          /* (not to be read: the disc before stays in) */
}
