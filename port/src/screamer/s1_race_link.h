/*
 * s1_race_link.h - a race of the network game: see s1_race_link.c
 */
#ifndef OPENSCREAMER_S1_RACE_LINK_H
#define OPENSCREAMER_S1_RACE_LINK_H

#include "screamer/s1_link.h"
#include "screamer/s1_race_order.h"

int  s1_race_linked(void);                  /* the race in hand is the network game's */
int  s1_race_link_place(void);              /* this player's place on the grid, 0 the first: also his number in the list */
int  s1_race_link_car(int k);               /* the car (a row of CARS.DTR) of the one shown as opponent k */

/* a picture of the race: before its steps, and after them */
int  s1_race_link_ready(void);              /* 0: a record is still missing, and the picture is to be shown again */
int  s1_race_link_physics(void);            /* the steps a second, as whoever started the game has them (host/settings.h) */
int  s1_race_link_early(void);              /* the records go as soon as they are known; 0: as the original has it, */
void s1_race_link_say(void);
int  s1_race_link_meet(void);               /* ... sent and waited for in the middle of a step: 0, ask again */

/* a step of it */
void s1_race_link_step(int last);           /* one begins; `last`: the picture's last */
void s1_race_link_others(void);             /* the others' cars as they were told, the places and the shared clock */
int  s1_race_link_touching(void);           /* it is the step whose touches count */
const s1_link_car *s1_race_link_other(int k);       /* what opponent k's player told; NULL: he is not in the race */
void s1_race_link_touched(unsigned who, float x, float y);  /* whom this player's car found itself touching, and its push */

int  s1_race_link_robot_leaves(void);       /* a test, OS_ROBOT=1,<n>: the robot presses ESC at the nth exchange */
int  s1_race_link_over(void);               /* nobody is on his way any more */
/* The race is left: the table of those who came in, if this player did, and the line let go */
void s1_race_link_leave(s1_race_result *result);

struct os_state;
void s1_race_link_state_list(struct os_state *io);

#endif
