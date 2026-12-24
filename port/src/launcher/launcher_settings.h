/* launcher_settings.h - the launcher's choices: see launcher_settings.c */
#ifndef OPENSCREAMER_LAUNCHER_SETTINGS_H
#define OPENSCREAMER_LAUNCHER_SETTINGS_H

#include "screamer/s1_menu.h"

/* THE PORT'S OWN: with both games found and no -game, the menu starts on a page of two lines that
   chooses the game -- SCREAMER goes on to its intro and menu, SCREAMER 2 to its own (os_select_game);
   the line lit at first is the game chosen last (openscreamer.cfg game=) */
#define PAGE_GAME 9
#define PAGE_LAUNCH_OPTIONS 10
/* Fifteen cubes a line, the most that fit at close to the size of the game's own pages. The value
 * has its own columns at the right, so that the words at the left stay where they are. */
#define LAUNCH_VALUE_AT 7
#define LAUNCH_OPTIONS_DEPTH 4500.0f

extern s1_menu_item g_page_game[5];
extern s1_menu_item g_page_launch_options[];
extern struct launch { int res, colors, renderer, backend, loaded; } g_launch;

void launcher_settings_load(void);
void launcher_settings_save(void);
int launcher_res(void);
void launcher_res_low(void);
void launcher_options_text(void);
int launcher_entries(void);
int launcher_selection(int saved);

#endif
