/*
 * libretro.c - the Libretro core: the Libretro API over the engines' contract.
 *
 * STAGE C0 (ROADMAP.md): a trial.  Screamer alone, drawn in software, started without content
 * from a folder of the frontend's System directory; the default keys and controller layout; no
 * Core Options, no save states, no rumble.  What it is for is to show what the contract and the
 * host layer still lack for a core (docs/assessment/LIBRETRO_READINESS.md).
 *
 * What main.c does in one loop is cut here into the calls a frontend makes:
 *
 *   retro_load_game     the program's one start (directories, the files check, the state saved),
 *                       then the engine started
 *   retro_run           one picture's worth: the keys and controllers read, the engine's frame,
 *                       the picture and that picture's sound handed to the frontend
 *   retro_unload_game   the engine stopped
 *
 * TIME.  The program runs on its fixed clock (host/clock.h), which a call of retro_run moves by
 * exactly one picture's time, CORE_STEP_US -- as a screen that holds each picture for its turn
 * does to the program with a window.  A part that waited on the way to its picture (host_wait)
 * has moved the clock already: what it waited is taken off the picture's time, and what it
 * waited beyond that is owed -- the next calls show the same picture again and do not ask the
 * engine, until the frontend's pictures have caught up with the game's clock.  The sound is
 * asked for one picture's time every call, whether the engine was asked or not.
 *
 * A CHECK'S SWITCHES, read from the environment at the program's start, beside the program's own
 * (OS_SEED, OS_HOSTLOG, OS_RESTART ...):
 *   OS_CORE_GAME=2|3                         Screamer 2 or Screamer Rally in Screamer's place
 *   OS_CORE_START="build/dec/MAP1 1"         where to begin, as the program's arguments say it
 *   OS_CORE_KEYS="100:enter,300:up:40,..."   keys by the call of retro_run they go down at, and
 *                                            for how many calls (2): a frontend nobody sits at
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "core.h"
#include "os_version.h"
#include "engine/content_profile.h"
#include "engine/flow.h"
#include "common/picture.h"
#include "common/raster.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/port.h"
#include "host/sound.h"
#include "launcher/launcher_engine.h"
#include "screamer/s1_engine.h"
#include "screamer2/s2_engine.h"
#include "screamerrally/sr_engine.h"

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

static const os_engine *engine_of(int game)
{
    return game == OS_GAME_RALLY ? &sr_engine : game == OS_GAME_SCREAMER2 ? &s2_engine
         : game == OS_GAME_SCREAMER ? &s1_engine : &launcher_engine;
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
    info->valid_extensions = "";
    info->need_fullpath = true;
    info->block_extract = true;
}

void retro_get_system_av_info(struct retro_system_av_info *info)
{
    core *c = core_get();
    memset(info, 0, sizeof *info);
    if (!c->told_w) { c->told_w = 320; c->told_h = 200; }      /* the size the games begin with */
    info->geometry.base_width = (unsigned)c->told_w;
    info->geometry.base_height = (unsigned)c->told_h;
    info->geometry.max_width = FB_MAXW;
    info->geometry.max_height = FB_MAXH + 40;
    info->geometry.aspect_ratio = 4.0f / 3.0f;
    info->timing.fps = 1000000.0 / CORE_STEP_US;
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
}

