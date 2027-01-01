/*
 * s2_link.h - Screamer 2's network game: what the original has of its IPX driver (0xb59f0 ..
 * 0xb67d5), on whatever way to the others the host has (host/link.h), and the exchange a frame
 * of its race (0x31c40).  The pages and what they say are the game's own routines, in its block
 * (s2_routines.h: 0x368e2 what a player says, 0x371fd the list, 0x37b41 the exchange of a page).
 *
 * EVERY MACHINE DRIVES THE WHOLE RACE.  Nothing of a race is sent but each player's controls and
 * the time the frame lasts; every machine has every packet of a frame before it drives that
 * frame, so all of them drive the same race.
 *
 * NOBODY IS WAITED FOR INSIDE THE GAME.  An exchange answers S2_LINK_WAIT when packets are still
 * missing: the caller shows its picture again and asks at the next one.
 *
 * It is kept between the parts (os_slot 14): the menu opens it, the race goes on with it.
 */
#ifndef OPENSCREAMER_S2_LINK_H
#define OPENSCREAMER_S2_LINK_H

#include <stddef.h>
#include <stdint.h>

enum { S2_LINK_PLAYERS = 4, S2_LINK_NODES = 8 };      /* who can play; whom the driver can hold (0xb66e0's first word) */
enum { S2_LINK_ADDRESS = 16, S2_LINK_RECORD = 0xd8 }; /* an address, and what a player says in the menu, as long as the game's */
/* the packets, by the numbers the original gives them */
enum { S2_LINK_ENTER = 0x2468, S2_LINK_PAGE = 0xdef0, S2_LINK_HELLO = 0x1234, S2_LINK_BYE = 0x5678, S2_LINK_START = 0x9abc,
       S2_LINK_RACE_BEGIN = 0x4321, S2_LINK_RACE_FRAME = 0x7531, S2_LINK_RACE_END = 0x8765 };
enum { S2_LINK_WAIT, S2_LINK_DONE };
enum { S2_LINK_FIXED = 0x46495830, S2_LINK_NETWORK = 1, S2_LINK_CAR = 2, S2_LINK_SLOW = 4, S2_LINK_FAST = 8 };     /* the START's word (+0x48, nought in the original):
                                                         and which faults are corrected, the network game's, the damaged car's; the race's pace, 20 or 40 */

/* what a player says at a frame of the race (0x30 bytes, a car's +0xc90) */
typedef struct {
    int32_t unused, step, number;
    float every, raw;                                 /* the frame's time: the routines' (0x133350) and the clock's (0x133354) */
    int32_t control[6];
    int32_t tag;
} s2_link_words;

typedef struct {
    int open;
    int fixes;                                        /* the original's faults are corrected: as whoever started has it */
    int car_fix;                                      /* ... and the damaged car's (host/settings.h) */
    int physics;                                      /* the race's frames a second (host/settings.h, screamer2_physics): so too */
    uint8_t own[S2_LINK_ADDRESS];
    int nodes, me;                                    /* by their addresses: the first leads */
    uint8_t node[S2_LINK_NODES][S2_LINK_ADDRESS];
    /* the race */
    int players;
    s2_link_words now[S2_LINK_PLAYERS], before;
    int32_t step;
    int busy, retries;
    uint32_t since;                                   /* the last sending, in hundredths */
    unsigned here, gone;                              /* a bit a player: heard at this step; not in the race any more */
    unsigned resent;                                  /* how often something was sent again: for the log */
    int over;                                         /* everyone has come in or left */
    float wait;                                       /* a championship's: when its board may be left (0x133374) */
    int taken, place[S2_LINK_PLAYERS];                /* ... and how it ended, `taken` when the first one leaves the board */
    float time[S2_LINK_PLAYERS];
} s2_link;

s2_link *s2_link_now(void);                           /* never NULL */
uint32_t s2_link_word(void);                          /* the START's word of the game in hand */
void s2_link_word_take(uint32_t word);                /* ... and the choices out of the one that came */

/* the driver's routines, by the original's numbers */
int  s2_link_open(void);                              /* 0xb66e0: 0 done, 1 there is no network */
void s2_link_close(void);                             /* 0xb5ae0 */
void s2_link_sort(void);                              /* 0xb5b17 */
void s2_link_address(uint8_t to[S2_LINK_ADDRESS]);    /* 0xb5bc4: this machine's */
int  s2_link_add(const uint8_t *address);             /* 0xb5bdf: 0 added, 1 known, 2 there is no room */
void s2_link_remove(int node);                        /* 0xb5c63 */
int  s2_link_find(const uint8_t *address);            /* 0xb5ca0: -1 not known */
int  s2_link_adopt(const uint8_t (*address)[S2_LINK_ADDRESS], int count);   /* the players a START names are all of them; 0: this machine is not one */
int  s2_link_receive(uint8_t *record);                /* 0xb5d84 with 0xb68c5: the oldest word of the menu's; 0 there is none */
void s2_link_send(const void *bytes, size_t size, int node);   /* 0xb5e08: 9 to everybody */

/* The race: before its first frame; a frame's words of all, in now[] (S2_LINK_DONE); `retries`:
 * how often a silent player is written to before the others go on without. */
void s2_link_race_begin(int players);
int  s2_link_race(int tag, int retries, const s2_link_words *mine);
const s2_link_words *s2_link_lead(void);              /* whose time counts: the first one still in */

#endif
