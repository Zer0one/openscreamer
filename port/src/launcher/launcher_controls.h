/* launcher_controls.h - the launcher's CONTROLS page: see launcher_controls.c */
#ifndef OPENSCREAMER_LAUNCHER_CONTROLS_H
#define OPENSCREAMER_LAUNCHER_CONTROLS_H

#include "engine/keys.h"
#include "screamer/s1_menu.h"

/* A line of it is 26 cubes: the control's name, its key, its input on the game controller. */
enum { LAUNCH_KEY_AT = 11, LAUNCH_PAD_AT = 19, LAUNCH_CONTROLS_WIDE = 26 };
/* PLAYER, the six controls, CONTROLLER, ORIGINAL CONTROLS, BACK */
enum { LAUNCH_CONTROLS_LINES = 10 };
#define LAUNCH_CONTROLS_DEPTH 7300.0f

extern s1_menu_item g_page_launch_controls[LAUNCH_CONTROLS_LINES];

void launcher_controls_open(void);              /* the page is turned to */
/* Something happened while it is shown: the line lit in *row.  0: it is not the page's; 1: it is;
   2: the page is left. */
int  launcher_controls_event(const os_event *ev, int *row);
int  launcher_controls_click(int row, int column);      /* a click on a line's cube; the same answers */
int  launcher_controls_column(int row);         /* the column that is lit on a line: 1 key, 2 controller, 0 the whole line */
void launcher_controls_step(void);              /* once a picture: what a controller has answered */
const char *launcher_controls_hint(int row);    /* the words under the page */

#endif
