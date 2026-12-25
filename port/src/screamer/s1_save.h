/* s1_save.h - Screamer's records, the name and the kept replays as files: see s1_save.c */
#ifndef OPENSCREAMER_S1_SAVE_H
#define OPENSCREAMER_S1_SAVE_H

/*
 * RECORDS, THE PLAYER'S NAME, WHAT IS UNLOCKED (build/decomp/records.c).
 * The game keeps these in CONFIG\CHOICE.DAT (0x460 bytes at 0x203c0); the
 * port keeps its own text file, openscreamer.records, and never touches the
 * game's.  Per track (0x50 bytes from 0x2042c and from 0x2060c): five best
 * laps and five best race totals, each with a three-letter name; the
 * defaults are 180 s and 900 s under the name "GRA" (0x1bbb8).
 * 0x2e5e4 enters a result: only after a normal or a championship race, never
 * one that ran out of time or was left (flags 0x1020); the lap always, the
 * total only for a THREE-lap race.  A time goes in ahead of the first entry
 * it is not slower than.
 * level (0x20814): tracks 1..level+3 can be chosen; seen (0x20818) is the
 * level the player has been shown ("NEW TRACK AVAILABLE" blinks until then);
 * bullet (0x207ec): the thirteenth car and the fourth difficulty.
 */
typedef struct { float lap[5], total[5]; char lap_name[5][4], total_name[5][4]; int rpl[5]; } s1_track_records;

extern struct save { char name[4]; int level, seen, bullet, intro; s1_track_records t[6]; } g_save;
extern float g_record_lap, g_record_shown;
extern float g_res_lap, g_res_total;
extern int g_res_pending, g_res_laps;

void s1_save_load(void);
void s1_save_write(void);
void s1_replay_name(char *file, size_t n, int track, int number);
void s1_records_enter(int track);

struct os_state;
void s1_save_state_list(struct os_state *io);   /* the records' part of Screamer's state (engine/state.h) */

#endif
