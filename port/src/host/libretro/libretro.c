/*
 * libretro.c - the Libretro core: the Libretro API over the engines' contract.
 *
 * The three games in software, Screamer 2 and Rally in 3Dfx too: the program's own drawing
 * (common/glide/glide_gpu.h), by OpenGL in the frontend's context (gl.c) or by the CPU.  Every picture is
 * finished here, in memory, and handed over.  A game is loaded from one file,
 * a zip, an image of its disc or its folder's placeholder (content.c), the launcher's choices are Core Options (options.c), two RetroPads
 * and the keyboard play (controls.c, window.c), what the program writes goes to the frontend's
 * Save directory.
 *
 * What the program with a window does in one loop is cut here into the calls a frontend makes:
 *
 *   retro_load_game     the content looked at, the options read, the program's one start
 *                       (directories, the files check, the state saved), then the engine started
 *   retro_run           one picture's worth: the options if one was changed, the keys and
 *                       controllers read, the engine's frame, the picture and that picture's sound
 *                       handed to the frontend
 *   retro_reset         the game ended and loaded again, with the options as they are now: what
 *                       waits for a restart is taken here
 *   retro_unload_game   the engine stopped, and the program ended: nothing of it stays
 *
 * TIME.  The program runs on its fixed clock (host/clock.h), which a call of retro_run moves by
 * exactly one picture's time, CORE_STEP_US -- as a screen that holds each picture for its turn
 * does to the program with a window.  A part that waited on the way to its picture (host_wait)
 * has moved the clock already: what it waited is taken off the picture's time, and what it
 * waited beyond that is owed -- the next calls show the same picture again and do not ask the
 * engine, until the frontend's pictures have caught up with the game's clock.  The sound is
 * asked for one picture's time every call, whether the engine was asked or not.  FRAME RATE is how
 * many calls the frontend is told to make in a second.  In Screamer and Screamer 2, 50 or 60 is
 * nothing of the game's: a call is the same picture's time on the game's clock at both, so the same
 * steps come sooner, and only the sound of a call is as long as the call is in the player's time
 * (882 frames or 735).  In Screamer Rally a call at 60 is a sixtieth of a second on the game's clock
 * too, and at 30 in all three a thirtieth, as on a PC that drew that many.  A state
 * says nothing of the rate, and one made at any is loaded at the others.  A frontend that
 * calls faster (fast forward) gets the same pictures and sound sooner: nothing here asks the
 * computer for the time.
 *
 * WHEN THE GAME ENDS ITSELF (its menu's way out), the frontend is asked to close the content.
 *
 * A CHECK'S SWITCHES.  The core takes nothing from the process's environment.  The switches of a
 * run (the program's own test switches: OS_SEED, OS_HOSTLOG, OS_DRIVE_DEMO ...) reach it from one
 * file of the frontend's System directory, read at each load: openscreamer/check.txt, lines
 * NAME=VALUE (an empty line and one that begins with # say nothing).  A check writes it -- the
 * checks' frontend, tools/state/front.c, from its own environment's switches -- and the log says
 * so; a player has no such file, and the game runs with no switch.  One switch is the core's own:
 *   OS_CORE_START=build/dec/MAP1 1           where to begin, as the program's arguments say it
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "core.h"
#include "os_version.h"
#include "common/detail.h"
#include "common/glide/gpu_backend.h"
#include "common/picture.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "engine/content_profile.h"
#include "engine/releases.h"
#include "engine/state.h"
#include "host/port.h"
#include "host/session.h"
#include "host/settings.h"
#include "host/sound.h"

static core *g_core;
/* A plain static of the adapter's, changed on every picture: the program's restore between
   parts puts it back (core.h).  Counted, to see it happen: core.resets. */
static uint64_t g_plain;

core *core_get(void)
{
    if (!g_core) g_core = (calloc)(1, sizeof *g_core);
    return g_core;
}

