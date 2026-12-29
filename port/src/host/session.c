/* session.c - the host's loop, the same for every host: see session.h */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/raster.h"
#include "common/sound.h"
#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/port.h"
#include "host/session.h"
#include "host/music_disc.h"
#include "host/settings.h"
#include "host/sound.h"
#include "launcher/launcher_engine.h"
#include "screamer/s1_engine.h"
#include "screamer2/s2_engine.h"
#include "screamerrally/sr_engine.h"

/* The games as a host knows them: by a table of entries each (engine/engine.h), and the
   launcher, whose pages choose among them, by one more. */
static const os_engine *engine_of(int game)
{
    return game == OS_GAME_RALLY ? &sr_engine : game == OS_GAME_SCREAMER2 ? &s2_engine
         : game == OS_GAME_SCREAMER ? &s1_engine : &launcher_engine;
}

/*
 * What is in hand must outlive the putting back of the program's data between a game's parts
 * (host/port.h), so it is kept outside that data: the pointer is set before the state is saved
 * and stays, what it points at is memory that is kept (os_keep_calloc).
 */
typedef struct {
    const os_engine *engine;
    os_instance     *game;              /* NULL: none is started */
    int              code;
    int              every, times, shown;       /* OS_RESTART */
    int              frames;                    /* calls of session_frame so far */
    uint64_t         ms;                        /* the clock at the picture before, where the caller tells no time */
    int              music_told;                /* session_music_tell, in this start of the game: 1 + the choice it was told for; -1, due */
    const char      *image;                     /* OS_IMAGE */
    const char      *changes;                   /* OS_IMAGE_CHANGES */
} session;
static session *g_session;
static int g_code;                      /* the session's, once it is closed */

void session_sound(int16_t *frames, int count)
{
    session *s = g_session;
    if (s && s->game) s->engine->sound(s->game, frames, count);
    else memset(frames, 0, (size_t)count * 2 * sizeof *frames);
}

/* what session_open took, given back; the program's state is as it was saved, or was not saved yet */
static void session_let_go(void)
{
    host_end();
    host_log_close();
    host_clock_let_go();
    host_sound_from(NULL);
    os_end();                                   /* (the session's own memory with it) */
    g_session = NULL;
}

/* the three games' lists of files, where host/port.c looks for them */
static void contents_tell(void)
{
    for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) os_content_tell(g, engine_of(g)->content);
}

void session_contents(void) { contents_tell(); }

int session_look(const char *dir, int whole, struct os_found *found) { return session_look_at(dir, NULL, whole, found); }

int session_look_at(const char *dir, const char *version, int whole, struct os_found *found)
{
    contents_tell();
    return os_look_at(dir, version, whole, found);
}

int session_open(int argc, char **argv)
{
    contents_tell();
    const int began = os_init(argc, argv);
    g_code = began == OS_INIT_FAILED;
    if (began != OS_INIT_READY) return 0;
    host_clock_open();
    host_begin();
    g_session = os_keep_calloc(1, sizeof *g_session);
    host_sound_from(session_sound);
    if (!g_session || !os_state_save()) { session_let_go(); g_code = 1; return 0; }
    g_session->image = host_switch("OS_IMAGE");
    g_session->changes = host_switch("OS_IMAGE_CHANGES");
    if (getenv("OS_RESTART")) sscanf(getenv("OS_RESTART"), "%d,%d", &g_session->every, &g_session->times);
    return 1;
}

void session_music_tell(void)
{
    session *s = g_session;
    if (!s || !s->game || s->engine == &launcher_engine) return;
    /* (the one game with songs for a sound card; to the others the choice is nothing) */
    const int from = s->engine->game == OS_GAME_SCREAMER ? music_from() : MUSIC_FROM_CD;
    if (os_drive_doing() != OS_DRIVE_READY || s->music_told == 1 + from || from == MUSIC_FROM_FM || cd_audio_tracks(NULL, NULL)) return;
    s->music_told = 1 + from;
    host_notice(from == MUSIC_FROM_AUTO ? "CD music not found: FM music plays instead."
                      : "CD music not found: the game plays without music.");
}

