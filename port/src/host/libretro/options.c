/*
 * options.c - the Libretro core: the Core Options, from the frontend's values to what the
 * program is told.  The definitions (keys, labels, help) are in libretro_core_options.h.
 *
 *   Network Game Fixes             the option OS_NETFIXES, which a game asks for when its player starts a
 *                                  network game (host/settings.h): the launcher's NET FIXES line
 *   Screamer 2 / Rally: Damaged Car Fix
 *                                  the option OS_CARFIX, which a race asks for as it begins: the launcher's CAR FIX line
 *   Resolution (Restart)           the program's -res at the start; Auto is the size the program
 *                                  starts a game in when nothing is chosen
 *   Frame Rate                     the pictures the frontend is told to ask for in a second, a step of the
 *                                  game each (libretro.c, TIME; host/clock.h)
 *   Screamer: Physics,             the options OS_S1PHYSICS, OS_S2PHYSICS and OS_RALLYPHYSICS, which a race asks for
 *   Screamer 2: Physics,           at every picture
 *   Screamer Rally: Physics        and a network game when its player starts it (host/settings.h): the launcher's PHYS lines
 *   Default View                   the option OS_DEFAULTVIEW, which a race asks for as it begins
 *                                  (host/settings.h, default_view)
 *   Screamer Rally: Steering       the option OS_RALLYSTEER, asked where the game's controls are read
 *   Sensitivity, and Player 2's    anew, as a race or the menus begin (host/settings.h, rally_steering)
 *   ...: Colors (Restart)          the program's -colors at the start
 *   ...: Render Mode               the program's -renderer at the start; 3Dfx has one size and its
 *                                  colours, so the two above are not asked then
 *   ...: 3Dfx Backend              the program's -backend at the start.  OpenGL and Vulkan are drawn in a
 *                                  context of the frontend's, which can be asked for only as a
 *                                  game is loaded (gl.c, vk.c): without it the next draws, from
 *                                  Vulkan to OpenGL to the CPU, and a notice says so
 *   ...: 3Dfx Logo (Restart)       the option OS_3DFXLOGO, asked as a game starts in 3Dfx: the launcher's
 *                                  LOGO line (host/settings.h, logo_3dfx)
 *   ...: Mirrored Picture          the options OS_MIRROR and OS_UPDOWN, which a race asks for
 *   ...: Upside-Down Picture       when it is made ready -- what the launcher's two lines set
 *   Gamepad Rumble                 the adapter's own: the motors are told, or are not (controls.c)
 *   Screamer Rally: Steering ...   the option OS_RALLYSTEER, which a race asks for when it begins
 *   Screamer: Music                the options OS_MUSICFROM and OS_MUSICCARD, which a song asks for
 *                                  when it begins (host/settings.h): the launcher's MUSIC line, and
 *                                  for the FM songs the sound card
 *   DOS Mixer: CD Volume, Effects  the option OS_MIXER, at once (host/settings.h, mixer_apply): the
 *   Volume, FM Volume (Screamer Only)  launcher's CD VOLUME, FX VOLUME and FM VOLUME lines
 *   <game>: Version (Restart)      which version of the game is played: the program's -data and
 *                                  -version.  One option a game, the loaded game's with the
 *                                  versions found, in archives and folders alike, and for a
 *                                  disc image with the one that was loaded
 *                                  (core_options_versions).  Read by content.c, which finds them
 *
 * They are the launcher's SCREEN, COLORS, RENDER, BACKEND, MIRROR and UPDOWN lines; BACKEND
 * without its Metal, for which RetroArch 1.22.2 gives a core no context.  Its CONTROLS page is the
 * frontend's remapping.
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
#include "common/glide/gpu_backend.h"
#include "common/glide/render_3dfx.h"
#include "common/detail.h"
#include "engine/content_profile.h"
#include "host/clock.h"
#include "host/settings.h"

#define DETAIL_KEY "openscreamer_detail"
static const char *const version_key[] = { "", "openscreamer_version_screamer", "openscreamer_version_screamer2", "openscreamer_version_rally" };

/*
 * THE VERSION OPTIONS, DECLARED FOR WHAT WAS LOADED.  The table of options has every version the
 * project knows (engine/releases.c; tests/releases.c holds the two together): that is what is
 * declared while nothing is loaded, so that a choice kept by the frontend is read back whatever
 * it is.  With a game loaded its option is declared again -- the same options, other values, as
 * the frontend allows; the other two games' stay as the table has them.  None is ever hidden.
 *
 *   more versions than one were found   those, by their names; the first is the default
 *   a disc image, or the game's folder  that one, and nothing else
 *
 * The versions found are content.c's list, an archive's, English first (the table's order).
 * A value the frontend keeps that is not among several found is replaced by the default, as
 * frontends do with a value an option has not.  Where there is one version nothing is chosen:
 * its one value is whatever is kept, called by that version's name, and so a choice made where
 * the game has more versions stays what it was.
 */