void core_log(enum retro_log_level level, const char *format, ...)
{
    core *c = core_get();
    char text[1024];
    va_list ap;
    va_start(ap, format);
    vsnprintf(text, sizeof text, format, ap);
    va_end(ap);
    if (c->logger) c->logger(level, "[OpenScreamer] %s", text);
    else fprintf(stderr, "[OpenScreamer] %s", text);
}

/* the adapter as it was before a game: what the frontend gave stays, all else is nothing */
static void core_empty(core *c)
{
    (free)(c->rgb);
    memset((char *)c + offsetof(core, data), 0, sizeof *c - offsetof(core, data));
}

void core_notice(enum retro_log_level level, const char *format, ...)
{
    core *c = core_get();
    char text[512];
    va_list ap;
    va_start(ap, format);
    vsnprintf(text, sizeof text, format, ap);
    va_end(ap);
    if (c->env && c->messages >= 1) {           /* (the frontend writes it into its log too) */
        struct retro_message_ext message = { text, 4000, 3, level, RETRO_MESSAGE_TARGET_ALL, RETRO_MESSAGE_TYPE_NOTIFICATION, -1 };
        if (c->env(RETRO_ENVIRONMENT_SET_MESSAGE_EXT, &message)) return;
    }
    core_log(level, "%s\n", text);
    if (!c->env) return;
    struct retro_message message = { text, 240 };
    c->env(RETRO_ENVIRONMENT_SET_MESSAGE, &message);
}

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

/* ---- what a frontend asks before anything runs ---- */

unsigned retro_api_version(void) { return RETRO_API_VERSION; }

void retro_get_system_info(struct retro_system_info *info)
{
    memset(info, 0, sizeof *info);
    info->library_name = "OpenScreamer";
    info->library_version = OS_VERSION;
    info->valid_extensions = CORE_CONTENT_EXTENSIONS;   /* content.c */
    info->need_fullpath = true;
    info->block_extract = true;
}

void retro_get_system_av_info(struct retro_system_av_info *info)
{
    core *c = core_get();
    memset(info, 0, sizeof *info);
    if (!c->told_w) { c->told_w = c->running.high ? 640 : 320; c->told_h = c->running.glide ? 480 : c->running.high ? 400 : 200; }   /* the size the game begins with */
    info->geometry.base_width = (unsigned)c->told_w;
    info->geometry.base_height = (unsigned)c->told_h;
    info->geometry.max_width = FB_MAXW;
    info->geometry.max_height = FB_MAXH + 40;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    if (!c->told_rate) c->told_rate = c->running.rate ? c->running.rate : HOST_RATE;
    info->timing.fps = c->told_rate;
    info->timing.sample_rate = HOST_SOUND_RATE;
}

static void RETRO_CALLCONV keyboard(bool down, unsigned keycode, uint32_t character, uint16_t modifiers)
{
    (void)character;
    if (keycode == RETROK_UNKNOWN || keycode >= CORE_KEYS) return;
    core_key(down, (int)keycode, (modifiers & RETROKMOD_META) != 0);
}

void retro_set_environment(retro_environment_t env)
{
    core *c = core_get();
    c->env = env;
    bool no_game = true;
    env(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_game);
    struct retro_log_callback logging;
    if (env(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging)) c->logger = logging.log;
    core_options_declare(env);
    core_link_declare(env);
    core_disc_declare(env);
}

