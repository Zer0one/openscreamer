/* s1_menu.h - Screamer's menu: see s1_menu.c */
#ifndef OPENSCREAMER_S1_MENU_H
#define OPENSCREAMER_S1_MENU_H

/*
 * THE MENU'S PAGES, from the game's own tables (pointers at 0x2de4, items of
 * 16 bytes: line of MENU.TXT, id, value, highest value):
 *   page 0  NORMAL GAME / CHAMPIONSHIP / SPECIAL MODES / NETWORK GAME / OPTIONS
 *   page 1  detail (LOW MID HI, starts HI) / difficulty (ROOKIE NORMAL PRO,
 *           starts NORMAL) / LAP NUMBER (3 5 10 25, starts 3) / SPEECH (starts
 *           ON) / MUSIC (starts ON) / VIEW RECORDS
 *   page 3, 5  NEW / RESUME      page 4  TIME ATTACK / CONE CARNAGE / SLALOM
 *   page 6  the six tracks (records)
 * An option's line is its first line + its value.  In the game the words are
 * 3D objects in the menu scene; here they are a plain list in the menu's own
 * font, and only what the port can do is offered as working: NORMAL GAME, and
 * under OPTIONS the lap number and the speech.  The rest is listed, dimmed.
 */
#include "engine/flow.h"
#include "common/picture.h"
#include "screamer/s1_race_order.h"

typedef struct { int line, works, *value, max; } s1_menu_item;

#define S1_MENU_TEXTS 116              /* MENU.TXT's lines, then the launcher's */
extern char g_menu_text[S1_MENU_TEXTS][40];

/* the menu, by steps: s1_menu_begin (0: there is none to show, the program is to end), then
   s1_menu_step for every picture until it answers OS_STEP_OVER with what the menu ends in:
   0 = the program is to end, 1 = a race, 2 = the intro (nothing touched for a while).  The order
   says what was chosen, also for the intro. */
int s1_menu_begin(s1_race_order *order);
os_step_next s1_menu_step(int *result);

/* the keys of a test's script, once a picture (OS_MENU_KEYS); `shown` is the picture last shown.
   1: the script has ended.  The launcher's pages use it too */
int s1_menu_script(const os_pixel *shown);

/* what the menu says to a race it does not start (the intro before it): the level, the laps,
   the speech, the music and the typed words as it left them, once it has been there */
void s1_menu_settings(s1_race_order *order);

struct os_state;
void s1_menu_state_list(struct os_state *io);   /* the menu's part of Screamer's state (engine/state.h) */

#endif
