/*
 * host.h - what the games ask of the machine they run on: a window with one picture in it, the
 * keys, the mouse and what else happens to the window.  (The way on to a game's next part is
 * declared here too, and is the games' own: engine/flow.c.)
 *
 * Nothing here names SDL.  host/sdl/ answers it for a computer with a window (window.c); another
 * host -- a Libretro core, the MiSTer -- answers the same calls in its own way.  The controls a
 * car is driven with are in host/controls.h, a picture's turn in a race in host/frame.h,
 * directories and files in host/port.h.
 */
#ifndef OPENSCREAMER_HOST_H
#define OPENSCREAMER_HOST_H

#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>

#include "engine/keys.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "common/own_texts.h"

/* the place on the screen, in units of a window HOST_SCREEN_W x HOST_SCREEN_H, whatever size it
   really is and however fine the picture in it is */
enum { HOST_SCREEN_W = 960, HOST_SCREEN_H = 720 };

extern player_input g_player[OS_PLAYERS];
extern jmp_buf *g_next_part;
extern int g_window_closed;

/* The run's switches (OS_..., OPENSCREAMER_...), where the host has them from.  host_switches:
   NULL when they are the process's environment's (the program with a window); else the host's
   own, NAME=VALUE one after another, each ended by a zero and the last by two (a Libretro core:
   from a check's file, or none).  host_switch: one of them, asked outside the options'
   table; NULL: not given. */
const char *host_switches(void);
const char *host_switch(const char *name);

/* once, before the program's first part: what the run asks of the host itself (host/clock.h) */
void host_begin(void);
/* the program's end: the window and whatever else the host opened are let go (host_begin may follow) */
void host_end(void);

/* where the player puts a file of the machine's and not of a game's, as a BIOS is one: the home directory
   beside the settings, or the frontend's System directory's openscreamer folder; "": there is none */
const char *host_system_dir(void);

/* what the machine is: its memory in megabytes, 0 if it does not say */
int  host_memory_mb(void);
/* The tests run without a screen: is this run one of them -- asked for at the start, and in fact,
   once there is a window */
int  host_no_screen_asked(void);
int  host_no_screen(void);

/* The window is made once and outlives the parts of the program.  1: it is there.  0: there can
   be none, or nothing can draw in it, and the player was told why: the game cannot go on
   (os_fail(NULL)).  A test that asked for no screen has a window nothing is seen in, and only
   host_window_there says so. */
int  host_window(void);
int  host_window_there(void);           /* there is one that shows pictures (it is not made here) */
void host_window_close(void);
void host_title(const char *text);
void host_full_screen(void);            /* to the full screen, or back from it */

/* The picture: its size (1: there is one), what is in it, and showing it.  `palette` is the 256
   colours as they are shown now; the picture's own pixels come as they are, so that a host whose
   screen has a palette can keep the two apart (show_pixel puts one through it). */
int  host_picture(int width, int height);
void host_picture_put(const os_pixel *pixels, int width, int rows, const uint32_t *palette);
/* The host's own loop shows the picture handed over: on the screen, with whatever wait the
   screen asks for. */
void host_show(void);
/* where the picture is in the window: x, y, width, height; 0: the host cannot tell */
int  host_picture_place(int window[2], int picture[4]);

/* What has happened since the last asking, one at a time; 0: no more.  F5, the frames a second,
   is taken on the way, and the game controller's buttons come as keys (host/controls.h). */
int  host_poll(os_event *event);
int  host_poll_all(os_event *event);     /* the same with F5 in it: Rally has a camera on that key */
void host_idle(void);                   /* nothing is asked now, but the window is looked after */
int  host_closing(void);                /* the window is being closed (the other events wait for host_poll) */
void host_post_key(int key);            /* as if the key were pressed, the left button clicked: the tests' scripts */
void host_post_click(int x, int y);
int  host_key_held(int place);          /* is it down now: a key by where it is, not by what it prints */
int  host_gui_held(void);               /* the Command or Windows key */
void host_mouse_capture(int on);        /* the pointer is gone, and only its movements come */

/* A FILE THE PLAYER PICKS in the system's own window for it.  host_file_window: this host has
   one (a line that needs it is not offered where it has not).  host_file_pick: 1 with the path
   in `out`; 0: none was picked; -1: there is no such window.  `endings` are the files that can
   be picked ("cue"), NULL at the end; `folder` where the window opens (NULL, "": the system's). */
int  host_file_window(void);
int  host_file_pick(const char *title, const char *const *endings, const char *folder, char *out, size_t size);

/* The player has to be told why something cannot be: `text` as a terminal has it (its line ends
   in it), `window` the same for a host that shows it in a window of its own (NULL: `text`).
   Comes back; it only tells.  A game that cannot go on: os_fail. */
void host_error(const char *text, const char *window);
/* Something the player should know while the game goes on, one or two short lines: over the picture
   for some seconds, in the host's own letters and way, and where the program prints.  It is not in
   the game's own picture (fb), nor in its state.  The program says it in the game's language, a
   frontend in English. */
void host_notice(os_own_text which);

/* DETAIL (common/detail.h), where the host keeps it as an option of its own.  host_detail_menu: a game's menu
   may have the line, its choice reaches the option.  host_detail_chosen: one was made there; 1: the host keeps
   it, 0: the program does (launcher.cfg).  host_detail_told: a number that is another after the player
   changed the option itself. */
int  host_detail_menu(void);
int  host_detail_chosen(int level);
int  host_detail_told(void);

/* on with another part of the game (argc, its arguments a1, a2); does not come back (engine/flow.c) */
void os_go(int argc, const char *a1, const char *a2);

/* The game cannot go on, from wherever this is found out: the player is told `text` (NULL: has
   been told), the part is left, and `frame` answers that the game is over, with 1.  The host
   stops it as any other.  Does not come back (engine/flow.c). */
_Noreturn void os_fail(const char *text);

/* the frames a second, at the top left of whatever is on the screen */
void fps_toggle(void);
/* F5 is the game's own key while `on` (Screamer 2's two players: the second's first view),
   the frames a second's otherwise */
void host_f5_game(int on);
void fps_draw(void);

/* What the host itself counts from one picture to the next and a game's going on depends on
   (how much sound it has asked for), as a piece of the game's state (engine/state.h).  A host
   with nothing of the kind lists nothing. */
struct os_state;
void host_state_list(struct os_state *io);

#endif