void retro_set_video_refresh(retro_video_refresh_t cb)           { core_get()->video = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb)             { (void)cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { core_get()->audio = cb; }
void retro_set_input_poll(retro_input_poll_t cb)                 { core_get()->poll = cb; }
void retro_set_input_state(retro_input_state_t cb)               { core_get()->input = cb; }

void retro_init(void)   { core_get(); }

void retro_deinit(void)
{
    if (g_core) { core_empty(g_core); core_mark(g_core, 0); core_gl_end(g_core); core_vk_end(g_core); (free)(g_core->check); }
    (free)(g_core);
    g_core = NULL;
}

void retro_set_controller_port_device(unsigned port, unsigned device) { (void)port; (void)device; }

/* ---- a check's switches (host/host.h): the frontend's answer, kept as NAME=VALUE one after another ---- */

static void check_take(core *c)
{
    enum { MOST = 65536 };
    const char *system = NULL;
    char path[1100];
    (free)(c->check);
    c->check = NULL;
    if (!c->env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system) || !system || !*system) return;
    snprintf(path, sizeof path, "%s/openscreamer/check.txt", system);
    FILE *f = (fopen)(path, "rb");
    if (!f) return;
    char *text = (malloc)(MOST + 2);
    const size_t n = text ? fread(text, 1, MOST, f) : 0;
    (fclose)(f);
    if (!text) return;
    size_t kept = 0;
    int lines = 0;
    for (size_t at = 0; at < n; ) {                 /* each line that says something, ended by a zero */
        size_t end = at;
        while (end < n && text[end] != '\n' && text[end] != '\r') end++;
        if (end > at && text[at] != '#') {
            memmove(text + kept, text + at, end - at);
            kept += end - at;
            text[kept++] = 0;
            lines++;
        }
        at = end + 1;
    }
    text[kept] = 0;
    if (lines) { c->check = text; core_log(RETRO_LOG_INFO, "a check's switches: %d from \"%s\"\n", lines, path); }
    else (free)(text);
}

const char *host_switches(void) { return g_core && g_core->check ? g_core->check : "\0"; }

const char *host_switch(const char *name)
{
    const size_t n = strlen(name);
    for (const char *p = host_switches(); *p; p += strlen(p) + 1) if (!strncmp(p, name, n) && p[n] == '=') return p + n + 1;
    return NULL;
}

/* ---- the game ---- */

/* the picture's two turns, where a race asks for them (the launcher's: launcher_picture_options) */
static void picture_turns(const core_choice *as)
{
    if (as->mirror) setenv("OS_MIRROR", "1", 1); else unsetenv("OS_MIRROR");
    if (as->updown) setenv("OS_UPDOWN", "1", 1); else unsetenv("OS_UPDOWN");
}

/* the view a race starts in, asked as it begins (host/settings.h) */
static void view_way(const core_choice *as)
{
    const char number[2] = { (char)('0' + as->view), 0 };
    setenv("OS_DEFAULTVIEW", number, 1);         /* (0 too: without the switch it is the launcher's) */
}

/* Screamer Rally's steering sensitivity, asked as a race or its menus begin (host/settings.h) */
static void steer_way(const core_choice *as)
{
    char both[24];
    snprintf(both, sizeof both, "%d,%d", as->steer[0], as->steer[1]);
    setenv("OS_RALLYSTEER", both, 1);
}

/* Screamer's music, the CD's tracks or the sound card's songs: asked by the next song that begins (the
   launcher's MUSIC line; host/settings.h) */
static void music_way(const core_choice *as)
{
    setenv("OS_MUSICFROM", music_from_word(as->music_from), 1);
    setenv("OS_MUSICCARD", as->music_card == MUSIC_CARD_GRAVIS ? "gravis" : as->music_card == MUSIC_CARD_AWE32 ? "awe32"
                         : as->music_card == MUSIC_CARD_OPL3 ? "opl3" : "opl2", 1);
}

/* the network game's fixes: asked when a player starts one (the launcher's NET FIXES line; host/settings.h) */
static void network_way(const core_choice *as)
{
    setenv("OS_NETFIXES", as->network_fixes ? "1" : "0", 1);
}

