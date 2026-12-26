/*
 * sr_race_order.h - the order for a race: what Screamer Rally's menu tells its race, and what
 * a race started without the menu is told by the options.
 *
 * The three games have such a type each (s1_race_order, s2_race_order, sr_race_order), with
 * the same name for the same thing: track, car, team, condition, difficulty, laps, mode,
 * automatic, setup; entrants, replay, from_menu.  What a mode or a level means stays each game's
 * own.  Rally's menu already had the race's choices in one record, sr_choice: the order holds it.
 *
 * WHERE IT IS.  The menu's order is in the menu's kept state (sr_ui, sr_save_host.h), which
 * outlives the parts.  It is in force while `from_menu` is set: from the menu's launch
 * (sr_ui_launch) until the race is left for the menu, or the game is stopped.  What it said
 * stays readable after that: the menu shows the results of the race it comes back from.
 * Nothing of it is written to the options: what Rally's menu chose is not another game's.
 *
 * WITHOUT A MENU (a track on the command line, the tests' switches) the race makes its order
 * from the options: OS_TRACK, OS_CAR, OS_COND, OS_DIFF, OS_RALLY_LAPS, OS_RALLY_ENTRANTS, each
 * with the value the race had without it.  A switch therefore sets what a race without the
 * menu does; in a race from the menu the menu's choice stands.
 */
#ifndef OPENSCREAMER_SR_RACE_ORDER_H
#define OPENSCREAMER_SR_RACE_ORDER_H

#include "screamerrally/sr_menu_state.h"

typedef struct sr_race_order {
    sr_choice choice;       /* mode, track 1..7, car 0..4, team, condition 0..2, laps, difficulty 0..2,
                               automatic (the gearbox), setup, and the race's own settings */
    int entrants;           /* cars on the grid, 1..6 */
    int replay;             /* a recorded race shown again, not one to drive */
    int from_menu;          /* the menu gave it and comes next when the race is left */
} sr_race_order;

/* The order of the race in hand: the menu's while it is in force, else the one the options
   make (made once a part).  Never NULL. */
const sr_race_order *sr_race_order_now(void);

/* how many cars the menu's order puts on the grid: both players' and the others in a Battle,
   one in Time Attack and Free Driving, six otherwise */
int sr_race_order_entrants(const sr_choice *choice);

/* the menu's order is no longer in force: the race was left, or the game is stopped */
void sr_race_order_end(void);

/* the state (engine/state.h) */
struct os_state;
void sr_race_order_state_list(struct os_state *io);

#endif
