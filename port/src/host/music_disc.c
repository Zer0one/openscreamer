/* music_disc.c - the drive the music comes from: see music_disc.h */
#include <stdio.h>
#include <string.h>

#include "engine/state.h"
#include "host/host.h"
#include "host/link.h"
#include "host/music_disc.h"
#include "host/port.h"
#include "host/source.h"

int os_drive_disc(void)
{
    const os_drive *d = os_drive_now();
    return !d ? OS_DRIVE_OWN : d->doing != OS_DRIVE_READY ? OS_DRIVE_NOTHING : d->in;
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

/* what was asked last, and the drive on its way there */
static void drive_ask(os_drive *d, int open)
{
    d->asked++;
    d->open = open;
    if (!open) d->pick = 0;
    if (open && d->doing != OS_DRIVE_OPEN && d->doing != OS_DRIVE_OPENING) { d->doing = OS_DRIVE_OPENING; d->left = OS_DRIVE_OPENS; }
    if (!open && d->doing == OS_DRIVE_OPEN) { d->doing = OS_DRIVE_CLOSING; d->left = OS_DRIVE_CLOSES; }
}

/* another disc in the tray, and the tray closes; or it stays open, until somebody closes it */
static void drive_take(os_drive *d, const os_drive *disc, int close)
{
    d->in = disc->in; d->first = disc->first; d->last = disc->last; d->id = disc->id;
    memcpy(d->path, disc->path, sizeof d->path);
    if (close) drive_ask(d, 0); else d->asked++;
}

void os_drive_time(uint32_t us)
{
    os_drive *d = os_drive_now();
    if (!d || d->doing == OS_DRIVE_READY || d->doing == OS_DRIVE_OPEN) return;
    d->left -= (int32_t)(us < 100000 ? us : 100000);       /* (not the time a window was open) */
    if (d->left > 0) return;
    d->left = 0;
    switch (d->doing) {
    case OS_DRIVE_OPENING: d->doing = OS_DRIVE_OPEN; if (!d->open) { d->doing = OS_DRIVE_CLOSING; d->left = OS_DRIVE_CLOSES; } break;
    case OS_DRIVE_CLOSING: d->doing = OS_DRIVE_READING; d->left = OS_DRIVE_READS; break;
    default:
        d->doing = OS_DRIVE_READY;
        if (d->in == OS_DRIVE_OTHER && !d->first) host_notice(OS_NOTICE_DISC_SILENT);
    }
}

void os_drive_rest(void)
{
    os_drive *d = os_drive_now();
    if (!d) return;
    d->doing = d->open ? OS_DRIVE_OPEN : OS_DRIVE_READY;
    d->left = 0;
}

int os_drive_doing(void) { return os_drive_now() ? os_drive_now()->doing : OS_DRIVE_READY; }

void os_drive_state_list(os_state *io)
{
    os_drive *d = os_drive_now();
    int32_t asked = d ? d->asked : 0, doing = d ? d->doing : 0, left = d ? d->left : 0;
    uint32_t id = d ? d->id : 0;
    os_state_var(io, asked); os_state_var(io, doing); os_state_var(io, left); os_state_var(io, id);
    if (os_state_reading(io) && d && asked == d->asked && id == d->id) { d->doing = doing; d->left = left; }
}

int os_drive_put(const char *path, int close)
{
    os_drive *d = os_drive_now(), found;
    if (!d) return 0;
    const char *own = os_music_own(NULL, NULL);
    if (own && os_same_place(own, path)) { os_drive_own(close); return 1; }      /* (the disc the game was loaded from) */
    if (!os_drive_look(path, &found)) { host_notice(OS_NOTICE_DISC_UNREADABLE); return 0; }
    const int other = d->in != OS_DRIVE_OTHER || strcmp(d->path, found.path);
    drive_take(d, &found, close);
    if (other && d->first) printf("music disc: \"%s\", audio tracks %d to %d\n", d->path, d->first, d->last);
    return 1;
}

static void drive_set(int in, int close)
{
    const os_drive disc = { .in = in };
    if (os_drive_now()) drive_take(os_drive_now(), &disc, close);
}

void os_drive_own(int close)   { drive_set(OS_DRIVE_OWN, close); }
/* (from an image the disc is the thing itself; a folder's or an archive's music lies in no drive) */
void os_drive_empty(int close) { drive_set(os_content_image() ? OS_DRIVE_NOTHING : OS_DRIVE_OWN, close); }

void os_drive_tray(int open) { if (os_drive_now() && os_drive_now()->open != (open != 0)) drive_ask(os_drive_now(), open != 0); }
int  os_drive_tray_open(void) { return os_drive_now() && os_drive_now()->open; }

/* (nobody is kept waiting for a window in a network game) */
static int asks(void) { return host_file_window() && !link_here(); }

void os_drive_eject(void)
{
    os_drive *d = os_drive_now();
    if (!d) return;
    if (d->open) { if (asks()) os_drive_own(1); else os_drive_tray(0); return; }
    if (d->doing != OS_DRIVE_READY) return;
    os_drive_tray(1);
    d->pick = asks();
}

void os_drive_pick(void)
{
    static const char *const endings[] = { "cue", "chd", NULL };
    os_drive *d = os_drive_now();
    char path[1024];
    if (!d || !d->pick || d->doing != OS_DRIVE_OPEN) return;
    d->pick = 0;
    if (host_file_pick("An audio CD to play instead of the game's music: a .cue file with its .bin files, or a .chd",
                       endings, NULL, path, sizeof path) <= 0) return;
    if (!os_drive_put(path, 1)) os_drive_tray(0);          /* (not to be read: the disc before stays in) */
}