/* DETAIL: asked as a race begins and by the games' menus (the launcher's DETAIL line; common/detail.h) */
static void detail_way(core *c, const core_choice *as)
{
    const char word[2] = { (char)('0' + as->detail), 0 };
    setenv("OS_DETAIL", word, 1);
    c->detail_told = (c->detail_told / DETAIL_LEVELS + 1) * DETAIL_LEVELS + as->detail;       /* (another number each time, and for each value) */
}
int host_detail_menu(void) { return g_core && core_detail_told(g_core); }
int host_detail_told(void) { return g_core ? g_core->detail_told : 0; }
int host_detail_chosen(int level)
{
    if (!g_core) return 0;
    core_detail_tell(g_core, level);
    const char word[2] = { (char)('0' + level), 0 };
    setenv("OS_DETAIL", word, 1);
    return 1;
}

/* the damaged car's fix: asked as a race begins (the launcher's CAR FIX line; host/settings.h) */
static void car_way(const core_choice *as)
{
    setenv("OS_CARFIX", as->car_fix ? "1" : "0", 1);
}

/* the races' steps a second: asked by a race at every picture (the launcher's PHYS lines; host/settings.h) */
static void physics_way(const core_choice *as)
{
    char steps[8];
    snprintf(steps, sizeof steps, "%d", as->physics[0]); setenv("OS_S1PHYSICS", steps, 1);
    snprintf(steps, sizeof steps, "%d", as->physics[1]); setenv("OS_S2PHYSICS", steps, 1);
    snprintf(steps, sizeof steps, "%d", as->physics[2]); setenv("OS_RALLYPHYSICS", steps, 1);
}

/* the 3dfx logo: asked as a game starts (the launcher's LOGO line; host/settings.h) */
static void logo_way(const core_choice *as)
{
    setenv("OS_3DFXLOGO", as->logo ? "1" : "0", 1);
}

/* a file of the machine's, as a BIOS is one (host/host.h) */
const char *host_system_dir(void)
{
    const char *system = NULL;
    if (!g_core || !g_core->env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system) || !system || !*system) return "";
    snprintf(g_core->system, sizeof g_core->system, "%s/openscreamer", system);
    return g_core->system;
}

/* the mixer, at once (the launcher's three VOL lines; host/settings.h) */
static void mixer_way(const core_choice *as)
{
    char three[40];
    snprintf(three, sizeof three, "%d,%d,%d", as->mix_cd, as->mix_fx, as->mix_fm);
    setenv("OS_MIXER", three, 1);
    mixer_apply();
}

