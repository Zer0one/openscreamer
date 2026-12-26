/*
 * s2_save.c - Screamer 2's championship and the cars' set-ups as files.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/state.h"
#include "host/port.h"
#include "screamer2/s2_save.h"
#include "screamer2/s2_sim.h"

/* a replay's end shows the race's own places (0x47e75: kept as its ENTER was taken, 0x132384) */
int s2_champ_kept(s2_result *r)
{
    const s2_champ_t *c = s2_champ();
    if (!c || !c->report) return 0;
    memcpy(r, c->res, sizeof c->res);
    return c->nres;
}

s2_champ_t *s2_champ(void)
{
    s2_champ_t *c = os_slot(7);
    if (!c) {
        c = os_keep_calloc(1, sizeof *c);                  /* (not calloc: a change of part frees that) */
        if (!c) return NULL;
        FILE *f = os_fopen("openscreamer.s2champ", "r");
        if (f) {
            if (fscanf(f, "league %d tracks %d fifth %d %d %d %d", &c->open_league, &c->open_tracks, &c->fifth[0], &c->fifth[1], &c->fifth[2], &c->fifth[3]) != 6)
                c->open_league = c->open_tracks = c->fifth[0] = c->fifth[1] = c->fifth[2] = c->fifth[3] = 0;
            fclose(f);
        }
        if (c->open_league < 0 || c->open_league > 3) c->open_league = 0;
        if (c->open_tracks < 0 || c->open_tracks > 4) c->open_tracks = 0;
        os_slot_set(7, c);
    }
    return c;
}
void s2_champ_save(const s2_champ_t *c)
{
    FILE *f = os_fopen("openscreamer.s2champ", "w");
    if (!f) return;
    fprintf(f, "league %d tracks %d fifth %d %d %d %d\n", c->open_league, c->open_tracks, c->fifth[0], c->fifth[1], c->fifth[2], c->fifth[3]);
    fclose(f);
}
int s2_open_all(void) { return getenv("OS_UNLOCK") && atoi(getenv("OS_UNLOCK")); }

/*
 * A CAR'S SET-UPS (0x128aa4: for each team, each of its first four cars, four set-ups of six
 * numbers; 0x32d53 starts them all as 2 2 0 2 2 2).  The car screen (0x3d234) offers
 * Standard -- every car 2 2 -1 2 2 2, -1 = the track's own tyres -- or Custom 1-4 in the
 * championship, time attack and its free run (not arcade, not the fifth car); CUSTOMIZE
 * (0x3e161) sets one: HANDLING, BRAKES, TIRE TYPE (A - Dry, B - Wet, C - Snow), TIRE
 * PRESSURE, FRONT and REAR SUSPENSIONS, five steps each but the tyres' three, then SAVE or
 * EXIT.  The items are the numbers 0, 5, 2, 1, 3, 4 of the six.  The game keeps them in its
 * settings file; the port in openscreamer.s2setup.  (The port's plain page, not the game's
 * 3D one with the car turning.)
 */
int g_s2_setup[4][4][4][6];
void s2_setups_load(void)
{
    for (int t = 0; t < 4; t++) for (int c = 0; c < 4; c++) for (int u = 0; u < 4; u++) {
        static const int first[6] = { 2, 2, 0, 2, 2, 2 };
        memcpy(g_s2_setup[t][c][u], first, sizeof first);
    }
    FILE *f = os_fopen("openscreamer.s2setup", "r");
    if (!f) return;
    for (int t = 0; t < 4; t++) for (int c = 0; c < 4; c++) for (int u = 0; u < 4; u++) {
        int six[6];
        if (fscanf(f, "%d %d %d %d %d %d", &six[0], &six[1], &six[2], &six[3], &six[4], &six[5]) != 6) { fclose(f); return; }
        for (int k = 0; k < 6; k++) if (six[k] < 0 || six[k] > (k == 2 ? 2 : 4)) six[k] = k == 2 ? 0 : 2;
        memcpy(g_s2_setup[t][c][u], six, sizeof six);
    }
    fclose(f);
}
void s2_setups_save(void)
{
    FILE *f = os_fopen("openscreamer.s2setup", "w");
    if (!f) return;
    for (int t = 0; t < 4; t++) for (int c = 0; c < 4; c++) for (int u = 0; u < 4; u++) {
        const int *six = g_s2_setup[t][c][u];
        fprintf(f, "%d %d %d %d %d %d\n", six[0], six[1], six[2], six[3], six[4], six[5]);
    }
    fclose(f);
}

/* THE CHAMPIONSHIP'S STATE (engine/state.h): the league being driven and what was won, as kept
   between the parts (os_slot 7) -- there or not yet read from its file */
void s2_champ_state_list(os_state *io)
{
    s2_slot_state(io, 7, sizeof (s2_champ_t));
}