void retro_set_video_refresh(retro_video_refresh_t cb)           { core_get()->video = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb)             { (void)cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { core_get()->audio = cb; }
void retro_set_input_poll(retro_input_poll_t cb)                 { core_get()->poll = cb; }
void retro_set_input_state(retro_input_state_t cb)               { core_get()->input = cb; }

void retro_init(void)   { core_get(); }

void retro_deinit(void)
{
    core *c = core_get();
    (free)(c->rgb);
    c->rgb = NULL;
}

void retro_set_controller_port_device(unsigned port, unsigned device) { (void)port; (void)device; }

/* ---- the game ---- */

static int is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void sound_in_hand(int16_t *frames, int count)
{
    core *c = core_get();
    if (c->game) c->engine->sound(c->game, frames, count);
    else memset(frames, 0, (size_t)count * 4);
}

static int engine_start(core *c, const os_engine *engine)
{
    os_start how = { os_argc(), os_argv() };
    c->engine = engine;
    c->game = engine->start(&how);
    if (!c->game) core_log(RETRO_LOG_ERROR, "%s could not be started\n", engine->name);
    return c->game != NULL;
}

/* OS_CORE_KEYS: the names are the keys a menu and a race are led with */
static int script_key(const char *name)
{
    static const struct { const char *name; int key; } named[] = {
        { "enter", OS_KEY_RETURN }, { "esc", OS_KEY_ESCAPE }, { "up", OS_KEY_UP }, { "down", OS_KEY_DOWN },
        { "left", OS_KEY_LEFT }, { "right", OS_KEY_RIGHT }, { "space", OS_KEY_SPACE }, { "back", OS_KEY_BACKSPACE },
    };
    for (size_t i = 0; i < sizeof named / sizeof *named; i++) if (!strcmp(name, named[i].name)) return named[i].key;
    return name[0] && !name[1] ? (unsigned char)name[0] : 0;        /* a letter or a digit is its own code */
}

static void script_read(core *c, const char *text)
{
    for (const char *p = text; p && *p && c->scripted < CORE_SCRIPT; p = strchr(p, ','), p = p ? p + 1 : NULL) {
        char name[16] = "";
        int at = 0, hold = 2;
        if (sscanf(p, "%d:%15[^:,]:%d", &at, name, &hold) < 2 || !script_key(name)) continue;
        c->script[c->scripted].at = at; c->script[c->scripted].key = script_key(name); c->script[c->scripted].hold = hold;
        c->scripted++;
    }
}

static void script_play(core *c)
{
    for (int i = 0; i < c->scripted; i++) {
        if ((uint64_t)c->script[i].at == c->runs) core_key(1, c->script[i].key, 0);
        if ((uint64_t)(c->script[i].at + c->script[i].hold) == c->runs) core_key(0, c->script[i].key, 0);
    }
}

bool retro_load_game(const struct retro_game_info *info)
{
    core *c = core_get();
    (void)info;
    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!c->env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        core_log(RETRO_LOG_ERROR, "the frontend has no 32-bit picture\n");
        return false;
    }
    struct retro_keyboard_callback keys = { keyboard };
    c->env(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK, &keys);

    /* STAGE C0'S PLACES (the maintainer decides them before C1): a game's folder is
       `openscreamer/screamer` (`screamer2`, `screamerrally`) in the frontend's System directory,
       what the program writes goes to `openscreamer` in its Save directory.  The game is Screamer;
       the other two by a check's switch, until the maintainer has said how a game is chosen. */
    const char *system = NULL, *save = NULL;
    c->env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system);
    c->env(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &save);
    if (!c->started) {
        if (!system || !save) { core_log(RETRO_LOG_ERROR, "the frontend names no System or Save directory\n"); return false; }
        static const char *const folder[] = { "screamer", "screamer2", "screamerrally" };
        const char *which = (getenv)("OS_CORE_GAME");
        const int number = which && (which[0] == '2' || which[0] == '3') ? which[0] - '0' : OS_GAME_SCREAMER;
        c->number[0] = (char)('0' + number);
        snprintf(c->data, sizeof c->data, "%s/openscreamer/%s", system, folder[number - 1]);
        snprintf(c->home, sizeof c->home, "%s/openscreamer", save);
        if (!is_dir(c->data)) {             /* (os_init would end the process: host/port.c) */
            core_log(RETRO_LOG_ERROR, "no game at \"%s\": the game's own folder belongs there\n", c->data);
            return false;
        }
        static char name[] = "openscreamer", data[] = "-data", home[] = "-home", game[] = "-game";
        char *argv[] = { name, data, c->data, home, c->home, game, c->number };
        int argc = 7;
        memcpy(c->argv, argv, sizeof argv);
        /* OS_CORE_START="build/dec/MAP1 1": where to begin, as the program's own arguments say it
           (engine/engine.h): a check's race.  Without it the game's first screen. */
        const char *start = (getenv)("OS_CORE_START");
        if (start) {
            snprintf(c->start, sizeof c->start, "%s", start);
            for (char *word = strtok(c->start, " "); word && argc < CORE_ARGS; word = strtok(NULL, " ")) c->argv[argc++] = word;
        }
        script_read(c, (getenv)("OS_CORE_KEYS"));
        for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) os_content_tell(g, engine_of(g)->content);
        os_init(argc, c->argv);
        const char *seed = getenv("OS_SEED");
        c->seed = seed ? (uint32_t)strtoul(seed, NULL, 10) : (uint32_t)time(NULL);
        host_clock_fixed(CORE_STEP_US, c->seed);
        host_log_open(getenv("OS_HOSTLOG"));
        host_sound_from(sound_in_hand);
        os_state_save();
        c->started = 1;
        if (getenv("OS_RESTART")) sscanf(getenv("OS_RESTART"), "%d,%d", &c->restart_every, &c->restart_times);
        core_log(RETRO_LOG_INFO, "OpenScreamer %s, Libretro core at stage C0 (a trial); data \"%s\", home \"%s\"\n", OS_VERSION, c->data, c->home);
    }
    /* every game from the same beginning: the clock, the sound's count, the measures */
    host_clock_again();
    c->over = 0; c->put = 0; c->ahead_us = 0; c->first = c->count = 0;
    c->runs = c->sound_done = c->frames_asked = c->frames_skipped = 0;
    c->frame_ns_sum = c->frame_ns_max = c->frame_calls = c->resets = 0;
    memset(c->slow, 0, sizeof c->slow);
    memset(c->held, 0, sizeof c->held);
    g_plain = 0;
    return engine_start(c, engine_of(os_flow_due())) != 0;
}

bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t count)
{
    (void)type; (void)info; (void)count;
    return false;
}