/* The game of c->content, started from its beginning with the options as the frontend has them. */
static int game_open(core *c)
{
    if (!core_content(c, c->content)) return 0;
    core_options_read(c);
    c->running = c->chosen;
    core_options_fit(c, &c->running);

    static char name[] = "openscreamer", data[] = "-data", home[] = "-home", game[] = "-game", res[] = "-res", colors[] = "-colors", renderer[] = "-renderer", glide[] = "3dfx", backend[] = "-backend", opengl[] = "opengl", vulkan[] = "vulkan", cpu[] = "cpu";
    static char low[] = "low", high[] = "high", few[] = "256", many[] = "65k", version[] = "-version";
    char *argv[] = { name, data, c->data, home, c->home, game, c->number, res, c->running.high ? high : low,
                     colors, c->running.colors65 ? many : few };
    int argc = c->game == OS_GAME_SCREAMER ? 9 : 11;       /* (Screamer has its 256 colours and no word for them) */
    memcpy(c->argv, argv, sizeof argv);
    if (c->running.glide) { c->argv[argc++] = renderer; c->argv[argc++] = glide; c->argv[argc++] = backend; c->argv[argc++] = c->running.backend == OS_BACKEND_CPU ? cpu : c->running.backend == OS_BACKEND_VULKAN ? vulkan : opengl; }
    if (c->version[0]) { c->argv[argc++] = version; c->argv[argc++] = c->version; }        /* (an archive: the version content.c chose) */
    /* OS_CORE_START="build/dec/MAP1 1": where to begin, as the program's own arguments say it
       (engine/engine.h): a check's race.  Without it the game's first screen. */
    const char *start = host_switch("OS_CORE_START");
    if (start) {
        snprintf(c->start, sizeof c->start, "%s", start);
        for (char *word = strtok(c->start, " "); word && argc < CORE_ARGS; word = strtok(NULL, " ")) c->argv[argc++] = word;
    }
    g_plain = 0;
    c->opening = 1;
    const int opened = session_open(argc, c->argv);
    c->opening = 0;
    if (!opened) { core_content_refused(c); return 0; }
    core_content_started(c);
    picture_turns(&c->running);
    view_way(&c->running);
    steer_way(&c->running);
    music_way(&c->running);
    network_way(&c->running);
    detail_way(c, &c->running);
    car_way(&c->running);
    physics_way(&c->running);
    logo_way(&c->running);
    mixer_way(&c->running);
    int known = 0;
    const os_release *const release = os_release_now(&known);
    const os_pressing *const disc = os_pressing_now();
    core_log(RETRO_LOG_INFO, "OpenScreamer %s (%s), Libretro core: %s in \"%s\", %s, %s colors; release %s%s%s%s; its files in \"%s\"\n", OS_VERSION, OS_COMMIT,
             os_content_name(c->game), c->data, c->running.glide ? c->running.backend == OS_BACKEND_CPU ? "3Dfx by the CPU, 640x480" : c->running.backend == OS_BACKEND_VULKAN ? "3Dfx by Vulkan, 640x480" : "3Dfx by OpenGL, 640x480" : c->running.high ? "640x400" : "320x200", c->running.colors65 ? "65K" : "256",
             known ? release->name : "not known", known ? "" : release ? " (the log has the row to add)" : "",
             disc ? ", disc " : "", disc ? disc->discs : "", os_release_dir());
    /* files no row of the table knows (engine/releases.h): said, with the release whose rules the game goes by */
    if (!known && release) core_notice(RETRO_LOG_WARN, "Unknown version of %s: played as %s.",
                                       os_content_name(c->game), release->name);
    else if (!known) core_notice(RETRO_LOG_WARN, "Unknown version of %s.", os_content_name(c->game));
    c->on = session_start();
    if (!c->on) {
        session_close();
        core_notice(RETRO_LOG_ERROR, "%s could not be started. See the log.", os_content_name(c->game));
    }
    return c->on;
}

static void stats(core *c);

/* the game ended wherever it stands; the adapter as before a game, but for what the frontend
   was told of the picture's size */
static void game_close(core *c)
{
    const int w = c->told_w, h = c->told_h, rate = c->told_rate;
    session_close();
    core_rumble_off();
    link_close();
    stats(c);
    core_empty(c);
    c->told_w = w; c->told_h = h; c->told_rate = rate;
}

/* AN OPTION WAS CHANGED WHILE A GAME RUNS.  The picture's turns are taken by the next race.  The
   resolution and the colours are a start's, as in the program, whose launcher asks for them before
   a game: they wait for a restart (retro_reset).  The games read the size at every part they begin,
   and Screamer and Screamer Rally were seen to take another at their next screen; Screamer 2's own
   menu keeps its whole memory, made for one size, over a race, and comes back broken to another. */
static void options_live(core *c)
{
    core_options_read(c);
    core_choice now = c->chosen;
    now.high = c->running.high;                 /* the four of a start: as the game runs */
    now.glide = c->running.glide;
    now.backend = c->running.backend;
    now.colors65 = c->running.colors65;
    core_options_fit(c, &now);
    if (now.mirror != c->running.mirror || now.updown != c->running.updown) picture_turns(&now);
    if (now.view != c->running.view) view_way(&now);
    if (memcmp(now.steer, c->running.steer, sizeof now.steer)) steer_way(&now);
    if (now.music_from != c->running.music_from || now.music_card != c->running.music_card) {
        music_way(&now);
        if (c->game == OS_GAME_SCREAMER)
            core_log(RETRO_LOG_INFO, "Screamer: Music is now %s: the song that plays goes on, the next one that begins is the choice's\n",
                     now.music_from == MUSIC_FROM_FM ? "FM" : now.music_from == MUSIC_FROM_CD ? "CD" : "Auto");
        session_music_tell();
    }
    if (now.network_fixes != c->running.network_fixes) network_way(&now);
    if (now.detail != c->running.detail) detail_way(c, &now);
    if (now.car_fix != c->running.car_fix) car_way(&now);
    if (memcmp(now.physics, c->running.physics, sizeof now.physics)) physics_way(&now);
    if (now.mix_cd != c->running.mix_cd || now.mix_fx != c->running.mix_fx || now.mix_fm != c->running.mix_fm) mixer_way(&now);
    c->running = now;
}

