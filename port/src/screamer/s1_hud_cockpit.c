/*
 * s1_hud_cockpit.c - Screamer's dashboard and the cockpit picture.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/art.h"
#include "common/picture.h"
#include "screamer/s1_hud_cockpit.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"

/*
 * The dashboard: COCKnn{A,B}{L,H}.PKC in GAME.DAT (L = 320x200).  A .PKC is a
 * run of int32s: a NEGATIVE number skips that many pixels (see-through), a
 * positive one is followed by that many pixels to copy.  Pixels are palette
 * indices, in the track's palette.
 */
static int32_t g_cockpit[FB_MAXW * FB_MAXH];
static int     g_have_cockpit;

void s1_cockpit_load(int model, int livery)
{
    char file[128];
    snprintf(file, sizeof file, "build/dec/GAME/COCK%02d%cL.PKC", model, livery ? 'B' : 'A');
    g_have_cockpit = pkc_load(file, g_cockpit);
}

void s1_cockpit_draw(void)
{
    if (!g_have_cockpit) return;
    pkc_draw(g_cockpit);
}

/* ------------------------------------------------------------ the dashboard */

/*
 * NEEDLES AND GEAR LAMP (0x236dc..0x237ee, needle 0x2390c).
 *
 * Where they go is in CARS.DTR, one COCKnn{L,H} section per car model:
 *     needle length, first gear-lamp sprite
 *     speedometer pivot x y, rev-counter pivot x y
 *     lamp position for N, 1, 2, 3, 4, 5, 6
 * The speed needle sits at  speed / max speed * 4.084 rad, the rev needle at
 * rpm / max rpm * 3.613 rad (and no further), each eased with stiffness 0x5a;
 * a needle is drawn at that angle less 2 radians, measured clockwise from
 * straight up, as three lines fanning from the pivot to one tip.
 *
 * The lamp is a sprite from GAMEL.SPR: the dashboard's first lamp + gear.
 */
int   g_dash[29];
int   g_have_dash;
float g_needle_speed, g_needle_rpm;

void s1_dash_load(int model)
{
    char want[16];
    snprintf(want, sizeof want, "COCK%02d%c", model, g_s == 2 ? 'H' : 'L');
    g_have_dash = 0;
    FILE *f = fopen("build/dec/GEN/CARS.DTR", "r");
    if (!f) return;
    char line[256];
    int in = 0, n = 0;
    while (fgets(line, sizeof line, f) && n < 29) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, want, strlen(want))) in = 1; continue; }
        if (!strncmp(p, "END_LIST", 8)) break;
        for (char *tok = strtok(p, " \t\r\n"); tok && n < 29; tok = strtok(NULL, " \t\r\n")) {
            if (tok[0] == '*') break;
            if (tok[0] == 'd') g_dash[n++] = atoi(tok + 1);
        }
    }
    fclose(f);
    g_have_dash = (n == 29);
}

/* one 1/50 s step of the needles' easing */
void s1_dash_step(void)
{
    const s1_car_state *c = &g_pc;
    float k = s1_drive_damp(0x5a);
    float ws = c->speed / c->spec.maxspd * 4.0840706f;
    /* the rev counter's sweep: 3.613 rad on a dashboard, pi on the outside
       views' instrument (0x2367c, modes 1 and 2) */
    float full = g_views[g_view].cockpit ? 3.6128317f : 3.1415927f;
    float wr = c->rpm / c->spec.maxrpm * full;
    if (wr > full) wr = full;
    g_needle_speed = ws + (g_needle_speed - ws) * k;
    g_needle_rpm   = wr + (g_needle_rpm - wr) * k;
}
