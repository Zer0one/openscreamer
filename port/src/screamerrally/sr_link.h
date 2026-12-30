/*
 * sr_link.h - Rally's network game as STARTL has it over IPX, on whatever way to the others the
 * host has (host/link.h): the list of who is there, the exchange a picture of its menu, the
 * exchange a frame of its race.
 *
 * EVERY MACHINE DRIVES THE WHOLE RACE.  Nothing of a race is sent but each player's controls and
 * the time the frame lasts; every machine has every packet of a frame before it drives that
 * frame, so all of them drive the same race.  The menu goes the same way: each player's choices
 * at each picture, and on a page they share the leader's keys for all.
 *
 * NOBODY IS WAITED FOR INSIDE THE GAME.  An exchange answers SR_LINK_WAIT when packets are still
 * missing: the caller shows its picture again and asks at the next one, with the same words.
 */
#ifndef OPENSCREAMER_SR_LINK_H
#define OPENSCREAMER_SR_LINK_H

#include <stdint.h>
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim.h"

enum { SR_LINK_PLAYERS=6 };
/* the packets, by the numbers the original gives them */
enum { SR_LINK_ENTER=0x2468,SR_LINK_PAGE=0xdef0,SR_LINK_HELLO=0x1234,SR_LINK_BYE=0x5678,SR_LINK_START=0x9abc,
       SR_LINK_RACE_BEGIN=0x4321,SR_LINK_RACE_FRAME=0x7531,SR_LINK_RACE_END=0x8765 };
/* the pages, as they are named in them */
enum { SR_MEET_MODE=0x3344,SR_MEET_CIRCUIT=0x1122,SR_MEET_CIRCUIT_KEYS=0x5566,SR_MEET_SELECTOR=0x1234,SR_MEET_CAR=0x3456,
       SR_MEET_LEAGUES=0x4287,SR_MEET_LEAGUES_KEYS=0x2266,SR_MEET_ROUND=0x2457,SR_MEET_ROUND_KEYS=0x7137,SR_MEET_GARAGE=0x12bb };
/* what an exchange answers */
enum { SR_LINK_WAIT,SR_LINK_DONE,SR_LINK_LEFT };

/* what a player says in the menu (STARTL's block of 0xf8 bytes); whole numbers, little-endian */
typedef struct {
 int32_t tag,sequence,page;
 int32_t model,team,open_circuits,laps,automatic,steering,ready;
 sr_car_setup setup;
 int32_t key,difficulty,opponents;
 int32_t count;uint32_t who[SR_LINK_PLAYERS];      /* the players this one sees */
 char name[4];
 int32_t fixes;                                    /* the rules of the game that is started: sr_link.fixes */
 int32_t thirty;                                   /* ... and sr_link.thirty */
} sr_link_player;
/* ... and at a frame of the race (0x34 bytes) */
typedef struct {
 int32_t tag,step,frames,ticks;
 float accelerator,brake,steer;
 int32_t up,down,analog,kind;
} sr_link_controls;

/* THE CHAMPIONSHIP the linked drive.  It is nobody's own: each player's one stays as it is in the
 * profile, and this one is over when the line is let go.  Every machine makes it for itself, out
 * of what all of them have. */
typedef struct {
 sr_championship now;                              /* (its cars, team and choice are not used) */
 int count;                                        /* how many the standings have */
 int slot[SR_ENTRANTS];                            /* each one's place on the grid of the race to come */
 char name[SR_ENTRANTS][4];
 int over;float wait;                              /* the race: everyone has come in or left; when its board may be left */
 int place[SR_ENTRANTS],taken;                     /* ... and how it ended, `taken` when the first one leaves the board */
} sr_link_league;

typedef struct {
 int open;                                         /* the line is taken: in the list, a page or a race */
 int fixes;                                        /* the original's faults are corrected: as whoever started has it */
 int thirty;                                       /* the cars are those of thirty pictures a second (host/settings.h): so too */
 int started;                                      /* the list is closed, and the pages are shared */
 int me,players;                                   /* the leader is number 0 */
 uint32_t who[SR_LINK_PLAYERS];
 sr_link_player player[SR_LINK_PLAYERS],last;      /* ... `last`: this player's words of the exchange before */
 int32_t sequence;
 int busy;uint32_t since;                          /* an exchange has begun; its last sending, in hundredths */
 int racing;                                       /* a race of all these players is in hand */
 sr_link_controls now[SR_LINK_PLAYERS],before;
 int32_t step;int retries;
 unsigned here,gone;                               /* a bit a player: heard at this step; not in the race any more */
 int championship;sr_link_league league;           /* ... or 0: a single race */
 unsigned resent;                                  /* how often something was sent again: for the log */
} sr_link;

int  sr_link_open(sr_link *);                      /* 0: there is no network */
void sr_link_leave(sr_link *);                     /* the others are told, and the line is let go */
/* The list, a picture's worth of it, with this player's own words.  SR_LINK_DONE: somebody
 * started; SR_LINK_LEFT: there is no room, or the line is gone. */
int  sr_link_lobby(sr_link *,const sr_link_player *mine);
void sr_link_start(sr_link *,const sr_link_player *mine,int fixes,int thirty);
/* All the players on this page at this picture, each with its words in player[] */
int  sr_link_meet(sr_link *,int tag,int page,const sr_link_player *mine);
/* The race: before its first frame; a frame's controls of all, in now[]; `retries`: how often a
 * silent player is written to before the others go on without (in `gone`). */
void sr_link_race_begin(sr_link *);
int  sr_link_race(sr_link *,int tag,int retries,const sr_link_controls *mine);
/* ... this player's word alone, ahead of the frame it is for; sr_link_race then takes the others' */
void sr_link_race_say(sr_link *,int tag,const sr_link_controls *mine);
unsigned sr_link_ticks(const sr_link *);           /* how long this frame lasts: the first player's word that is still in */
/* The race all have agreed on in the menu: the cars of the grid by their order in the list */
int  sr_link_roster(const sr_link *,int models[SR_ENTRANTS]);

/* A championship of the league the leader has chosen; the weather of its race to come, `state`
 * set as the original's random numbers are for it. */
void sr_link_league_start(sr_link *,int league);
int  sr_link_league_weather(const sr_link *,uint32_t *state);
/* A race of it is over, by the places taken, 1 the first; `left`: who is gone without having come
 * in, a bit a player.  0: there is no championship any more, one alone being left. */
void sr_link_league_begin(sr_link *);
/* ... a frame of it: who has come in and who is gone, a bit a player.  1: it is over for this
 * machine, being the last there. */
int  sr_link_league_frame(sr_link *,unsigned finished,unsigned gone,float step);
void sr_link_league_places(sr_link *,const int place[SR_ENTRANTS]);
int  sr_link_league_result(sr_link *,int count,unsigned left);
int  sr_link_league_rank(const sr_link *,int entrant);    /* 0: the first of the standings */

#endif