/* EVERY LOAD IS A START, AND EVERY UNLOAD AN END (host/session.h): what one game left in the
   process is nothing to the next, and a game loaded twice begins twice the same way. */
bool retro_load_game(const struct retro_game_info *info)
{
    core *c = core_get();
    core_mark(c, 0);
    c->second = core_first();
    if (c->second == CORE_FIRST_CONTEXT) {            /* run-ahead's second instance (gl.c) */
        core_log(RETRO_LOG_INFO, "a second copy of the core is not loaded beside one that draws 3Dfx in the frontend's context\n");
        return false;
    }
    core_empty(c);
    check_take(c);
    c->told_w = c->told_h = c->told_rate = 0;
    c->env(RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION, &c->messages);
    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!c->env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        core_notice(RETRO_LOG_ERROR, "The frontend does not support 32-bit color.");
        return false;
    }
    struct retro_keyboard_callback keys = { keyboard };
    c->env(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK, &keys);
    struct retro_rumble_interface motors;
    c->rumble = c->env(RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE, &motors) ? motors.set_rumble_state : NULL;
    if (info && info->path) snprintf(c->content, sizeof c->content, "%s", info->path);
    core_gl_end(c);
    core_vk_end(c);
    c->loading = 1;
    const int opened = game_open(c);
    c->loading = 0;
    if (!opened) return false;
    core_disc_begin(c, 0);
    core_pads_tell(c);
    if (!c->second) core_mark(c, 1);
    return true;
}

bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t count)
{
    (void)type; (void)info; (void)count;
    return false;
}

/* once, before the program's first part (host/host.h): the clock every picture moves on, the seed
   of what the games draw by lot, and the log of a check */
void host_begin(void)
{
    const char *seed = getenv("OS_SEED");
    host_clock_fixed(CORE_STEP_US, seed ? (uint32_t)strtoul(seed, NULL, 10) : (uint32_t)time(NULL));
    host_log_open(getenv("OS_HOSTLOG"));
}

static void stats(core *c)
{
    if (!c->frame_calls) return;
    core_log(RETRO_LOG_INFO, "pictures asked %llu of %llu calls (%llu shown again); a frame of the engine: mean %.2f ms, longest %.1f ms; "
             "over 4 ms %llu, over 8 ms %llu, over 20 ms %llu, over 40 ms %llu; plain statics put back %llu times\n",
             (unsigned long long)c->frames_asked, (unsigned long long)c->runs, (unsigned long long)c->frames_skipped,
             (double)c->frame_ns_sum / (double)c->frame_calls / 1e6, (double)c->frame_ns_max / 1e6,
             (unsigned long long)c->slow[0], (unsigned long long)c->slow[1], (unsigned long long)c->slow[2], (unsigned long long)c->slow[3],
             (unsigned long long)c->resets);
}

void retro_unload_game(void)
{
    game_close(core_get());
    core_mark(core_get(), 0);
    core_gl_end(core_get());
    core_vk_end(core_get());
}

/* THE FRONTEND'S RESTART: the game ended and loaded again, as it was loaded the first time but
   with the Core Options as they are now. */
