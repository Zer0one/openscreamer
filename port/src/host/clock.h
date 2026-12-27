/*
 * clock.h - the one clock.  No game reads the time anywhere else: every wait, every step that
 * follows the time and every blinking light asks here, and the host answers.
 *
 * Nothing here names SDL.  There are two clocks behind it (clock.c):
 *
 *   the computer's   the time as it passes: what a player plays by.  The host supplies it
 *                    (host/sdl/clock.c: SDL's).
 *   the fixed one    time stands still, and goes on by one picture's worth when a picture is
 *                    shown and by what a wait asks for.  For a host that is called once a
 *                    picture and counts the time itself -- a Libretro core, the MiSTer's
 *                    fields -- and for checks: a run on it is the same every time.
 *
 * THE FRAME RATE is the player's choice:
 *   50   the originals': their pictures come two ticks of their clock of 1/100 s apart
 *   60   the same steps of the game, no longer and no shorter, run 60 times in a second instead
 *        of 50.  So it is this clock that goes 1.2 times faster, and with it all that a game
 *        times; the games know nothing of it.  The sound is not the clock's: it is asked for by
 *        the second as it passes, and keeps its tempo and its pitch.
 *        Not so Screamer Rally, whose own program shows as many as a PC can draw (engine.h,
 *        past_fifty): the clock goes as at 50, a picture is a sixtieth of a second on it, and the
 *        game does with it what the original does: its step is never under 0.02 s, so that the
 *        cars and all that moves by the step go faster, and what it times keeps the time.
 *   30   the clock goes as at 50, and a picture is a thirtieth of a second on it, as on a PC that
 *        drew no more: the games go by the time that passed, as the originals do.  Screamer
 *        Rally's step is as long as its picture's time (sr_sim_clock.h), and its cars are
 *        another car at another step; the other two games' races have a step of their own.
 *        The host waits for a picture's turn; the games know nothing of this one either.
 */
#ifndef OPENSCREAMER_HOST_CLOCK_H
#define OPENSCREAMER_HOST_CLOCK_H

#include <stdint.h>

uint64_t host_ms(void);              /* whole milliseconds; where it starts is the host's matter */
uint64_t host_fine(void);            /* the same time counted finely ... */
uint64_t host_fine_rate(void);       /* ... this many to the second */
void     host_wait(unsigned ms);     /* let this much time go by */

/* A number nobody can foresee, for what a game draws by lot (a championship's): in play the
   clock's milliseconds, as the games always took them.  On the fixed clock the same clock with
   the host's seed added: the same seed, the same draws. */
uint32_t host_chance(void);

/* the frame rate: one of the three (another number is 50) */
enum { HOST_RATE = 50, HOST_RATE_FAST = 60, HOST_RATE_SLOW = 30 };
void     host_frame_rate(int rate);
int      host_frame_rate_now(void);
/* the game in hand can show more than fifty pictures a second by itself (engine.h) */
void     host_clock_past_fifty(int can);
/* the clock's pace, in fiftieths of the time as it passes: 60 at 60 pictures a second in a game
   that has no more than 50 of its own, else 50 */
int      host_clock_pace(void);

/* ---- for the host ---- */

/* before the program's first part, as host_clock_fixed: what the clock keeps for a whole run */
void     host_clock_open(void);

/* From now on the fixed clock: `step_us` microseconds a picture, `seed` for host_chance.  To be
   called before the program's first part (it outlives the parts only then). */
void     host_clock_fixed(uint64_t step_us, uint32_t seed);
int      host_clock_is_fixed(void);
void     host_clock_let_go(void);    /* the program's end: the computer's clock again, at its own pace */
void     host_clock_shown(void);     /* a picture was shown: the host's present says so */
/* the time as it is heard, in microseconds, on the fixed clock: what the clock went on by, without its pace */
uint64_t host_clock_heard(void);
/* the fixed clock on by this much: a host that counts a picture's time itself (host/libretro) */
void     host_clock_on(uint64_t us);
/* the fixed clock back where it began: a host whose process outlives a game begins each game at
   the same time, so that a game started twice goes twice the same way */
void     host_clock_again(void);
/* the fixed clock's `ms` milliseconds after its start are over: 1 once, when they are (0: no end) */
void     host_clock_end(uint64_t ms);
int      host_clock_ended(void);

/* the computer's clock, by the host that has one */
uint64_t host_real_ms(void);
uint64_t host_real_fine(void);
uint64_t host_real_fine_rate(void);
void     host_real_wait(unsigned ms);

/* The fixed clock's time, as a piece of a game's state (engine/state.h).  A state is kept and
   loaded where the clock is the fixed one: host_clock_is_fixed. */
struct os_state;
void host_clock_state_list(struct os_state *io);

#endif
