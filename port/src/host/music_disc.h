/*
 * music_disc.h - THE DRIVE, for the music alone: the player may put an audio CD of their own in it,
 * and the three games play its tracks for theirs.
 *
 * The game's files are read from what was loaded (host/port.c) and from nothing else, whatever
 * lies here: no game asks for its disc again.  What may lie in the drive:
 *
 *   OS_DRIVE_OWN      what the game was loaded with: the image's own tracks, or those that came
 *                     with an archive or a folder.  So it is at every load
 *   OS_DRIVE_OTHER    a disc image the player put in, .cue or .chd, with or without audio tracks
 *   OS_DRIVE_NOTHING  no disc, or the tray is open: no track of any disc
 *
 * One code for the program with a window, whose way in is the eject button of the games' CD player
 * (os_drive_eject), and for the Libretro core, whose way in is the frontend's Disc Control
 * (host/libretro/disc.c).  Which of a disc's tracks a game's song is: common/cdaudio.c.
 *
 * THE DRIVE TAKES ITS TIME, as a PC's did: the drawer opens, the drawer closes, the disc comes up to
 * speed and its list of tracks is read.  Until then the drive is not ready, and that is all a game is told, as
 * MSCDEX told it (docs/ENGINE_ARCHITECTURE.md 3.12): no numbers, no music, and whatever words the game has for it.
 * The game goes on meanwhile.  The time is the game's own (session_frame), so that it stands still in a
 * frontend's menu and passes faster with fast forward.  A game that is loaded or begun again finds its disc
 * ready.  Who opens and closes the drawer sees that done at once (os_drive_tray_open): it is what was
 * asked of the drive, and the drive follows.
 *
 * The disc is no part of a saved state: it is the player's, and a state goes on with whichever lies there
 * now.  The drive's time is, for a state of the same disc, asked nothing since: running ahead reads one a picture.
 */
#ifndef OS_HOST_MUSIC_DISC_H
#define OS_HOST_MUSIC_DISC_H

#include <stdint.h>

enum { OS_DRIVE_OWN, OS_DRIVE_OTHER, OS_DRIVE_NOTHING };
enum { OS_DRIVE_READY, OS_DRIVE_OPENING, OS_DRIVE_OPEN, OS_DRIVE_CLOSING, OS_DRIVE_READING };

/* how long, in millionths of a second: a tray drive of 1995 to 1997, by our own judgement (the programs assume no time) */
enum { OS_DRIVE_OPENS = 2000000, OS_DRIVE_CLOSES = 2000000, OS_DRIVE_READS = 3000000 };

typedef struct os_drive {
    int      in;                /* OS_DRIVE_: what lies in the tray */
    int      open;              /* the tray was asked to open, and not to close since */
    int      doing;             /* OS_DRIVE_READY ..: where the drive is with that */
    int32_t  left;              /* and for how long still */
    int32_t  asked;             /* how often it was asked for something: a state of before is told by it */
    int      pick;              /* the eject button opened it: the player is asked for a disc once it is open */
    char     path[1024];        /* OTHER: the image */
    int      first, last;       /* its first and last track of sound; 0: it has none */
    uint32_t id;                /* and what tells it from another disc: made from its tracks' lengths */
} os_drive;

int         os_drive_disc(void);                    /* OS_DRIVE_: what the music may be read from; not ready: NOTHING */
const char *os_drive_tracks(int *first, int *last); /* OTHER: the image and its tracks of sound; else NULL */
uint32_t    os_drive_id(void);                      /* another number for another disc; 0: the game's own */

int  os_drive_look(const char *path, os_drive *found);      /* a .cue or a .chd that can be read? */
/* These three put a disc in the tray, which closes, or stays as it is (close 0) */
int  os_drive_put(const char *path, int close);     /* 0: it cannot be read, and nothing was changed.  The player is told of
                                           that, and of a disc without audio tracks */
void os_drive_own(int close);           /* the game's own disc */
void os_drive_empty(int close);         /* no disc: for a game loaded from a folder or an archive that is its own music */
void os_drive_tray(int open);           /* the tray alone: what lies in it stays */
int  os_drive_tray_open(void);
int  os_drive_doing(void);              /* OS_DRIVE_READY .. */
void os_drive_rest(void);               /* what was asked of it is done, without its time: a game loaded, or begun again */
void os_drive_time(uint32_t us);        /* a picture's time has passed */
struct os_state;
void os_drive_state_list(struct os_state *io);

/* The eject button of a game's CD player.  The tray opens, and once it is open the player picks a disc
   image in the system's window for it (os_drive_pick, which the CD player calls at every picture it
   shows); none picked, the tray stays open.  With the tray open it closes, on the game's own disc; while it
   closes or the disc is read the button does nothing.  A host without such a window (host_file_window):
   the tray opens and closes, as in the originals. */
void os_drive_eject(void);
void os_drive_pick(void);

#endif