void retro_reset(void)
{
    core *c = core_get();
    char content[sizeof c->content];
    memcpy(content, c->content, sizeof content);
    game_close(c);
    memcpy(c->content, content, sizeof content);
    if (!game_open(c)) { c->env(RETRO_ENVIRONMENT_SHUTDOWN, NULL); return; }
    core_disc_begin(c, 1);
}

/* the frontend told of another number of pictures a second, when Frame Rate was changed or a restart took it */
static void rate_tell(core *c)
{
    if (c->running.rate == c->told_rate) c->rate_refused = 0;
    else if (c->told_rate && c->running.rate != c->rate_refused) {
        const int before = c->told_rate;
        struct retro_system_av_info info;
        c->told_rate = c->running.rate;
        retro_get_system_av_info(&info);
        if (!c->env(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &info)) {
            c->told_rate = before;              /* (it goes on asking as before, and is given what it asks for) */
            c->rate_refused = c->running.rate;
            core_notice(RETRO_LOG_WARN, "Load the content again to apply Frame Rate.");
        }
    }
    host_frame_rate(c->told_rate ? c->told_rate : HOST_RATE);      /* (what the FPS counter counts by) */
}

/* The picture's time on the game's clock (host/clock.h): the rate's own.  A thirtieth and a sixtieth are no
   whole number of microseconds: the third of a millisecond the clock stands at says which comes
   next, so that it follows from the state alone, wherever the frontend goes on from. */
static int64_t picture_us(const core *c)
{
    const int rate = c->told_rate ? c->told_rate : HOST_RATE;
    if (rate == HOST_RATE) return CORE_STEP_US;
    const int rest = (int)(host_fine() % 1000), third = (rest * 3 + 2) / 1000 + (rate == HOST_RATE_SLOW ? 1 : 2);
    return 1000000 / rate / 1000 * 1000 + third * 1000 / 3 - rest;
}

