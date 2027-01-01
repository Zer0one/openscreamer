/* detail.h - DETAIL, one value for the three games, and how far its two highest draw: see detail.c */
#ifndef OPENSCREAMER_DETAIL_H
#define OPENSCREAMER_DETAIL_H

enum { DETAIL_LOW, DETAIL_MID, DETAIL_HIGH,     /* the games' own three: what they keep, and what a replay has */
       DETAIL_ULTRA, DETAIL_ULTRA_PLUS,         /* the port's: Ultra (Auto), Ultra+ (Aggressive) */
       DETAIL_LEVELS };

/* the games' own value of a level, 0 to 2 */
static inline int detail_own(int level) { return level > DETAIL_HIGH ? DETAIL_HIGH : level; }

/* THE PLAYER'S CHOICE: the launcher's DETAIL line (launcher.cfg), or the frontend's option.  For one run
   the switch OS_DETAIL=0..4. */
int  detail_level(void);
void detail_choose(int level);          /* chosen in a game's menu: kept, and the frontend told */
int  detail_in_menu(void);              /* 0: a frontend that cannot be told; the games' menus have no such line there */

/* THE LINE OF A GAME'S MENU.  detail_menu, at every picture of the menu: the level it shows -- what was
   chosen outside since, or here.  `stored` is what the game's own file has, looked at once: a value the
   player chose before there was one for the three games.  detail_menu_turn: the next one, chosen. */
int  detail_menu(int stored);
int  detail_menu_turn(int by, int one_ultra);
/* a race begins: the level it is drawn at, until the next one */
int  detail_race(void);

/* HOW FAR, for the scenery of Screamer 2 and Screamer Rally (detail.c) */
#define ULTRA_FAR 1.5f
enum { ULTRA_OFF, ULTRA_LISTS, ULTRA_WIDE };
extern int g_ultra, g_scenery_track;
#define ULTRA_REACH 2
void detail_scenery(int level, int track);      /* a race's; at the start of every other part: ULTRA_OFF */
void detail_except(unsigned char *squares);     /* of a map's 256 x 256, those Ultra leaves to the authors: 2 */

struct os_state;
void detail_state_list(struct os_state *io);

#endif