static int start(int game)
{
    session *s = g_session;
    const os_start how = { os_argc(), os_argv() };
    s->engine = engine_of(game);
    s->game = s->engine->start(&how);
    s->music_told = -1;
    if (s->game) return 1;
    char text[100];
    snprintf(text, sizeof text, "openscreamer: %s could not be started\n", s->engine->name);
    host_error(text, NULL);
    s->code = 1;
    return 0;
}

int session_start(void)
{
    g_session->code = 0;
    return start(os_flow_due());
}

int session_again(void)
{
    session *s = g_session;
    if (!s->game) return 0;
    s->engine->stop(s->game);
    s->game = NULL;
    return start(s->engine->game);
}

int session_frame(uint32_t elapsed_us)
{
    session *s = g_session;
    if (!s->game) return 0;
    const os_frame_in in = { elapsed_us, 1 };        /* (the time is still asked by the loops themselves: engine.h) */
    os_frame_out out;
    s->engine->frame(s->game, &in, &out);
    if (s->music_told < 0) { s->music_told = 0; session_music_tell(); }     /* (the first picture's worth has read the settings file) */
    if (!elapsed_us) {
        const uint64_t now = host_ms();
        elapsed_us = s->ms && now - s->ms < 1000 ? (uint32_t)(now - s->ms) * 1000 : 0;
        s->ms = now;
    }
    os_drive_time(elapsed_us);
    if (snd_cd_changed() && s->engine->disc) s->engine->disc(s->game);
    if (out.picture) host_show();
    s->frames++;
    if (s->changes) os_image_changes();                 /* OS_IMAGE_CHANGES=<file>: a check */
    for (const char *at = s->image; at && *at; ) {     /* OS_IMAGE="<frame>:<file>,...": a check (os_image_dump) */
        char file[600] = "";
        int frame = -1, n = 0;
        if (sscanf(at, "%d:%599[^,]%n", &frame, file, &n) < 2) break;
        if (frame == s->frames) os_image_dump(file);
        at += n; at += *at == ',';
    }
    if (out.next == OS_FRAME_ON) {
        if (s->times <= 0 || s->every <= 0 || ++s->shown < s->every) return 1;
        s->times--; s->shown = 0;
        out.next = OS_FRAME_GAME; out.game = s->engine->game;       /* the same one again */
    }
    s->engine->stop(s->game);
    s->game = NULL;
    s->code = out.code;
    return out.next == OS_FRAME_GAME && start(out.game);
}

/* THE STATE of the game in hand (engine/state.h).  Only on the fixed clock: the computer's time
   is nobody's to keep. */
size_t session_save_size(void)
{
    session *s = g_session;
    return s && s->game && s->engine->save_size && host_clock_is_fixed() ? s->engine->save_size(s->game) : 0;
}

int session_save(void *block, size_t size)
{
    session *s = g_session;
    return s && s->game && s->engine->save && host_clock_is_fixed() && s->engine->save(s->game, block, size);
}

int session_load(const void *block, size_t size)
{
    session *s = g_session;
    if (!s || !s->game || !s->engine->load || !host_clock_is_fixed() || !s->engine->load(s->game, block, size)) return 0;
    if (host_switch("OS_STATE_FILL")) os_image_fill(host_switch("OS_STATE_FILL"));       /* a check (tools/state_check.py) */
    return 1;
}

int session_code(void) { return g_session ? g_session->code : g_code; }

void session_close(void)
{
    session *s = g_session;
    if (!s) return;
    if (s->changes) os_image_changes_write(s->changes);
    if (s->game) s->engine->stop(s->game);
    s->game = NULL;
    raster_end();
    const int code = s->code;
    host_window_close();                        /* (what the host remembers of it is put back below) */
    os_state_restore();
    session_let_go();
    g_code = code;
}
