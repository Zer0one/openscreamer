/* s1_sim_markers.h - the lap's markers and the gates of the slalom: see s1_sim_markers.c */
#ifndef OPENSCREAMER_S1_SIM_MARKERS_H
#define OPENSCREAMER_S1_SIM_MARKERS_H

#include "screamer/s1_sim_drive.h"

/*
 * MAPn.MRK -- the lap's MARKERS.  int32 count, then 32-byte records:
 *
 *     +0x00 int   radius     you have reached the marker when this close
 *     +0x04 int   kind       (1 inside track 1's tunnel; the game switches the
 *                             engine sound on it)
 *     +0x08 float PACE       the opponents' speed in this stretch, as a
 *                            fraction of their top speed (0x1ced0)
 *     +0x0C float SLIP       how readily the car skids from here on
 *     +0x10 int   flags      2 = the start/finish line
 *     +0x14 int   x, +0x18 0, +0x1C int y
 *
 * The game (0x1820c) keeps the index of the marker last reached and looks only
 * at that one and its two neighbours; the marker's SLIP becomes the factor in
 * the cornering-force sum (player +0x670) until the next marker is reached.
 * On track 1 it is 0 on every straight and 0.98 / 1.0 / 0.8 / 0.6 at the four
 * bends -- so the car can only be made to skid where the track's authors
 * meant it to.  A lap counts (0x19490) when the finish marker is reached with
 * every other marker passed.
 */
typedef struct { float radius, slip, pace, x, y; int kind, flags; } s1_marker;
#define S1_MARKERS_MAX 64
#define S1_GATES_MAX 64

extern s1_marker g_mark[S1_MARKERS_MAX];
extern int g_nmark, g_mark_at, g_mark_seen[S1_MARKERS_MAX], g_mark_count;
extern struct gate { float radius, x, y, seconds; int done; } g_gate[S1_GATES_MAX];
extern int g_ngate, g_gates_done;

void s1_gates_load(const char *data, int track);
void s1_markers_load(const char *file);
float s1_marker_progress(int at, int laps, float x, float y);
int  s1_marker_holds(const s1_marker *m, float x, float y);
void s1_markers_reset(void);
void s1_markers_step(s1_car_state *c);

struct os_state;
void s1_markers_state_list(struct os_state *io);   /* the markers' and gates' part of Screamer's state (engine/state.h) */

#endif
