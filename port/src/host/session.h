/*
 * session.h - the host's loop, the same for every host: which engine has the game in hand, a
 * picture's worth of it at a time, and the change from one engine to another.  No SDL here.
 *
 * A host opens the session once with the program's arguments, starts it, and then asks for one
 * picture after another: the program with a window in a loop of its own (host/sdl/main.c), the
 * core once each time the frontend calls it (host/libretro/libretro.c).  What a host does beside
 * that -- the clock, the screen, the frontend's calls -- is its own.
 *
 * OS_RESTART=<pictures>,<times> is a check of stop and start: after that many pictures the game
 * is stopped where it stands and started again from the program's arguments, that many times;
 * then it runs on.
 */
#ifndef OPENSCREAMER_HOST_SESSION_H
#define OPENSCREAMER_HOST_SESSION_H

#include <stddef.h>
#include <stdint.h>

/* A LOOK AT A FOLDER, without a start (host/port.h, os_look): which of the three games it holds and
   which of its forms are whole.  For a host that must decide before the start -- a frontend that
   loads a game by one of its files.  Returns the game, 0 for none. */
struct os_found;
int  session_look(const char *dir, int whole, struct os_found *found);
/* ... of an archive, the version `version` of it (NULL: its first) */
int  session_look_at(const char *dir, const char *version, int whole, struct os_found *found);
/* ... and for what such a host asks of host/port.h itself before the start -- a game's versions found
   (os_versions_from, os_version_known): the three games' lists of files, told */
void session_contents(void);

/* The program's one start: the arguments, the directories, the check of the game's files, what
   the run asks of the host itself (host_begin), and the program's state kept as it is now.
   0: there is nothing to run -- it cannot be, and the player was told, or --help was all that was
   asked: session_code has which -- and nothing of it is left. */
int  session_open(int argc, char **argv);

/* the first engine is started, the launcher's or a game's.  0: it could not be (the player was told) */
int  session_start(void);

/* The music chosen is not to be had -- no audio track of the CD came with the game's files: the
   player is told what plays instead, once for each start of a game (every start asks by itself; a
   host asks when the choice was changed while a game runs). */
void session_music_tell(void);

/* On by one picture, `elapsed_us` after the one before; the picture is shown (host_show).  When an
   engine says another one's turn has come -- the launcher a game, a game the launcher -- it is
   stopped and the other one started.  0: the game is over, and stopped; session_code has why. */
int  session_frame(uint32_t elapsed_us);
/* The game in hand as it stands, in a block, and back (engine/state.h).  The size is the same
   for every state of a game while it is in hand; 0: this game keeps none, or the clock is the
   computer's.  session_load 0: refused, and nothing was touched (os_state_refused says why). */
size_t session_save_size(void);
int  session_save(void *block, size_t size);
int  session_load(const void *block, size_t size);
int  session_code(void);                /* 0, or what went wrong, as a program ends: also after session_close */

/* the engine in hand from its beginning again.  0: it could not be started */
int  session_again(void);

/* the next frames of what the game in hand plays; silence when there is none */
void session_sound(int16_t *frames, int count);

/* The end, wherever the game stands: the engine in hand stopped, the filler's second thread
   ended, the window closed, and all that the start took given back.  session_open may follow in
   the same process, and begins as if for the first time. */
void session_close(void);

#endif