enum { VERSION_SLOTS = RETRO_NUM_CORE_OPTION_VALUES_MAX };
static struct retro_core_option_value version_table[4][VERSION_SLOTS];      /* as the table of options has them */
static char version_text[VERSION_SLOTS][2][112];                            /* what was found: values and labels */
static int  version_table_kept;

static struct retro_core_option_v2_definition *def_of(const char *key)
{
    struct retro_core_option_v2_definition *def = option_defs_us;
    while (def->key && strcmp(def->key, key)) def++;
    return def->key ? def : NULL;
}

void core_options_versions(retro_environment_t env, int game, const char *const *ids, const char *const *names, int found, const char *kept)
{
    int changed = 0;
    for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) {
        struct retro_core_option_v2_definition *def = def_of(version_key[g]);
        struct retro_core_option_value now[VERSION_SLOTS];
        if (!def) return;
        if (!version_table_kept) memcpy(version_table[g], def->values, sizeof version_table[g]);
        memcpy(now, version_table[g], sizeof now);
        if (found > 0 && g == game) {
            int n = 0;
            for (; n < found && n < VERSION_SLOTS - 1; n++) {
                snprintf(version_text[n][0], sizeof version_text[n][0], "%s", found == 1 && kept ? kept : ids[n]);
                snprintf(version_text[n][1], sizeof version_text[n][1], "%s", names[n]);
                now[n].value = version_text[n][0]; now[n].label = version_text[n][1];
            }
            now[n].value = now[n].label = NULL;
        }
        for (int i = 0; i < VERSION_SLOTS; i++) {
            const char *a = def->values[i].value, *b = now[i].value, *la = def->values[i].label, *lb = now[i].label;
            changed |= (a == NULL) != (b == NULL) || (a && strcmp(a, b)) || (la == NULL) != (lb == NULL) || (la && strcmp(la, lb));
            if (!a && !b) break;
        }
        memcpy(def->values, now, sizeof now);
        def->default_value = now[0].value;          /* (English, where it was found: the table's order) */
    }
    if (changed || !version_table_kept) {
        bool categories = false;
        libretro_set_core_options(env, &categories);
    }
    version_table_kept = 1;
}

void core_options_declare(retro_environment_t env)
{
    core_options_versions(env, 0, NULL, NULL, 0, NULL);
}

static int is(core *c, const char *key, const char *value)
{
    struct retro_variable var = { key, NULL };
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value && !strcmp(var.value, value);
}

static int steering(core *c, const char *key)
{
    return is(c, key, "low") ? 8 : is(c, key, "high") ? 12 : 0;
}

static int percent(core *c, const char *key)
{
    struct retro_variable var = { key, NULL };
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value ? atoi(var.value) : 100;
}

void core_options_read(core *c)
{
    /* Auto, and a value this core does not know: as the program with a window starts a game with
       no settings file -- Screamer Rally in 640x400 (res_init), the other two in 320x200 */
    c->chosen.high     = is(c, "openscreamer_resolution", "640x400")
                      || (!is(c, "openscreamer_resolution", "320x200") && c->game == OS_GAME_RALLY);
    c->chosen.rate     = is(c, "openscreamer_frame_rate", "60") ? HOST_RATE_FAST : is(c, "openscreamer_frame_rate", "30") ? HOST_RATE_SLOW : HOST_RATE;
    c->chosen.colors65 = !is(c, "openscreamer_colors", "256");
    c->chosen.glide    = is(c, "openscreamer_render_mode", "3dfx");
    c->chosen.backend  = is(c, "openscreamer_3dfx_backend", "cpu") ? OS_BACKEND_CPU
                       : is(c, "openscreamer_3dfx_backend", "vulkan") ? OS_BACKEND_VULKAN : OS_BACKEND_OPENGL;
    c->chosen.mirror   = is(c, "openscreamer_mirrored", "enabled");
    c->chosen.view     = is(c, "openscreamer_default_view", "road") ? 1 : is(c, "openscreamer_default_view", "cockpit") ? 2
                       : is(c, "openscreamer_default_view", "near") ? 3 : is(c, "openscreamer_default_view", "far") ? 4 : 0;
    c->chosen.updown   = is(c, "openscreamer_upside_down", "enabled");
    c->chosen.steer[0] = steering(c, "openscreamer_rally_steering");
    c->chosen.steer[1] = steering(c, "openscreamer_rally_steering_p2");
    c->chosen.rumble   = !is(c, "openscreamer_rumble", "disabled");
    c->chosen.music_card = is(c, "openscreamer_screamer_music", "opl2") ? MUSIC_CARD_OPL2
                         : is(c, "openscreamer_screamer_music", "awe32") ? MUSIC_CARD_AWE32
                         : is(c, "openscreamer_screamer_music", "gravis") ? MUSIC_CARD_GRAVIS : MUSIC_CARD_OPL3;     /* (Auto's too, where no track is found) */
    c->chosen.music_from = is(c, "openscreamer_screamer_music", "cd") ? MUSIC_FROM_CD
                         : c->chosen.music_card != MUSIC_CARD_OPL3 || is(c, "openscreamer_screamer_music", "opl3") ? MUSIC_FROM_FM : MUSIC_FROM_AUTO;
    c->chosen.network_fixes = !is(c, "openscreamer_network_fixes", "disabled");
    c->chosen.detail   = is(c, DETAIL_KEY, "low") ? DETAIL_LOW : is(c, DETAIL_KEY, "mid") ? DETAIL_MID : is(c, DETAIL_KEY, "high") ? DETAIL_HIGH
                       : is(c, DETAIL_KEY, "ultra_plus") ? DETAIL_ULTRA_PLUS : DETAIL_ULTRA;
    c->chosen.car_fix = !is(c, "openscreamer_damaged_car_fix", "disabled");
    c->chosen.physics[0] = is(c, "openscreamer_screamer_physics", "50") ? 50 : 30;
    c->chosen.physics[1] = is(c, "openscreamer_screamer2_physics", "20") ? 20 : is(c, "openscreamer_screamer2_physics", "40") ? 40 : 30;
    c->chosen.physics[2] = is(c, "openscreamer_rally_physics", "50") ? 50 : is(c, "openscreamer_rally_physics", "40") ? 40 : 30;
    c->chosen.logo     = !is(c, "openscreamer_3dfx_logo", "disabled");
    c->chosen.mix_cd   = percent(c, "openscreamer_cd_volume");
    c->chosen.mix_fx   = percent(c, "openscreamer_effects_volume");
    c->chosen.mix_fm   = percent(c, "openscreamer_screamer_fm_volume");
}

