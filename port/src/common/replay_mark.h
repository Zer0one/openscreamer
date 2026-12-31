/* replay_mark.h - what the port writes after a replay's last frame
 *
 * Screamer 2 and Rally run a replay and a ghost again from the race's controls, so the race has to
 * be driven by the rules it was driven by.  The one rule a player can choose is the damaged car's fix
 * (host/settings.h).  The games' own files have no place for it, and they are read by the number of
 * frames their beginning says: a race driven with the fix has these eight bytes after the last
 * frame, one without it is the game's file to the byte, as those made before there was a fix.
 */
#ifndef OPENSCREAMER_REPLAY_MARK_H
#define OPENSCREAMER_REPLAY_MARK_H

#include <stdio.h>
#include <string.h>

#define REPLAY_MARK "OSCARFIX"
enum { REPLAY_MARK_SIZE = 8 };

/* the file stands after its last frame, in both; 0: it could not be written */
static inline int replay_mark_write(FILE *f, int car_fix)
{
    return !car_fix || fwrite(REPLAY_MARK, 1, REPLAY_MARK_SIZE, f) == REPLAY_MARK_SIZE;
}
static inline int replay_mark_read(FILE *f)
{
    char mark[REPLAY_MARK_SIZE];
    return fread(mark, 1, sizeof mark, f) == sizeof mark && !memcmp(mark, REPLAY_MARK, sizeof mark);
}

#endif