/* one picture's worth of the game, and how long it took */
static void engine_frame(core *c, uint32_t step_us)
{
    const uint64_t t0 = now_ns();
    c->on = session_frame(step_us);
    const uint64_t took = now_ns() - t0;
    c->frame_ns_sum += took; c->frame_calls++;
    if (took > c->frame_ns_max) c->frame_ns_max = took;
    static const uint64_t over[4] = { 4000000, 8000000, 20000000, 40000000 };
    for (int i = 0; i < 4; i++) if (took > over[i]) c->slow[i]++;
    if (c->on) return;
    core_log(RETRO_LOG_INFO, "the game is over (%d)\n", session_code());
    c->env(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
}

void retro_run(void)
{
    core *c = core_get();
    static int16_t frames[2 * 2048];

    if (g_plain != c->runs) c->resets++;        /* (it was put back with the program's data) */
    c->runs++;
    g_plain = c->runs;

    if (c->on && core_options_changed(c)) options_live(c);
    if (c->on) rate_tell(c);
    /* (the context came and is of no use; another can be asked for only at a load) */
    if ((core_gl_failed(c) || core_vk_failed(c)) && c->running.glide && c->running.backend != OS_BACKEND_CPU) {
        core_notice(RETRO_LOG_WARN, "%s: 3Dfx %s is not available. Using CPU.", os_content_name(c->game), os_gpu_backend_name(c->running.backend));
        c->running.backend = OS_BACKEND_CPU;
        os_select_backend(OS_BACKEND_CPU);      /* (no card is open: the next picture opens one) */
    }
    c->poll();
    core_pads();

    const int64_t step_us = picture_us(c);
    core_link_picture(c, (uint64_t)(1000000 / (c->told_rate ? c->told_rate : HOST_RATE)));
    if (c->on && c->ahead_us >= step_us) {       /* the game's clock is a picture ahead: the same picture again */
        c->ahead_us -= step_us;
        c->frames_skipped++;
    } else if (c->on) {
        const uint64_t from = host_fine();
        c->frames_asked++;
        engine_frame(c, (uint32_t)step_us);
        const int64_t passed = c->ahead_us + (int64_t)(host_fine() - from);   /* what the parts waited */
        if (passed < step_us) { host_clock_on((uint64_t)(step_us - passed)); c->ahead_us = 0; }
        else c->ahead_us = passed - step_us;
    }

    /* this picture's sound: 44100 frames a second, a whole number of them a picture at every rate */
    const int n = HOST_SOUND_RATE / (c->told_rate ? c->told_rate : HOST_RATE);
    session_sound(frames, n);
    host_log_sound(frames, n);
    c->audio(frames, (size_t)n);

    if (c->put && (c->width != c->told_w || c->height != c->told_h)) {
        struct retro_game_geometry geometry = { (unsigned)c->width, (unsigned)c->height, FB_MAXW, FB_MAXH + 40, 4.0f / 3.0f };
        c->env(RETRO_ENVIRONMENT_SET_GEOMETRY, &geometry);
        c->told_w = c->width; c->told_h = c->height;
    }
    if (c->gl || c->vk) {                        /* the frontend's context: what was put, or the last one again */
        const int shown = c->gl ? core_gl_show(c) : core_vk_show(c);
        c->video(shown ? RETRO_HW_FRAME_BUFFER_VALID : NULL, (unsigned)c->told_w, (unsigned)c->told_h, 0);
    } else if (c->put) c->video(c->rgb, (unsigned)c->width, (unsigned)c->height, (size_t)c->width * sizeof(uint32_t));
    else c->video(NULL, (unsigned)(c->told_w ? c->told_w : 320), (unsigned)(c->told_h ? c->told_h : 200), 0);
    c->put = 0;
    core_rumble();
}

/*
 * SAVE STATES (engine/state.h): the game in hand as it stands, one size for all its states --
 * what rewind and running ahead need.  A state that is refused leaves the game as it is and is
 * told with a notice.  While a game has the line to other players there is none (link.c).
 */

/* the adapter's own piece of a state: what it counts from call to call and the game's going on
   depends on, the events the game has not asked for yet, and the keys and buttons as the game
   knows them. */
void host_state_list(os_state *io)
{
    core *c = core_get();
    os_state_var(io, c->runs);
    os_state_var(io, c->ahead_us);
    os_state_var(io, c->queue);
    os_state_var(io, c->first);
    os_state_var(io, c->count);
    os_state_var(io, c->held);                  /* (what the game knows as held: what the frontend holds */
    os_state_var(io, c->f5_game);               /*  differently now comes as a key up or down at the next call) */
    os_state_var(io, c->pads);
    os_state_var(io, c->button);
    os_state_var(io, c->quiet);
    os_state_var(io, c->axis);
    os_state_var(io, c->shake);
    os_state_var(io, c->shaken);
    if (os_state_reading(io)) g_plain = c->runs;
}

size_t retro_serialize_size(void)
{
    return core_get()->on ? session_save_size() : 0;
}

bool retro_serialize(void *data, size_t size)
{
    core *c = core_get();
    const size_t need = c->on && !link_here() ? session_save_size() : 0;
    if (!need || size < need) return false;
    if (!session_save(data, need)) return false;
    if (size > need) memset((char *)data + need, 0, size - need);
    return true;
}

bool retro_unserialize(const void *data, size_t size)
{
    core *c = core_get();
    if (!c->on || link_here()) return false;
    if (session_load(data, size)) return true;
    if (os_state_refused()[0]) core_notice(RETRO_LOG_WARN, "%s", os_state_refused());
    return false;
}
void   retro_cheat_reset(void)                            { }
void   retro_cheat_set(unsigned index, bool enabled, const char *code) { (void)index; (void)enabled; (void)code; }
unsigned retro_get_region(void)                           { return RETRO_REGION_NTSC; }
void  *retro_get_memory_data(unsigned id)                 { (void)id; return NULL; }
size_t retro_get_memory_size(unsigned id)                 { (void)id; return 0; }
