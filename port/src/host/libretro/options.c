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
 *   Screamer: Music                the option OS_MUSICFROM, which a song asks for when it begins
 *                                  (host/settings.h): the launcher's MUSIC line
 *   <game>: Version (Restart)      which version of the game is played: the program's -data and
 *                                  -version.  One option a game, the loaded game's with the
 *                                  versions found, in archives and folders alike, and for a
 *                                  disc image with the one that was loaded
 *                                  (core_options_versions).  Read by content.c, which finds them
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
#include "host/settings.h"

static const char *const version_key[] = { "", "openscreamer_version_screamer", "openscreamer_version_screamer2", "openscreamer_version_rally" };

/*
 * THE VERSION OPTIONS, DECLARED FOR WHAT WAS LOADED.  The table of options has every version the
 * project knows (engine/releases.c; tests/releases.c holds the two together): that is what is
 * declared while nothing is loaded, so that a choice kept by the frontend is read back whatever
 * it is.  With a game loaded its option is declared again -- the same options, other values, as
 * the frontend allows; the other two games' stay as the table has them.  None is ever hidden.
 *
 *   more versions than one were found   Auto and the versions, by their names
 *   one was found                       that one
 *   a disc image                        the version loaded, and nothing else
 *
 * The versions found are content.c's list: of an archive, zipped or unpacked, of a folder of the
 * game's files, which is one version, or of the two together.  The one version is the value the
 * frontend keeps, under its name: "auto" in most cases, so that showing it changes nothing kept.
 * A kept choice that is not among those found stays in the list, marked so: the frontend would
 * otherwise put the default in its place and write that, and the choice made where the game has
 * more versions would be lost.  A disc image is not a place a version is chosen in: its one
 * value is whatever is kept, called by the image's version, and so the choice stays.
 */
enum { VERSION_SLOTS = RETRO_NUM_CORE_OPTION_VALUES_MAX };
static struct retro_core_option_value version_table[4][VERSION_SLOTS];      /* as the table of options has them */
static char version_text[VERSION_SLOTS][2][112];                            /* what was found: values and labels */
static int  version_table_kept;

static struct retro_core_option_v2_definition *version_def(int game)
{
    struct retro_core_option_v2_definition *def = option_defs_us;
    while (def->key && strcmp(def->key, version_key[game])) def++;
    return def->key ? def : NULL;
}

void core_options_versions(retro_environment_t env, int game, const char *const *ids, const char *const *names, int found, const char *kept, int image)
{
    int changed = 0;
    for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) {
        struct retro_core_option_v2_definition *def = version_def(g);
        struct retro_core_option_value now[VERSION_SLOTS];
        if (!def) return;
        if (!version_table_kept) memcpy(version_table[g], def->values, sizeof version_table[g]);
        memcpy(now, version_table[g], sizeof now);
        if (found > 0 && g == game) {
            int n = found > 1, there = !kept || image;          /* (more than one: Auto first, as the table has it) */
            for (int i = 0; i < found && n < VERSION_SLOTS - 2; i++, n++) {
                const int it = kept && !strcmp(kept, ids[i]);
                snprintf(version_text[n][0], sizeof version_text[n][0], "%s", image ? (kept ? kept : "auto") : found > 1 || it ? ids[i] : "auto");
                snprintf(version_text[n][1], sizeof version_text[n][1], "%s", names[i]);
                there |= it;
                now[n].value = version_text[n][0]; now[n].label = version_text[n][1];
            }
            if (!there) {
                const char *name = kept;
                for (int i = 1; i < VERSION_SLOTS && version_table[g][i].value; i++)
                    if (!strcmp(version_table[g][i].value, kept)) name = version_table[g][i].label;
                snprintf(version_text[n][0], sizeof version_text[n][0], "%s", kept);
                snprintf(version_text[n][1], sizeof version_text[n][1], "%s (not found here)", name);
                now[n].value = version_text[n][0]; now[n].label = version_text[n][1];
                n++;
            }
            now[n].value = now[n].label = NULL;
        }
        for (int i = 0; i < VERSION_SLOTS; i++) {
            const char *a = def->values[i].value, *b = now[i].value, *la = def->values[i].label, *lb = now[i].label;
            changed |= (a == NULL) != (b == NULL) || (a && strcmp(a, b)) || (la == NULL) != (lb == NULL) || (la && strcmp(la, lb));
            if (!a && !b) break;
        }
        memcpy(def->values, now, sizeof now);
        def->default_value = now[0].value;          /* ("auto", or the one version when that is what is kept) */
    }
    if (changed || !version_table_kept) {
        bool categories = false;
        libretro_set_core_options(env, &categories);
    }
    version_table_kept = 1;
}

void core_options_declare(retro_environment_t env)
{
    core_options_versions(env, 0, NULL, NULL, 0, NULL, 0);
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
    c->chosen.music_from = is(c, "openscreamer_screamer_music", "fm") ? MUSIC_FROM_FM : MUSIC_FROM_CD;
}

const char *core_options_version(core *c, int game)
{
    if (game < OS_GAME_SCREAMER || game > OS_GAME_RALLY) return NULL;
    struct retro_variable var = { version_key[game], NULL };
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value && strcmp(var.value, "auto") ? var.value : NULL;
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
