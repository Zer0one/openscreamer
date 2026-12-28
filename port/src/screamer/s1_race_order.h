/*
 * s1_race_order.h - the order for a race: what Screamer's menu tells its race, and what a
 * race started without the menu is told by the options.
 *
 * The three games have such a type each (s1_race_order, s2_race_order, sr_race_order), with
 * the same name for the same thing: track, car, team, condition, difficulty, laps, mode,
 * automatic, setup; entrants, replay, from_menu.  What a mode or a level means stays each game's
 * own.  Screamer has no team, condition, gearbox choice or set-up, and its grid is the track's.
 *
 * WHERE IT IS.  The menu's order is in Screamer's kept record (s1_kept), which outlives the
 * parts.  It is in force while `from_menu` is set: from the menu's leaving for a race, or the
 * intro's start, until the race is left for the menu or the game is stopped.  What it said
 * stays readable after that: the menu asks what kind of race it comes back from.
 *
 * NOTHING GOES ON TO ANOTHER GAME.  The menu remembers its options page, the typed words and
 * each page's line in the same kept record (s1_menu_memory), not in the options: the three
 * games were three programs, and what is switched on in one is not on in the next.
 *
 * WITHOUT A MENU (a track on the command line, the tests' switches) the race makes its order
 * from the options: OS_CAR, OS_DIFF, OS_LAPS, OS_MODE, OS_GHOST, OS_CHAMP, OS_CHEAT,
 * OS_INTRO, OS_REPLAYFILE, OS_NOSPEECH, OS_NOMUSIC, each with the value the race had without
 * it.  A switch therefore sets what a race without the menu does; in a race from the menu
 * the menu's choice stands.
 */
#ifndef OPENSCREAMER_S1_RACE_ORDER_H
#define OPENSCREAMER_S1_RACE_ORDER_H

#include "screamer/s1_link.h"

typedef struct s1_race_order {
    int track;              /* 1..12 as the menu counts: over 6 is that track less 6, the other way
                               round (0x2a264).  0 without a menu: the command line names the track */
    int car;                /* 0..12 */
    int difficulty;         /* the letter of the track's data file, 0..4 for A..E */
    int laps;               /* 0 = the number the game has by itself */
    int mode;               /* 1 the race, or S1_MODE_CONES, S1_MODE_SLALOM, S1_MODE_ATTACK */
    int ghost;              /* time attack with the best run's car on the road */
    int network;            /* a race of the network game: its players are in s1_kept.link */
    int championship;       /* a stage of the championship: the race's result goes to the menu */
    int cheat;              /* the option word the typed words make (0x1d270) */
    int intro;              /* the race behind the credits, which nobody drives */
    int speech, music;      /* the commentary and the songs, 1 = on */
    int replay;             /* a record's race shown again from replay_file, not one to drive */
    char replay_file[128];
    int from_menu;          /* the menu gave it and comes next when the race is left */
} s1_race_order;

/* a row of the network game's table */
typedef struct s1_link_result {
    char name[4];
    int car;
    float time;
} s1_link_result;

/* what a championship race leaves for the menu that ordered it (0x29acc), and one of the network game */
typedef struct s1_race_result {
    int there;              /* the race ran to an end: one that was left records nothing */
    int rank;
    float time;
    int over;               /* out of time */
    int finishers;          /* the network game: those who came in, by their times */
    s1_link_result table[S1_LINK_PLAYERS];
} s1_race_result;

/* what the menu remembers from one visit to the next while the program runs: in the game its
   own variables, which a race does not touch (the settings file keeps the page's values from
   one day to the next) */
typedef struct s1_menu_memory {
    int there;              /* the menu has been left once: the rest is its */
    int difficulty, laps;   /* the options page's two lines, as the page counts them */
    int speech, music;      /* and its two switches */
    int cheat;              /* the option word of the words typed (0x1d270) */
    int line[8];            /* each page's line (0x1fb04) */
} s1_menu_memory;

/* what Screamer keeps between its parts */
typedef struct s1_kept {
    s1_race_order order;    /* the menu's order */
    int back;               /* that order's race was left for the menu, which has not looked yet */
    s1_race_result result;  /* and what it left */
    s1_menu_memory menu;
    s1_link link;           /* the network game: the list, and the race with the others */
    int script_at;          /* a test's script (OS_MENU_KEYS): where it is */
} s1_kept;

s1_kept *s1_kept_get(void);         /* never NULL */

/* The order of the race in hand: the menu's while it is in force, else the one the options
   make (made once a part).  Never NULL. */
const s1_race_order *s1_race_order_now(void);

/* the order a race without the menu gets: each option, or the value the race has without it */
void s1_race_order_from_options(s1_race_order *order);

/* THE PICTURE'S TWO TURNS as the launcher's options have them (OS_MIRROR, OS_UPDOWN; off: not
   given), as bits of the option word: the game's own MIRRO and UPDOW, 0x10 and 0x20.  A race
   has them with its typed words; a replay is run by the word it was recorded with. */
int s1_race_order_turns(void);

/* the menu's order (or the intro's), in force from here */
void s1_race_order_give(const s1_race_order *order);

/* its race was left for the menu: no longer in force, and what the menu will ask about it */
void s1_race_order_done(const s1_race_result *result);

/* the menu's order is no longer in force: the game is stopped */
void s1_race_order_end(void);

struct os_state;
void s1_race_order_state_list(struct os_state *io);   /* the order's part of Screamer's state (engine/state.h) */

#endif
