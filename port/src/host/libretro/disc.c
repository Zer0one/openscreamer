/*
 * disc.c - the frontend's Disc Control: the player's own audio CD in the drive, for the music alone
 * (host/music_disc.h; the rules are there and in common/cdaudio.c).
 *
 * Every content offers it, a folder and an archive too: disc 0 is what the game was loaded with, and
 * "Load New Disc" adds one.  As in PCSX ReARMed and Genesis Plus GX the list has room for some
 * discs, an index past the last is no disc, and a restart leaves the disc in the drive, as the
 * machine's button did.  Unlike them the core has no initial image (set_initial_image): the frontend would
 * put the last disc in by itself at the next load, and a game loaded always has its own.
 *
 * The frontend is told that the tray is open or closed as soon as it asked for that, and the drive takes
 * its time for the game alone.  It closes the tray on the old disc for a moment before it changes to a new one:
 * no time passes between the two.
 */
#include <stdio.h>
#include <string.h>

#include "core.h"
#include "engine/content_profile.h"
#include "host/music_disc.h"
#include "host/port.h"

/* the disc the list stands at goes into the drive, and the tray closes or stays open; 0: it cannot be read now */
static int insert(core *c, int close)
{
    const core_discs *d = &c->discs;
    if (d->index == 0) os_drive_own(close);
    else if (d->index >= d->count || !d->path[d->index][0]) os_drive_empty(close);
    else return os_drive_put(d->path[d->index], close);
    return 1;
}

static bool set_eject_state(bool ejected)
{
    core *c = core_get();
    if (!c->on) return false;
    if (ejected) { os_drive_tray(1); return true; }
    return insert(c, 1) != 0;
}

static bool get_eject_state(void) { return os_drive_tray_open() != 0; }
static unsigned get_image_index(void) { return (unsigned)core_get()->discs.index; }
static unsigned get_num_images(void) { return (unsigned)core_get()->discs.count; }

static bool set_image_index(unsigned index)
{
    core *c = core_get();
    if (!c->on || !os_drive_tray_open() || index > (unsigned)c->discs.count) return false;
    c->discs.index = (int)index;
    insert(c, 0);               /* (in the open tray already: the eject button of the game's CD player may be what closes it) */
    return true;
}

static void take_out(core_discs *d, int at)
{
    for (int i = at; i + 1 < d->count; i++) memcpy(d->path[i], d->path[i + 1], sizeof d->path[i]);
    d->count--;
    if (d->index > at || d->index > d->count) d->index--;
}

static bool replace_image_index(unsigned index, const struct retro_game_info *info)
{
    core *c = core_get();
    core_discs *d = &c->discs;
    os_drive found;
    if (!c->on || index == 0 || index >= (unsigned)d->count) return false;     /* (the game's own disc stays the first) */
    if (!info || !info->path) { take_out(d, (int)index); return true; }
    if (os_drive_look(info->path, &found)) {
        snprintf(d->path[index], sizeof d->path[index], "%s", info->path);
        return true;
    }
    core_notice(RETRO_LOG_WARN, "This disc image cannot be read. Load a .cue or .chd file.");
    if (!d->path[index][0]) take_out(d, (int)index);
    return false;
}

static bool add_image_index(void)
{
    core *c = core_get();
    if (!c->on || c->discs.count >= CORE_DISCS) return false;
    c->discs.path[c->discs.count++][0] = 0;
    return true;
}

/* a file's name without its folder and its ending; the game's own disc by the game's name */
static bool get_image_label(unsigned index, char *label, size_t size)
{
    core *c = core_get();
    if (!c->on || !size || index >= (unsigned)c->discs.count) return false;
    if (!index) { snprintf(label, size, "%s", os_content_name(c->game)); return true; }
    const char *path = c->discs.path[index], *name = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') name = p + 1;
    if (!*name) return false;
    const char *dot = strrchr(name, '.');
    snprintf(label, size, "%.*s", (int)(dot && dot > name ? (size_t)(dot - name) : strlen(name)), name);
    return true;
}

/* (not from the second copy of the core that RetroArch's run-ahead loads: the frontend would talk to that
   one from then on, and the sound is this one's) */
void core_disc_declare(retro_environment_t env)
{
    if (core_first()) return;
    static struct retro_disk_control_callback basic = {
        set_eject_state, get_eject_state, get_image_index, set_image_index, get_num_images, replace_image_index, add_image_index
    };
    static struct retro_disk_control_ext_callback more = {
        set_eject_state, get_eject_state, get_image_index, set_image_index, get_num_images, replace_image_index, add_image_index,
        NULL, NULL, get_image_label
    };
    unsigned version = 0;
    if (env(RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION, &version) && version >= 1) env(RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE, &more);
    else env(RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE, &basic);
}

void core_disc_begin(core *c, int again)
{
    if (again && c->discs.count) { insert(c, 1); os_drive_rest(); return; }
    c->discs.count = 1;
    c->discs.index = 0;
    c->discs.path[0][0] = 0;
}
