/* launcher_settings.h - the launcher's choices: see launcher_settings.c */
#ifndef OPENSCREAMER_LAUNCHER_SETTINGS_H
#define OPENSCREAMER_LAUNCHER_SETTINGS_H

#include "screamer/s1_menu.h"

/* THE PORT'S OWN: with both games found and no -game, the menu starts on a page of two lines that
   chooses the game -- SCREAMER goes on to its intro and menu, SCREAMER 2 to its own (os_select_game);
   the line lit at first is the game chosen last (openscreamer.cfg game=) */
#define PAGE_GAME 9
#define PAGE_LAUNCH_OPTIONS 10
#define PAGE_LAUNCH_CONTROLS 11
/* The games' page: a line a game found, OPEN DISC IMAGE where the host has a window to pick a file in
   (host_file_window), OPTIONS, CONTROLS. */
#define LAUNCH_LINE_IMAGE 84
extern s1_menu_item g_page_game[6];
/* The options' page: SCREEN, COLORS, RENDER, FRAMES (30, 50 or 60: host/clock.h, the frame rate),
   PHYS 1, PHYS 2 and PHYS R (the steps a second of the three games' races: host/settings.h, screamer_physics; launcher.cfg), MIRROR, UPDOWN, a line for each of the three games
   that says which version of it is begun (LAUNCH_LINE_VERSION + the game, 1 to 3: those found in
   its folder and in its archive, one list, and a disc image opened -- os_game_versions; with one
   version the line says that one, and "-" for a game that was not found), Screamer's
   music (the CD's tracks or the sound card's songs; host/settings.h), the network game's fixes (NET FIX: network_fixes there), the damaged car's
   (CAR FIX: damaged_car_fix there; launcher.cfg), how far the scenery is drawn (DETAIL: common/detail.h; launcher.cfg), the view a race starts in (VIEW: default_view there; launcher.cfg), the mixer's three (CD VOL,
   FX VOL, FM VOL: mixer_apply there), the controllers' rumble (RUMBLE: gamepad_rumble there; launcher.cfg), the 3dfx logo (LOGO: logo_3dfx there), BACKEND, BACK.
   Fifteen cubes a line, the most that fit at close to the size of the game's own pages. The value
   has its own columns at the right, so that the words at the left stay where they are.
   Twenty-four lines, and seven are shown, the most the letters' size leaves room for: the list moves
   under the lit line when that is at its first or last place and there is more beyond, and a
   small arrowhead over the list or under it says so (launcher_options_more). */
#define LAUNCH_OPTIONS_MOST 24
#define LAUNCH_OPTIONS_SHOWN 7
#define LAUNCH_OPTIONS_WIDE 15
#define LAUNCH_VALUE_AT 7
#define LAUNCH_OPTIONS_DEPTH 4500.0f
#define LAUNCH_LINE_BACKEND 77
#define LAUNCH_LINE_VERSION 84          /* + 1, 2, 3 */
#define LAUNCH_LINE_MUSIC 88
#define LAUNCH_LINE_FRAMES 89
#define LAUNCH_LINE_MIXER 90            /* + 0, 1, 2: CD, effects, FM */
#define LAUNCH_LINE_NETWORK 93
#define LAUNCH_LINE_LOGO 94
#define LAUNCH_LINE_PHYSICS 95          /* + 1: Screamer Rally's */
#define LAUNCH_LINE_CARFIX 97
#define LAUNCH_LINE_DETAIL 109          /* common/detail.h (99 to 108 are the CONTROLS page's) */
#define LAUNCH_LINE_PHYSICS_2 98        /* Screamer 2's */
#define LAUNCH_LINE_VIEW 110            /* (S1_MENU_TEXTS has room for these) */
#define LAUNCH_LINE_RUMBLE 111
int *launcher_mixer(int line);             /* the volume a line of the page has, NULL: none */
extern s1_menu_item g_page_launch_options[LAUNCH_OPTIONS_MOST];
int launcher_options(void);                 /* the options' lines that are shown, made, and how many they are */
int launcher_options_move(int by);          /* the list moved by a line, up (-1) or down; 0: there is no more that way */
const char *launcher_backend_word(int backend);        /* the BACKEND line's word */
int launcher_options_row(int line);         /* the list moved so that `line` is shown: the place it is shown at */
void launcher_options_more(int *above, int *below);     /* whether lines are not shown, before the first and after the last */
int launcher_line_version(int line);        /* the game whose version a line of the options' page says, 0: none */
/* a game's version as the launcher writes it: in capitals, as the room's letters are, and without
   the comma its font lacks */
void launcher_version_text(int game, char *out, size_t size);

extern struct launch {
    int res, colors, renderer, backend, mirror, updown, frames, physics, physics_2, rally_physics, car_fix, detail, view, rumble, loaded;
    char version[4][800];           /* the version of each game chosen last (os_game_version_key) */
    char image_folder[800];         /* where a disc image was last picked */
} g_launch;

void launcher_settings_load(void);
void launcher_settings_save(void);
int launcher_res(void);
void launcher_res_low(void);
void launcher_options_text(void);
/* the picture's two turns as the launcher has them, for the game that is begun: the run's
   options OS_MIRROR and OS_UPDOWN, which a game asks for (off: not given) */
void launcher_picture_options(void);
int launcher_entries(void);
int launcher_selection(int saved);

#endif