static void stats(core *c)
{
    if (!c->frame_calls) return;
    core_log(RETRO_LOG_INFO, "pictures asked %llu of %llu calls (%llu shown again); a frame of the engine: mean %.2f ms, longest %.1f ms; "
             "over 4 ms %llu, over 8 ms %llu, over 16.7 ms %llu, over 33 ms %llu; plain statics put back %llu times\n",
             (unsigned long long)c->frames_asked, (unsigned long long)c->runs, (unsigned long long)c->frames_skipped,
             (double)c->frame_ns_sum / (double)c->frame_calls / 1e6, (double)c->frame_ns_max / 1e6,
             (unsigned long long)c->slow[0], (unsigned long long)c->slow[1], (unsigned long long)c->slow[2], (unsigned long long)c->slow[3],
             (unsigned long long)c->resets);
}

void retro_unload_game(void)
{
    core *c = core_get();
    if (c->game) c->engine->stop(c->game);
    c->game = NULL;
    raster_end();
    stats(c);
}

void retro_reset(void)
{
    core *c = core_get();
    if (!c->game) return;
    c->engine->stop(c->game);
    engine_start(c, c->engine);
}

/* one frame of the engine, and what follows from how it says it goes on */
static void engine_frame(core *c)
{
    const os_frame_in in = { CORE_STEP_US, 1 };
    os_frame_out out;
    const uint64_t t0 = now_ns();
    c->engine->frame(c->game, &in, &out);
    const uint64_t took = now_ns() - t0;
    c->frame_ns_sum += took; c->frame_calls++;
    if (took > c->frame_ns_max) c->frame_ns_max = took;
    static const uint64_t over[4] = { 4000000, 8000000, 16667000, 33333000 };
    for (int i = 0; i < 4; i++) if (took > over[i]) c->slow[i]++;
    if (out.picture) host_show();
    if (out.next == OS_FRAME_ON) {
        if (c->restart_times <= 0 || c->restart_every <= 0 || ++c->restart_shown < c->restart_every) return;
        c->restart_times--; c->restart_shown = 0;
        out.next = OS_FRAME_GAME; out.game = c->engine->game;
    }
    c->engine->stop(c->game);
    c->game = NULL;
    if (out.next == OS_FRAME_END) {
        c->over = 1;
        core_log(RETRO_LOG_INFO, "the game is over (%d)\n", out.code);
        c->env(RETRO_ENVIRONMENT_SHUTDOWN, NULL);
        return;
    }
    if (!engine_start(c, engine_of(out.game))) { c->over = 1; c->env(RETRO_ENVIRONMENT_SHUTDOWN, NULL); }
}

void retro_run(void)
{
    core *c = core_get();
    static int16_t frames[2 * 2048];

    if (g_plain != c->runs) c->resets++;        /* (it was put back with the program's data) */
    c->runs++;
    g_plain = c->runs;

    c->poll();
    core_pads();
    script_play(c);

    if (c->game && c->ahead_us >= CORE_STEP_US) {       /* the game's clock is a picture ahead: the same picture again */
        c->ahead_us -= CORE_STEP_US;
        c->frames_skipped++;
    } else if (c->game) {
        const uint64_t from = host_fine();
        c->frames_asked++;
        engine_frame(c);
        const int64_t passed = c->ahead_us + (int64_t)(host_fine() - from);   /* what the parts waited */
        if (passed < CORE_STEP_US) { host_clock_on((uint64_t)(CORE_STEP_US - passed)); c->ahead_us = 0; }
        else c->ahead_us = passed - CORE_STEP_US;
    }

    /* this picture's sound: 44100 a second counted from the calls, none lost and none made twice */
    const uint64_t due = (c->runs * CORE_STEP_US) * HOST_SOUND_RATE / 1000000;
    int n = (int)(due - c->sound_done);
    if (n > 2048) n = 2048;
    sound_in_hand(frames, n);
    host_log_sound(frames, n);
    c->sound_done += (uint64_t)n;
    c->audio(frames, (size_t)n);

    if (c->put && (c->width != c->told_w || c->height != c->told_h)) {
        struct retro_game_geometry geometry = { (unsigned)c->width, (unsigned)c->height, FB_MAXW, FB_MAXH + 40, 4.0f / 3.0f };
        c->env(RETRO_ENVIRONMENT_SET_GEOMETRY, &geometry);
        c->told_w = c->width; c->told_h = c->height;
    }
    if (c->put) c->video(c->rgb, (unsigned)c->width, (unsigned)c->height, (size_t)c->width * sizeof(uint32_t));
    else c->video(NULL, (unsigned)(c->told_w ? c->told_w : 320), (unsigned)(c->told_h ? c->told_h : 200), 0);
    c->put = 0;
}

/* ---- not at stage C0 ---- */

size_t retro_serialize_size(void)                         { return 0; }
bool   retro_serialize(void *data, size_t size)           { (void)data; (void)size; return false; }
bool   retro_unserialize(const void *data, size_t size)   { (void)data; (void)size; return false; }
void   retro_cheat_reset(void)                            { }
void   retro_cheat_set(unsigned index, bool enabled, const char *code) { (void)index; (void)enabled; (void)code; }
unsigned retro_get_region(void)                           { return RETRO_REGION_NTSC; }
void  *retro_get_memory_data(unsigned id)                 { (void)id; return NULL; }
size_t retro_get_memory_size(unsigned id)                 { (void)id; return 0; }
