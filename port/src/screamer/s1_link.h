/*
 * s1_link.h - Screamer's network game as STARTL has it over IPX, on whatever way to the others the
 * host has (host/link.h): the list of who is there, the choice of the track, the exchange a
 * picture of the race.
 *
 * EVERYBODY DRIVES HIS OWN CAR ON HIS OWN MACHINE (unlike the two sequels, where every machine
 * drives the whole race): what goes round is where each one's car stands and how it looks.  The
 * others' cars are shown as they were told, and each machine finds for itself whom its own car
 * touches (s1_race_link.c).
 *
 * NOBODY IS WAITED FOR INSIDE THE GAME.  An exchange answers S1_LINK_WAIT when a record is still
 * missing: the caller shows its picture again and asks at the next one.
 */
#ifndef OPENSCREAMER_S1_LINK_H
#define OPENSCREAMER_S1_LINK_H

#include <stdint.h>

enum { S1_LINK_PLAYERS = 8 };
/* the words of the menu, by the numbers the original gives them */
enum { S1_LINK_HERE = 0, S1_LINK_BYE = 1, S1_LINK_START = 2, S1_LINK_TRACK = 3, S1_LINK_GO = 4, S1_LINK_CHOOSER = 0x8844 };
/* what an exchange answers */
enum { S1_LINK_WAIT, S1_LINK_DONE, S1_LINK_LEFT };
/* s1_link_car.flags: the low bits are the players this one's car touches, a bit each */
enum { S1_LINK_CRASHED = 0x10000, S1_LINK_FINISHED = 0x20000, S1_LINK_STANDS = 0x40000 };      /* STANDS: over the CD player (the port's) */

/* what a player says in the menu (0x2dc64); whole numbers, little-endian */
typedef struct s1_link_word {
    int32_t  type;
    int32_t  car, track;                    /* ... S1_LINK_CHOOSER: `track` is who chooses, by the list */
    int32_t  difficulty, laps, cheat;       /* the order's own (s1_race_order.h) */
    int32_t  fixes;                         /* the rules of the game that is started: s1_link.fixes */
    int32_t  physics;                       /* ... and s1_link.physics */
    int32_t  count;                         /* the players this one sees */
    uint32_t who[S1_LINK_PLAYERS];
    char     name[4];
} s1_link_word;

/* ... and at a picture of the race (0x1ecf4) */
typedef struct s1_link_car {
    int32_t step;
    int32_t flags, look, env;               /* `look`: paint, brake lights, slow (scene_object.phase) */
    int32_t laps, place;
    float   progress, time;
    float   push_x, push_y;                 /* which way it was pushed by its last touch */
    float   x, y, z, pitch, yaw, roll;      /* the car as it is drawn */
    float   shadow, shadow_pitch, shadow_roll;
} s1_link_car;

typedef struct s1_link {
    int open;                               /* the line is taken: the list, the choice of the track or the race */
    int fixes;                              /* the original's faults are corrected: as whoever started has it */
    int physics;                            /* the race's steps a second (host/settings.h, screamer_physics): so too */
    int started;                            /* the list is closed */
    int me, players;
    uint32_t who[S1_LINK_PLAYERS];
    s1_link_word player[S1_LINK_PLAYERS];
    int chosen;                             /* it has been drawn who chooses the track, */
    uint32_t chooser;                       /* the machine's number, */
    uint32_t heard;                         /* and when a word of the draw or of the choice last came, in hundredths */
    s1_link_word race;                      /* the race that was chosen */
    int racing;
    int busy; uint32_t since;               /* an exchange has begun; its last sending, in hundredths */
    s1_link_car now[S1_LINK_PLAYERS], before;
    int32_t step; int retries;
    unsigned here, gone, finished;          /* a bit a player: heard at this step; not there any more; at the end */
    unsigned resent;                        /* how often something was sent again: for the log */
} s1_link;

int  s1_link_open(s1_link *);               /* 0: there is no network */
void s1_link_leave(s1_link *, int say);     /* the line is let go; `say`: and the others are told */

/* The list, a picture's worth of it.  S1_LINK_DONE: somebody started; S1_LINK_LEFT: there is no room,
   the others are choosing already, or the line is gone. */
int  s1_link_lobby(s1_link *, const s1_link_word *mine);
void s1_link_start(s1_link *, const s1_link_word *mine, int fixes, int physics);
/* The track is chosen by one of them, drawn by lot: a picture's worth of it, with this player's
   cursor.  S1_LINK_DONE: the race of `race` begins; S1_LINK_LEFT: there will be none. */
int  s1_link_choose(s1_link *, const s1_link_word *mine);
int  s1_link_chooses(const s1_link *);      /* it is this player who chooses */
const s1_link_word *s1_link_chooser(const s1_link *);        /* ... or this one; NULL: not drawn yet */
void s1_link_go(s1_link *, const s1_link_word *mine);        /* he has chosen */

/* The race.  `retries`: how often a silent player is written to before the others go on without
   (in `gone`).  Whoever is at the end is not waited for, and waits for those who are not. */
void s1_link_race_begin(s1_link *);
int  s1_link_race(s1_link *, int retries, const s1_link_car *mine);
/* ... this player's record alone, ahead of the picture it is for; s1_link_race then takes the others' */
void s1_link_race_say(s1_link *, const s1_link_car *mine);

#endif
