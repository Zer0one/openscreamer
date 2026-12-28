/*
 * s2_race_order.h - the order for a race: what Screamer 2's menus tell its race, and what a
 * race started without a menu is told by the options.
 *
 * The three games have such a type each (s1_race_order, s2_race_order, sr_race_order), with
 * the same name for the same thing: track, car, team, condition, difficulty, laps, mode,
 * automatic, setup; entrants, replay, from_menu.  What a mode or a level means stays each game's
 * own.  Screamer 2's replays are the race part's own business and need no word here.
 *
 * TWO MENUS GIVE IT.  The game's own menu (s2_menu.h, s2_menu_race) says what its race record
 * has, as 0x339e7 made it; the rest of that record -- damage, detail, volumes, the garage's
 * set-ups -- the race takes whole from the menu's kept block, as before (s2_sim.c,
 * s2_menu_race_record).  The port's plain menu (s2_menu_plain.c) says its lines.
 *
 * TWO PLAYERS.  The game's race for two on one screen (mode 0x40: two cars and no others): the
 * order has both players' places, and the game's menu fills the second from its record's second
 * entry when the mode says so.  The race reads both (s2_race.c, s2_sim.c).
 *
 * WHERE IT IS.  The menu's order is kept between the parts (os_slot 11).  It is in force while
 * `from_menu` is set: from the menu's leaving for the race until the race is left for the
 * menu, or the game is stopped.  RACE AGAIN starts the race's part once more under the same
 * order.  Nothing of it is written to the options: what Screamer 2's menus chose is not
 * another game's, and no other game's choice is Screamer 2's.
 *
 * WITHOUT A MENU (OS_NOMENU, the tests' switches, no screen) the race makes its order from the
 * options: OS_TRACK, OS_COND, OS_DIFF, OS_LAPS, OS_S2GAME, OS_S2LEAGUE, OS_S2SEED, OS_S2GHOST,
 * OS_TEAM, OS_CAR, OS_S2AUTO, OS_S2NAME, OS_S2SETUP, each with the value the race had without
 * it (and OS_S2SETUPNO, the plain menu's set-up line).  A switch therefore sets what a race without a menu does; in a race from a menu the
 * menu's choice stands.  (OS_S2CARS, OS_S2MODE and OS_S2MTESTLAPS are tests' switches of their
 * own and stay where they are read.)
 */
#ifndef OPENSCREAMER_S2_RACE_ORDER_H
#define OPENSCREAMER_S2_RACE_ORDER_H

#define S2_ORDER_PLAYERS 2
#define S2_ORDER_CARS 4

typedef struct s2_race_player {
    int team;               /* 0..3: Condor, Angels, Wasp, Zeus */
    int car;                /* the team's model, 0..4 (the fifth is the championship's prize) */
    int automatic;          /* the gearbox by itself */
    char name[4];           /* three letters; empty = the name the settings have */
    int setup;              /* which of the garage's set-ups: 0 the standard one, 1..4 Custom n */
    int setup_given;        /* and its six values, when it is not the standard one (time attack, free
                               run, championship) */
    int setup_values[6];
} s2_race_player;

typedef struct s2_race_order {
    int track;              /* 1..7 */
    int condition;          /* 0 by day, 1 night, 2 fog */
    int difficulty;         /* 0 pro, 1 normal, 2 rookie */
    int laps;
    int mode;               /* 1 arcade, 2 championship, 4 time attack, 8 free run, 0x40 two players,
                               0x80 the attract race (the low byte of 0x130d10) */
    int league;             /* championship: which, 0..3 */
    int seed_given;         /* a league's race: the random numbers as the draw of its weather left them */
    unsigned seed;
    int ghost;              /* time attack: the best race's car on the road */
    int players;            /* 1, or 2 with mode 0x40 */
    s2_race_player player[S2_ORDER_PLAYERS];
    int entrants;           /* the cars as the game's menu lists them, 0 = the race's own grid (the player's
                               team and car, then the next teams and cars round) */
    struct { int team, car; } entrant[S2_ORDER_CARS];
    int linked;             /* a network game (s2_link.h): how many play in it, 0 none.  player[0] is this machine's */
    int me;                 /* ... and which of the cars is his */
    int own_menu;           /* the game's own menu gave it: the race's results go back to its block */
    int from_menu;          /* a menu gave it and comes next when the race is left */
} s2_race_order;

/* The order of the race in hand: the menu's while it is in force, else the one the options
   make (made once a part).  Never NULL. */
const s2_race_order *s2_race_order_now(void);

/* the order a race without a menu gets: each option, or the value the race has without it */
void s2_race_order_from_options(s2_race_order *order);

/* the order a menu gave last, in force or not; NULL: none has been given.  The plain menu's
   lines start from it: that is how the menu remembers them. */
const s2_race_order *s2_race_order_last(void);

/* a menu's order, in force from here */
void s2_race_order_give(const s2_race_order *order);

/* its race was left for the menu: no longer in force */
void s2_race_order_done(void);

/* the menu's order is no longer in force: the game is stopped */
void s2_race_order_end(void);

struct os_state;
void s2_race_order_kept_state_list(struct os_state *io);    /* the order kept between the parts */
void s2_race_order_state_list(struct os_state *io);         /* the part's own copy */

#endif
