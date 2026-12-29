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
 * It is no part of a saved state: the disc in the drive is the player's, and a state goes on with
 * whichever lies there now.
 */
#ifndef OS_HOST_MUSIC_DISC_H
#define OS_HOST_MUSIC_DISC_H

#include <stdint.h>

enum { OS_DRIVE_OWN, OS_DRIVE_OTHER, OS_DRIVE_NOTHING };

typedef struct os_drive {
    int      in;                /* OS_DRIVE_: what lies in the tray */
    int      open;              /* the tray is open */
    char     path[1024];        /* OTHER: the image */
    int      first, last;       /* its first and last track of sound; 0: it has none */
    uint32_t id;                /* and what tells it from another disc: made from its tracks' lengths */
} os_drive;

int         os_drive_disc(void);                    /* OS_DRIVE_: what the music may be read from; the tray open: NOTHING */
const char *os_drive_tracks(int *first, int *last); /* OTHER: the image and its tracks of sound; else NULL */
uint32_t    os_drive_id(void);                      /* another number for another disc; 0: the game's own */

int  os_drive_look(const char *path, os_drive *found);      /* a .cue or a .chd that can be read? */
int  os_drive_put(const char *path);    /* in it goes, and the tray closes; 0: it cannot be read, and nothing was changed.  The player is told of
                                           that, and of a disc without audio tracks */
void os_drive_own(void);                /* the game's own disc in it, the tray closed */
void os_drive_empty(void);              /* no disc in it, the tray closed: for a game loaded from a folder or an archive that is its own music */
void os_drive_tray(int open);           /* the tray alone: what lies in it stays */
int  os_drive_tray_open(void);

/* The eject button of a game's CD player.  The tray opens, and the player picks a disc image in the
   system's window for it; none picked, the tray stays open.  With the tray open it closes, on the
   game's own disc.  A host without such a window (host_file_window): the tray opens and closes, as
   in the originals. */
void os_drive_eject(void);

#endif
