/*
 * window.c - the picture and the events (host/host.h), by a Libretro frontend.
 *
 * There is no window of the program's: the frontend has it.  A picture handed over is turned
 * into 32 bits here and waits for the end of retro_run; the events are the keys the frontend's
 * keyboard callback tells of and the keys the first controller's buttons make (controls.c).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>

#include "core.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/message.h"
#include "common/picture.h"

player_input g_player[OS_PLAYERS];       /* what each player's controls keep from step to step */
int g_window_closed;

int host_memory_mb(void)
{
    uint64_t bytes = 0;
    size_t size = sizeof bytes;
    if (sysctlbyname("hw.memsize", &bytes, &size, NULL, 0) != 0) return 0;
    return (int)(bytes >> 20);
}

/* What must be told, a line of the log each.  At the program's start it is kept instead: its words
   are the program's with a window ("say where the game is with -data"), and content.c says the
   same thing as a core does. */
void host_error(const char *text, const char *window)
{
    core *c = core_get();
    (void)window;
    if (c->opening) { snprintf(c->refused, sizeof c->refused, "%s", text); return; }
    while (*text) {
        const int n = (int)strcspn(text, "\n");
        if (n) core_log(RETRO_LOG_ERROR, "%.*s\n", n, text);
        text += n + (text[n] == '\n');
    }
}

/* the frontend's own way of telling the player something (its log has it too) */
void host_notice(os_own_text which) { core_notice(RETRO_LOG_WARN, "%s", os_own_text_english(which)); }

/* What the program prints, into the frontend's log.  The program prints a line in pieces ("Checking
   ... " and then "OK"), the log takes whole ones: a line waits until its end has come. */
void host_message(int error, const char *format, va_list values)
{
    core *c = core_get();
    char text[2048];
    vsnprintf(text, sizeof text, format, values);
    char *line = c->line[error != 0];
    for (const char *p = text; *p; p++) {
        size_t n = strlen(line);
        if (*p != '\n') { line[n] = *p; line[n + 1] = 0; n++; }
        if (*p != '\n' && n < sizeof c->line[0] - 1) continue;
        if (n) core_log(error ? RETRO_LOG_WARN : RETRO_LOG_INFO, "%s\n", line);
        line[0] = 0;
    }
}

int host_no_screen_asked(void) { return 0; }
int host_no_screen(void)       { return 0; }
int host_window(void)          { return 1; }
int host_window_there(void)    { return 1; }
void host_window_close(void)   { }
void host_end(void)            { }
void host_title(const char *text) { (void)text; }
void host_full_screen(void)    { }
/* (files are the frontend's to pick: content) */
int  host_file_window(void) { return 0; }
int  host_file_pick(const char *title, const char *const *endings, const char *folder, char *out, size_t size)
{
    (void)title; (void)endings; (void)folder; (void)out; (void)size;
    return -1;
}

int host_picture(int w, int h)
{
    core *c = core_get();
    if (w < 1 || h < 1 || w > FB_MAXW || h > FB_MAXH + 40) return 0;
    if (!c->rgb) c->rgb = (calloc)((size_t)FB_MAXW * (FB_MAXH + 40), sizeof *c->rgb);
    if (!c->rgb) return 0;
    c->width = w; c->height = h;
    return 1;
}

void host_picture_put(const os_pixel *pixels, int width, int rows, const uint32_t *palette)
{
    core *c = core_get();
    if (!c->rgb || width * rows > FB_MAXW * (FB_MAXH + 40)) return;
    for (int i = 0; i < width * rows; i++) c->rgb[i] = show_pixel(pixels[i], palette);
    c->width = width; c->height = rows;
    c->put = 1;
    host_log_picture(c->rgb, width, rows);
}

/* the picture is finished: it goes to the frontend at the end of this retro_run (libretro.c),
   which also moves the clock */
void host_show(void)
{
    host_log_shown();
}

int host_picture_place(int window[2], int picture[4])
{
    (void)window; (void)picture;
    return 0;
}

/* ---- events ---- */

void core_event(const os_event *e)
{
    core *c = core_get();
    if (c->count == CORE_EVENTS) return;                 /* (more than anybody presses between two pictures) */
    c->queue[(c->first + c->count++) % CORE_EVENTS] = *e;
}

/* F11 and F12 are the program's full screen and its picture into a file: both are the frontend's
   here, and the keys do not reach the games. */
void core_key(int down, int key, int gui)
{
    core *c = core_get();
    os_event e = { .type = down ? OS_EVENT_KEY_DOWN : OS_EVENT_KEY_UP, .key = key, .place = key, .gui = gui };
    if (key <= 0 || key >= CORE_KEYS || key == OS_KEY_F11 || key == OS_KEY_F12) return;
    e.repeat = down && c->held[key];
    c->held[key] = (unsigned char)down;
    if (down) controls_key_made(key, host_event_time());
    core_event(&e);
}

void core_made_key(int down, int key)
{
    const os_event e = { .type = down ? OS_EVENT_KEY_DOWN : OS_EVENT_KEY_UP, .key = key, .place = key };
    if (down) controls_key_made(key, host_event_time());
    core_event(&e);
}

static int next_event(os_event *e)
{
    core *c = core_get();
    if (!c->count) return 0;
    *e = c->queue[c->first];
    c->first = (c->first + 1) % CORE_EVENTS;
    c->count--;
    return 1;
}

void host_f5_game(int on) { core_get()->f5_game = on; }

/* F5 is a race's key where a race has it.  Elsewhere it is the program's count of pictures a
   second with a window: here the count is the frontend's, and the key does nothing. */
int host_poll(os_event *e)
{
    core *c = core_get();
    for (;;) {
        if (!next_event(e)) return 0;
        if (c->f5_game || e->key != OS_KEY_F5 || (e->type != OS_EVENT_KEY_DOWN && e->type != OS_EVENT_KEY_UP)) return 1;
    }
}

int host_poll_all(os_event *e) { return next_event(e); }
void host_idle(void)           { }
int host_closing(void)         { return 0; }

void host_post_key(int key) { core_made_key(1, key); }

void host_post_click(int x, int y)
{
    const os_event e = { .type = OS_EVENT_MOUSE_DOWN, .button = 1, .x = x, .y = y };
    core_event(&e);
}

int host_gui_held(void) { return 0; }

int host_key_held(int place)
{
    return place > 0 && place < CORE_KEYS && core_get()->held[place];
}

void host_mouse_capture(int on) { (void)on; }
