/* s1_save_champ.h - Screamer's championship: see s1_save_champ.c */
#ifndef OPENSCREAMER_S1_SAVE_CHAMP_H
#define OPENSCREAMER_S1_SAVE_CHAMP_H

/*
 * THE CHAMPIONSHIP (game mode 2; build/decomp/championship.c).
 *
 * A table of 53 STAGES at 0x22b8 (44 bytes each: kind, a number, a number,
 * text, next stage, stage on failure, picture name, .., race index, font)
 * drives it; the current stage is 0x203d8, the one to come back to 0x203dc.
 * The table is perfectly regular, so s1_champ_stage_at() rebuilds it:
 *   four LEAGUES (rookie, amateur, pro, bullet) of 13 stages each --
 *     a text screen ("WELCOME TO ..." before race 1, "PREPARE FOR THE NEXT
 *     RACE!" before the others), ENTER starts the race: tracks 1..6 in
 *     order, THREE laps, the opponents' file by league (A, B, C, and E for
 *     the bullet league, where they all drive the Bullet) -- 0x28ef6;
 *     then the STANDINGS (0x2ce58 draws them, 0x292c8 decides);
 *     and after the sixth, "CONGRATULATIONS!".
 *   Points (0x21ec): 9 / 7 / 5 for first / second / third, nothing below.
 *   To go on you must finish in the first THREE (in the bullet league:
 *   WIN), not run out of time, and after the sixth race have the league's
 *   total: 42 / 46 / 50 / 54.  The game also fails you as soon as the total
 *   can no longer be reached with wins in the races left (0x29acc).
 *   Failing shows "LOSER!!" (stage 52); RESUME goes back to the screen
 *   before the race that was lost (0x28c9e), NEW starts again.
 * The game keeps all of it in CONFIG\CHOICE.DAT with its options and
 * records; the port keeps its own small file, openscreamer.champ.
 */
typedef struct { int kind, league, race, text, next, pic, font, need; } s1_champ_stage;
typedef struct { int stage, prev, car, failed; int pos[6], pts[6]; float time[6]; } s1_champ_state;

extern s1_champ_state g_ch;
extern char g_champ_text[96][40];
extern int g_champ_block[32], g_champ_blocks;

s1_champ_stage s1_champ_stage_at(int s);
void s1_champ_save(void);
void s1_champ_new(void);
int s1_champ_load(void);
void s1_champ_result(int pos, float time, int timeover);
int s1_champ_total(void);
int s1_champ_enter(void);
void s1_champ_texts(void);

struct os_state;
void s1_champ_state_list(struct os_state *io);   /* the championship's part of Screamer's state (engine/state.h) */

#endif
