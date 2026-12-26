/* s2_save.h - Screamer 2's championship and the cars' set-ups as files: see s2_save.c */
#ifndef OPENSCREAMER_S2_SAVE_H
#define OPENSCREAMER_S2_SAVE_H

#include "screamer2/s2_sim.h"

/*
 * SCREAMER 2'S MENU, FOR NOW (the port's own: the game's is a 3D scene with its own code,
 * not read yet).  A plain list in the game's race font over the chosen track's palette:
 * the track, the car, the conditions, the opponents' level, the laps; ENTER starts the
 * race, ESC leaves.  What is chosen is handed to the race the way the test switches are
 * (OS_TRACK, OS_CAR, OS_COND, OS_DIFF, OS_LAPS), which also keeps it for the next time
 * round.  The words are the game's (LOCAL/STRINGS.TXT) where it has them.
 * Returns the track, or 0 to leave.
 */
/*
 * THE CHAMPIONSHIP, the port's side (the game's: s2_sim.c).  What is being driven is kept
 * in a slot that outlives the port's parts; what has been WON -- the leagues and tracks
 * opened, the teams that have their fifth car -- in openscreamer.s2champ.  As the game
 * starts: league 1 only, the first three tracks of the menu's order (0x128a14 + 3 of
 * them: one more for each of the first three leagues won, the seventh when league 4 has
 * been won with all four teams).  OS_UNLOCK=1 opens everything.
 */
typedef struct {
    int on, league, race, left, team, model, report, nres;
    unsigned number;
    int points[4];
    s2_result res[4];
    int open_league, open_tracks, fifth[4];
} s2_champ_t;

extern int g_s2_setup[4][4][4][6];

int s2_champ_kept(s2_result *r);
s2_champ_t *s2_champ(void);
void s2_champ_save(const s2_champ_t *c);
int s2_open_all(void);
void s2_setups_load(void);
void s2_setups_save(void);

struct os_state;
void s2_champ_state_list(struct os_state *io);     /* the championship as kept between the parts */

#endif
