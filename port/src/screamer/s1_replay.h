/* s1_replay.h - Screamer's replay: see s1_replay.c */
#ifndef OPENSCREAMER_S1_REPLAY_H
#define OPENSCREAMER_S1_REPLAY_H

#include "screamer/s1_sim_drive.h"

/*
 * The race screen (0x23400, and 0x2367c for the instruments).  IMPLET_L.PKC is
 * the sheet of labels -- LAP, POSITION, TOTAL, LAP TIME, BEST LAP -- and the
 * numbers go beside and under them:
 *
 *   (8, 11)    font 1 colour 5   lap, with the font's ':' which is drawn as '/'
 *   after it   font 4 colour 5   number of laps, at y 20
 *   (276, 11)  font 1 colour 5   position
 *   centred, y 8, font 6 colour 2   the countdown, whole seconds
 *   (8, 56) (8, 72) (8, 88)  font 3 colour 2   total, lap and best lap time
 *
 * Instruments: in the cockpit view the dashboard picture, two needles and the
 * gear lamp (a sprite: the dashboard's first lamp + gear).  In the other
 * views IMPRES_L.PKC, a rev counter with its needle pivoted at (271, 168),
 * 30 long, colour 0x75; the speed as three fixed-pitch digits at (271, 187),
 * font 2 colour 7, which is speed x 0.017; the gear at (304, 187), colour 1.
 *
 * The start lights (0x20d45): sprite number  whole seconds / 2  at (120, 54)
 * -- out, one red, two red, and at 6 s green, which is the start; they go
 * at 8 s.
 */
/*
 * THE REPLAY (0x22c10 / 0x22f34 record, 0x22e74 play, 0x1fd64 the loop round
 * the race, 0x219d0 the question; build/decomp/replay.c).
 *
 * The game does not record where the cars were: it records the CONTROLS, 20
 * bytes a frame -- the frame's two time values and six 16-bit control words
 * (0x1987c..0x19890) -- and after a normal race that was finished (not one
 * run out of time or left, and not the special modes) it writes them to
 * REPLAYS\TEMP.RPL and RUNS THE RACE AGAIN from them, everything else being
 * worked out afresh.  It asks for view-table row 3, the trackside cameras
 * (0x12afe), cuts instead of flying between views, leaves the instruments,
 * clocks and radar off the screen and blinks an "R" at (8, 170) (0x2346c).
 * When the recording runs out the race is left (0x22dd8), and "PLAY AGAIN?
 * YES / NO" is asked over the darkened picture.
 *
 * Port: the same -- the controls of every step are kept, with how long it was
 * (`reset`: bit 0 back on the road, 1 and 2 the stick and the trigger, 3 a step
 * of a thirtieth of a second), and the race is run again from them (OS_REPLAYCHECK=1 prints how far the second run
 * strays from the first).  Not written to a file.
 */
#define S1_REPLAY_MAX 60000                         /* twenty minutes */
typedef struct { s1_drive_input in; float x, y; int reset; } s1_replay_step;
#define S1_REPLAY_THIRD 8                           /* `reset`: the step was a thirtieth of a second (s1_drive_rate) */

/*
 * A REPLAY KEPT IN A FILE.  The game's (0x1b728 writes, 0x1b830 reads) is its
 * own recording of the controls with a header of count / car / laps /
 * difficulty / mode / options; the port's is the same idea in its own format
 * -- the two programs' physics are not step for step the same, so neither
 * could play the other's -- and in its own directory, openscreamer.replays.
 *
 * The controls give the same race again only with the driving they were
 * recorded with.  The mark at the head of the file says which: its number goes
 * up with every change to what the car, the opponents or the props do, and a
 * file with another number is not played (the records page says so).
 *   1  until 25 December 2026    2  the driving by the program's own rules
 */
#define S1_REPLAY_MARK "OSRPL02"
typedef enum { S1_REPLAY_NONE, S1_REPLAY_GOOD, S1_REPLAY_OLD } s1_replay_state;
typedef struct { char magic[8]; int track, reverse, car, laps, diff, cheat, steps; } s1_replay_head;

extern int g_replay, g_replay_seen, g_dialog, g_rpl_n, g_rpl_at;
extern float g_end_clock, g_rpl_stray;
extern int g_reset_key;
extern s1_replay_step *g_rec;
extern int g_rpl_file;

int s1_replay_write(const char *file, int track);
/* what the file is: not there or damaged, one to play, one of another driving */
s1_replay_state s1_replay_head_read(const char *file, s1_replay_head *h);
int s1_replay_read(const char *file);

struct os_state;
void s1_replay_state_list(struct os_state *io);   /* the replay's part of Screamer's state (engine/state.h) */

#endif
