/*
 * options.c - the Libretro core: the Core Options, from the frontend's values to what the
 * program is told.  The definitions (keys, labels, help) are in libretro_core_options.h.
 *
 *   Resolution (Restart)           the program's -res at the start; Auto is the size the program
 *                                  starts a game in when nothing is chosen
 *   ...: Colors (Restart)          the program's -colors at the start
 *   ...: Mirrored Picture          the options OS_MIRROR and OS_UPDOWN, which a race asks for
 *   ...: Upside-Down Picture       when it is made ready -- what the launcher's two lines set
 *   Gamepad Rumble                 the adapter's own: the motors are told, or are not (controls.c)
 *
 * They are the launcher's SCREEN, COLORS, MIRROR and UPDOWN lines.  Its RENDER and BACKEND lines
 * are 3Dfx's, which the core does not have yet; its CONTROLS page is the frontend's remapping.
 *
 * NOTHING IS CHANGED IN SILENCE (AGENTS.md): a choice the game's files cannot give is said in a
 * notice when a game starts with it, and the game goes on with what it has.
 * An option of other games than the one in hand does nothing, as its label says.
 *
 * This file does not include host/port.h: the template's code must keep the C library's own
 * memory calls.
 */

#include "libretro_core_options.h"

#include "core.h"
#include "engine/content_profile.h"

void core_options_declare(retro_environment_t env)
{
    bool categories = false;
    libretro_set_core_options(env, &categories);
}

static int is(core *c, const char *key, const char *value)
{
    struct retro_variable var = { key, NULL };
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value && !strcmp(var.value, value);
}

void core_options_read(core *c)
{
    /* Auto, and a value this core does not know: as the program with a window starts a game with
       no settings file -- Screamer Rally in 640x400 (res_init), the other two in 320x200 */
    c->chosen.high     = is(c, "openscreamer_resolution", "640x400")
                      || (!is(c, "openscreamer_resolution", "320x200") && c->game == OS_GAME_RALLY);
    c->chosen.colors65 = is(c, "openscreamer_colors", "65k");
    c->chosen.mirror   = is(c, "openscreamer_mirrored", "enabled");
    c->chosen.updown   = is(c, "openscreamer_upside_down", "enabled");
    c->chosen.rumble   = !is(c, "openscreamer_rumble", "disabled");
}

int core_options_changed(core *c)
{
    bool updated = false;
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated;
}

void core_options_fit(core *c, core_choice *want)
{
    const char *name = os_content_name(c->game);
    if (c->game == OS_GAME_SCREAMER) want->colors65 = 0;
    else if (want->colors65 && !c->has.colors65) {
        core_notice(RETRO_LOG_WARN, "%s: the 65K-color graphics files are not all in the game's folder. 256 colors.", name);
        want->colors65 = 0;
    }
    if (want->high && !(want->colors65 ? c->has.high65 : c->has.high)) {
        core_notice(RETRO_LOG_WARN, "%s: the high-resolution files are not all in the game's folder. 320x200.", name);
        want->high = 0;
    }
    if (c->game == OS_GAME_RALLY) want->mirror = want->updown = 0;
}