const char *core_options_version(core *c, int game)
{
    if (game < OS_GAME_SCREAMER || game > OS_GAME_RALLY) return NULL;
    struct retro_variable var = { version_key[game], NULL };
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value ? var.value : NULL;
}

/* DETAIL CHOSEN IN A GAME'S MENU goes to the frontend (RETRO_ENVIRONMENT_SET_VARIABLE, as Cannonball's core does
   with its menu's): asked first, with nothing in it, whether it takes such a word.  Another copy of the core,
   which a frontend runs ahead, says nothing. */
int core_detail_told(core *c) { return c->env(RETRO_ENVIRONMENT_SET_VARIABLE, NULL); }

void core_detail_tell(core *c, int level)
{
    static const char *const word[DETAIL_LEVELS] = { "low", "mid", "high", "ultra", "ultra_plus" };
    const struct retro_variable var = { DETAIL_KEY, word[level] };
    c->chosen.detail = c->running.detail = level;
    if (!c->second) c->env(RETRO_ENVIRONMENT_SET_VARIABLE, (void *)&var);
}

int core_options_changed(core *c)
{
    bool updated = false;
    return c->env(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated;
}

/* what draws 3Dfx, of what was chosen: that, if its context is there or can be had, else the next that can,
   from Vulkan to OpenGL to the CPU; with a context of the other in hand, that one */
static int context_for(core *c, int backend)
{
    if (c->loading && !c->second && !c->gl && !c->vk &&
        !(backend == OS_BACKEND_VULKAN && core_vk_ask(c))) core_gl_ask(c);
    return c->vk ? OS_BACKEND_VULKAN : c->gl ? OS_BACKEND_OPENGL : OS_BACKEND_CPU;
}

void core_options_fit(core *c, core_choice *want)
{
    const char *name = os_content_name(c->game);
    if (c->game == OS_GAME_SCREAMER) want->glide = 0;
    else if (want->glide && !os_3dfx_available()) {
        core_notice(RETRO_LOG_WARN, "%s: 3Dfx is available on macOS only. Using Software.", name);
        want->glide = 0;
    } else if (want->glide && !c->has.high65) {
        core_notice(RETRO_LOG_WARN, "%s: 3Dfx needs the 640x400 65K-color files, which are missing. Using Software.", name);
        want->glide = 0;
    }
    if (want->glide && want->backend != OS_BACKEND_CPU) {
        const int asked = want->backend;
        want->backend = context_for(c, asked);
        if (want->backend != asked && !c->second)
            core_notice(RETRO_LOG_WARN, c->loading ? "%s: 3Dfx %s is not available. Using %s."
                                                   : "%s: close and load the content again to use 3Dfx %s. Using %s.",
                        name, os_gpu_backend_name(asked), os_gpu_backend_name(want->backend));
    }
    if (want->glide) want->high = want->colors65 = 1;
    if (c->game == OS_GAME_SCREAMER) want->colors65 = 0;
    else if (want->colors65 && !c->has.colors65) {
        core_notice(RETRO_LOG_WARN, "%s: 65K-color files missing. Using 256 colors.", name);
        want->colors65 = 0;
    }
    if (want->high && !(want->colors65 ? c->has.high65 : c->has.high)) {
        core_notice(RETRO_LOG_WARN, "%s: 640x400 files missing. Using 320x200.", name);
        want->high = 0;
    }
}
