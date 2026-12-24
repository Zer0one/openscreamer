/*
 * s2_menu_plain.c - the port's plain menu for Screamer 2.  Track and car, the set-up page, the
 * championship's report (OS_S2PLAINMENU=1).
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/keys.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
#include "common/materials.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_menu_plain.h"
#include "screamer2/s2_race_order.h"
#include "screamer2/s2_save.h"
#include "screamer2/s2_sim.h"

/*
 * THE ORDER for the race this menu starts.  The menu still writes what its lines say to the
 * options, as before every race of its own until the order, and reads them back when it comes
 * next: so far that is how it remembers them, and a league's later races are run by what the
 * first ENTER wrote.  The order is therefore made from the options as they stand, which also
 * gives it what the menu has no line for (the gearbox, the name).  Other games read some of the
 * same names, and what a game leaves for the next one is ended for the three games together.
 */
static int s2_menu_order(int track)
{
    s2_race_order order;
    s2_race_order_from_options(&order);
    order.track = track;
    s2_race_order_give(&order);
    return track;
}

/* the league's next race: its track, the weather drawn, the others' level; the track's number */
static int s2_champ_race(s2_champ_t *c)
{
    char num[24];
    const int track = s2_track_order[c->race % 7] + 1;
    const int cond = s2_champ_weather(c->league, c->race, &c->left, c->number);
    snprintf(num, sizeof num, "%d", track); setenv("OS_TRACK", num, 1);
    snprintf(num, sizeof num, "%d", cond); setenv("OS_COND", num, 1);
    snprintf(num, sizeof num, "%d", s2_league[c->league][4]); setenv("OS_DIFF", num, 1);
    snprintf(num, sizeof num, "%d", c->model); setenv("OS_CAR", num, 1);
    snprintf(num, sizeof num, "%d", c->team); setenv("OS_TEAM", num, 1);
    snprintf(num, sizeof num, "%u", s2_race_seed); setenv("OS_S2SEED", num, 1);
    snprintf(num, sizeof num, "%d", c->league); setenv("OS_S2LEAGUE", num, 1);
    setenv("OS_S2GAME", "2", 1);
    return s2_menu_order(track);
}

static void s2_menu_show(void)
{
    fps_draw();
    show_picture();
    host_present();
}

/*
 * LEAGUE REPORT (0x43914), after every race of a league: the points for the race, the four
 * by their points, how many races are done and to come; after the last, whether the league
 * is won and what that opens.  The game's own screen is its menu's (other fonts, the
 * teams' badges); this is the port's plain one with the same lines.
 * 1 = on to the next race, 0 = the league is over, -1 = the window was closed.
 */
static int s2_champ_report(s2_champ_t *c, char str[][40], int nstr)
{
    static const int points_of[4] = { 10, 6, 3, 0 };
    int order[4] = { 0, 1, 2, 3 }, phase = 0, won = 0;
    const char *t_report = "LEAGUE REPORT", *t_done = "RACES COMPLETED:", *t_togo = "RACES TO GO:", *team[4] = { "CONDOR", "ANGELS", "WASP", "ZEUS" };
    const char *t_won[3] = { "CONGRATULATIONS !!!", "YOU'VE WON", "" }, *t_lost[2] = { "BETTER LUCK", "NEXT TIME !" }, *t_go = "ACCELERATE TO CONTINUE";
    for (int i = 0; i < nstr; i++) {
        if (!strcmp(str[i], "ACCELERATE TO CONTINUE")) t_go = str[i];
        if (!strcmp(str[i], "CONDOR") && i + 3 < nstr) for (int k = 0; k < 4; k++) team[k] = str[i + k];
        if (!strncmp(str[i], "CONGRATULATIONS", 15) && i + 5 < nstr) { t_won[0] = str[i]; t_won[1] = str[i + 1]; t_lost[0] = str[i + 4]; t_lost[1] = str[i + 5]; }
    }
    for (int p = 0; p < c->nres && p < 4; p++) if (c->res[p].car >= 0 && c->res[p].car < 4) c->points[c->res[p].car] += points_of[p];
    c->race++; c->report = 0;
    for (int a = 0; a < 4; a++)                                  /* by points, the most first */
        for (int b = a + 1; b < 4; b++)
            if (c->points[order[b]] > c->points[order[a]]) { const int k = order[a]; order[a] = order[b]; order[b] = k; }
    const int races = s2_league[c->league][0];
    pal_load("build/dec/MAP1H01/MAP1.COL");
    for (;;) {
        char line[80];
        os_pixels_fill(fb, pal_near(0x101418), (size_t)FB_W * FB_H);
        LAY_MID();                                   /* (a taller picture: in the middle) */
        if (phase == 0) {
            s2_text_centred(14, t_report, 0, 1, 2);
            for (int k = 0; k < 4; k++) {               /* (0x43914: "n.", the team's badge, the name, the points) */
                const int y = 44 + k * 22, colour = 1;
                snprintf(line, sizeof line, "%d.", k + 1);
                s2_text(70, y, line, 0, colour, 2);
                hud_sprite_draw(104, y + 2, ((c->team + order[k]) & 3) + 4);
                s2_text(126, y, order[k] == 0 ? s2_name : "CPU", 0, colour, 2);
                snprintf(line, sizeof line, "%d", c->points[order[k]]);
                s2_text(250 - s2_text_wide(line, 0, 2), y, line, 0, colour, 2);
            }
            if (c->race < races) {
                snprintf(line, sizeof line, "%s %d", t_done, c->race); s2_text_centred(140, line, 3, 3, -1);
                snprintf(line, sizeof line, "%s %d", t_togo, races - c->race); s2_text_centred(152, line, 3, 3, -1);
            }
        } else {
            snprintf(line, sizeof line, "LEAGUE %d", c->league + 1);
            if (won) { s2_text_centred(60, t_won[0], 0, 1, 2); s2_text_centred(90, t_won[1], 0, 1, 2); s2_text_centred(120, line, 0, 1, 2); }
            else { s2_text_centred(70, t_lost[0], 0, 1, 2); s2_text_centred(100, t_lost[1], 0, 1, 2); }
        }
        s2_text_centred(178, t_go, 3, 1, -1);
        if (getenv("OS_S2MENU_SHOT")) { write_ppm(getenv("OS_S2MENU_SHOT")); printf("saved %s\n", getenv("OS_S2MENU_SHOT")); return -1; }
        s2_menu_show();
        os_event ev;
        while (host_poll(&ev)) {
            if (ev.type == OS_EVENT_QUIT) return -1;
            if (ev.type != OS_EVENT_KEY_DOWN) continue;
            const int k = ev.key;
            if (k != OS_KEY_RETURN && k != OS_KEY_KP_ENTER && k != OS_KEY_SPACE && k != OS_KEY_UP) continue;   /* (the accelerator too) */
            if (phase == 0 && c->race < races) return 1;
            if (phase == 1) { c->on = 0; return 0; }
            /* the league is over (0x43914): won if the player is first in the list */
            won = order[0] == 0;
            if (won) {
                const int *l = s2_league[c->league];
                if (l[2]) c->fifth[c->team & 3] = 1;
                if (l[3] > c->open_league) c->open_league = l[3];
                if (l[1] == 0) { if (c->fifth[0] && c->fifth[1] && c->fifth[2] && c->fifth[3]) c->open_tracks = 4; }
                else if (l[1] > c->open_tracks) c->open_tracks = l[1];
                s2_champ_save(c);
            }
            phase = 1;
        }
        host_wait(8);
    }
}
/* (the race screen's font the plain pages use has capitals only: "Standard", "A - Dry") */
static const char *s2_caps(const char *t)
{
    static char buf[4][40];
    static int at;
    char *o = buf[at++ & 3];
    size_t i = 0;
    for (; t[i] && i < sizeof buf[0] - 1; i++) o[i] = (char)toupper((unsigned char)t[i]);
    o[i] = 0;
    return o;
}
/* CAR CUSTOMIZATION: 0 when left, -1 when the window is closed */
static int s2_customize(char (*str)[40], int nstr, int team, int car, int which)
{
    static const int item_of[6] = { 0, 5, 2, 1, 3, 4 };       /* (0x3e161's items -> the six numbers) */
    const char *title = "CAR CUSTOMIZATION", *item[8] = { "HANDLING", "BRAKES", "TIRE TYPE", "TIRE PRESSURE", "FRONT SUSPENSIONS", "REAR SUSPENSIONS", "SAVE", "EXIT" };
    const char *tyre[3] = { "A - Dry", "B - Wet", "C - Snow" };
    for (int i = 0; i < nstr; i++) {
        if (!strcmp(str[i], "CAR CUSTOMIZATION") && i + 9 < nstr) { title = str[i]; for (int k = 0; k < 8; k++) item[k] = str[i + 1 + k]; }
        if (!strcmp(str[i], "A - Dry") && i + 2 < nstr) for (int k = 0; k < 3; k++) tyre[k] = str[i + k];
    }
    int six[6], sel = 0;
    memcpy(six, g_s2_setup[team][car][which], sizeof six);
    for (;;) {
        char line[64];
        os_pixels_fill(fb, pal_near(0x101418), (size_t)FB_W * FB_H);
        LAY_MID();                                   /* (a taller picture: in the middle) */
        s2_text_centred(10, title, 0, 1, 2);
        snprintf(line, sizeof line, "CAR %d   CUSTOM %d", car + 1, which + 1);
        s2_text_centred(32, line, 3, 3, -1);
        for (int k = 0; k < 8; k++) {
            const int y = 46 + k * 16 + (k >= 6 ? 6 : 0);
            if (k < 6) {
                const int v = six[item_of[k]];
                if (k == 2) snprintf(line, sizeof line, "%s   %s", item[k], s2_caps(tyre[v]));
                else snprintf(line, sizeof line, "%s   %c%c%c%c%c", item[k], v == 0 ? '1' : '-', v == 1 ? '2' : '-', v == 2 ? '3' : '-', v == 3 ? '4' : '-', v == 4 ? '5' : '-');
            } else snprintf(line, sizeof line, "%s", item[k]);
            s2_text_centred(y, line, 3, k == sel ? 1 : 3, -1);
        }
        if (getenv("OS_S2MENU_SHOT")) { write_ppm(getenv("OS_S2MENU_SHOT")); printf("saved %s\n", getenv("OS_S2MENU_SHOT")); return -1; }
        s2_menu_show();
        os_event ev;
        while (host_poll(&ev)) {
            if (ev.type == OS_EVENT_QUIT) return -1;
            if (ev.type != OS_EVENT_KEY_DOWN) continue;
            const int k = ev.key;
            const int step = k == OS_KEY_LEFT ? -1 : k == OS_KEY_RIGHT ? 1 : 0;
            if (k == OS_KEY_ESCAPE) return 0;
            if (k == OS_KEY_UP && sel > 0) sel--;
            if (k == OS_KEY_DOWN && sel < 7) sel++;
            if (step && sel < 6) {
                const int at = item_of[sel], top = sel == 2 ? 2 : 4;
                six[at] += step;
                if (six[at] < 0) six[at] = 0;
                if (six[at] > top) six[at] = top;
            }
            if ((k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) && sel >= 6) {
                if (sel == 6) { memcpy(g_s2_setup[team][car][which], six, sizeof six); s2_setups_save(); }
                return 0;
            }
        }
        host_wait(8);
    }
}

int s2_menu(void)
{
    static char str[260][40];
    static const int lap_of[4] = { 1, 3, 5, 10 };
    const int nstr = text_lines("build/dec/LOCAL/STRINGS.TXT", str, 260);
    int first_track = -1, first_laps = -1, rookie = -1;
    const char *team_name[4] = { "CONDOR", "ANGELS", "WASP", "ZEUS" };
    for (int i = 0; i < nstr; i++) {
        if (first_track < 0 && !strcmp(str[i], "ENGLAND")) first_track = i;
        if (!strcmp(str[i], "1 LAP")) first_laps = i;
        if (rookie < 0 && !strcmp(str[i], ":ROOKIE")) rookie = i;
        if (!strcmp(str[i], "CONDOR") && i + 3 < nstr) for (int k = 0; k < 4; k++) team_name[k] = str[i + k];
    }
    s2_champ_t *champ = s2_champ();
    /* the lines: the kind of game -- ARCADE, TIME ATTACK (three laps against the ghost of
       the best race so far, by day: the ghost on or off takes the skill's line), TIME
       ATTACK's FREE RUN, CHAMPIONSHIP (a league takes the track's line; its weather and the
       others' skill are the league's) -- then track, car, by day / night / in fog, the
       others' skill, the laps, the team */
    enum { NLINE = 8, L_TRACK = 0, L_CAR, L_COND, L_SKILL, L_LAPS, L_GAME, L_TEAM, L_SETUP };
    static const int game_of[4] = { 1, 4, 8, 2 };
    static const int show[NLINE] = { L_GAME, L_TEAM, L_CAR, L_SETUP, L_TRACK, L_COND, L_SKILL, L_LAPS };
    int v[NLINE] = { 0, getenv("OS_CAR") ? atoi(getenv("OS_CAR")) : 1, getenv("OS_COND") ? atoi(getenv("OS_COND")) : 0,
                     getenv("OS_DIFF") ? 2 - atoi(getenv("OS_DIFF")) : 0, 1, 0, getenv("OS_TEAM") ? atoi(getenv("OS_TEAM")) : 0,
                     getenv("OS_S2SETUPNO") ? atoi(getenv("OS_S2SETUPNO")) : 0 };
    static const int most[NLINE] = { 7, 5, 3, 3, 4, 4, 4, 5 };
    const char *setup_name[5] = { "Standard", "Custom 1", "Custom 2", "Custom 3", "Custom 4" }, *t_customize = "CUSTOMIZE";
    for (int i = 0; i < nstr; i++) {
        if (!strcmp(str[i], "Standard") && i + 4 < nstr) for (int k = 0; k < 5; k++) setup_name[k] = str[i + k];
        if (!strcmp(str[i], "CUSTOMIZE")) t_customize = str[i];
    }
    s2_setups_load();
    int ghost = getenv("OS_S2GHOST") ? atoi(getenv("OS_S2GHOST")) != 0 : 1;
    int league = champ ? champ->league : 0;
    if (getenv("OS_TRACK")) for (int k = 0; k < 7; k++) if (s2_track_order[k] == atoi(getenv("OS_TRACK")) - 1) v[L_TRACK] = k;   /* (the track's line counts in the menu's order) */
    if (getenv("OS_LAPS")) for (int k = 0; k < 4; k++) if (lap_of[k] == atoi(getenv("OS_LAPS"))) v[L_LAPS] = k;
    if (getenv("OS_S2GAME")) for (int k = 0; k < 4; k++) if (game_of[k] == atoi(getenv("OS_S2GAME"))) v[L_GAME] = k;
    for (int k = 0; k < NLINE; k++) v[k] = ((v[k] % most[k]) + most[k]) % most[k];
    int sel = 0, pal_of = -1;
    s2_splits_forget();                              /* (0x3f7a3: a free run's best lap is this visit's) */

    if (!host_window()) return 0;
    host_title("OpenScreamer");
    const int shown = host_picture(FB_W, FB_H);
    if (!fb) fb = malloc(sizeof *fb * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (!shown || !fb) return 0;
    g_fnt_file = "build/dec/GAME1/GAMEL.FNT";
    g_spr_file = "build/dec/GAME1/GAMEL.SPR";
    hud_load();
    if (champ && getenv("OS_S2REPORTTEST")) {        /* a test: the report after race n of league 1 with the player second, or (n = 9) after its last */
        const int n = atoi(getenv("OS_S2REPORTTEST"));
        memset(champ->points, 0, sizeof champ->points);
        champ->on = champ->report = 1; champ->league = 0; champ->race = n == 9 ? 3 : n - 1; champ->nres = 4;
        for (int k = 0; k < 4; k++) { champ->res[k].car = n == 9 ? k : (k + 1) & 3; champ->res[k].done = 1; }
    }
    /* back from a league's race: its report, and on to the next */
    if (champ && champ->on && champ->report) {
        const int go = s2_champ_report(champ, str, nstr);
        if (go < 0) return 0;
        if (go > 0) return s2_champ_race(champ);
        league = champ->league < champ->open_league ? champ->league + 1 : champ->league;
    }
    if (champ) champ->on = 0;
    for (;;) {
        char line[NLINE][64];
        static const char *game[4] = { "ARCADE", "TIME ATTACK", "TIME ATTACK   FREE RUN", "CHAMPIONSHIP" };
        static const char *cond[3] = { "DAY", "NIGHT", "FOG" };
        static const char *level[3] = { "ROOKIE", "NORMAL", "PRO" };
        const int open_tracks = s2_open_all() || !champ ? 7 : champ->open_tracks + 3;
        const int open_league = s2_open_all() || !champ ? 3 : champ->open_league;
        const int fifth = s2_open_all() || (champ && champ->fifth[v[L_TEAM]]);
        const int g = v[L_GAME];
        if (v[L_TRACK] >= open_tracks) v[L_TRACK] = 0;
        if (v[L_CAR] == 4 && !fifth) v[L_CAR] = 0;
        const int track = s2_track_order[v[L_TRACK]];
        if (pal_of != track) {                       /* the colours are the chosen track's */
            char file[96];
            snprintf(file, sizeof file, "build/dec/MAP%dH01/MAP%d.COL", track + 1, track + 1);
            if (!os_exists(file)) snprintf(file, sizeof file, "build/dec/MAP%dL01/MAP%d.COL", track + 1, track + 1);
            pal_load(file);
            pal_of = track;
        }
        snprintf(line[L_GAME], sizeof line[0], "%s", game[g]);
        snprintf(line[L_TEAM], sizeof line[0], "TEAM   %s", team_name[v[L_TEAM]]);
        const int own_setup = g != 0 && v[L_CAR] < 4;          /* (0x3d234: not arcade, not the fifth car) */
        if (own_setup) snprintf(line[L_SETUP], sizeof line[0], v[L_SETUP] && sel < NLINE && show[sel] == L_SETUP ? "%s   ENTER %s" : "%s", s2_caps(setup_name[v[L_SETUP]]), t_customize);
        else snprintf(line[L_SETUP], sizeof line[0], "%s", s2_caps(setup_name[0]));
        snprintf(line[L_CAR], sizeof line[0], "CAR   %d", v[L_CAR] + 1);
        snprintf(line[L_TRACK], sizeof line[0], "TRACK   %s", first_track >= 0 && first_track + track < nstr ? str[first_track + track] : "?");
        snprintf(line[L_COND], sizeof line[0], "%s", cond[g == 0 ? v[L_COND] : 0]);
        snprintf(line[L_SKILL], sizeof line[0], "OPPONENTS   %s", rookie >= 0 && rookie + v[L_SKILL] < nstr ? str[rookie + v[L_SKILL]] + 1 : level[v[L_SKILL]]);
        snprintf(line[L_LAPS], sizeof line[0], "%s", first_laps >= 0 && first_laps + v[L_LAPS] < nstr ? str[first_laps + v[L_LAPS]] : "3 LAPS");
        if (g == 1) { snprintf(line[L_SKILL], sizeof line[0], "GHOST CAR   %s", ghost ? "ON" : "OFF"); snprintf(line[L_LAPS], sizeof line[0], "%s", first_laps >= 0 && first_laps + 1 < nstr ? str[first_laps + 1] : "3 LAPS"); }
        if (g == 2) { snprintf(line[L_SKILL], sizeof line[0], "-"); snprintf(line[L_LAPS], sizeof line[0], "-"); }
        if (g == 3) {
            snprintf(line[L_TRACK], sizeof line[0], "LEAGUE %d   %d TRACKS", league + 1, s2_league[league][0]);
            snprintf(line[L_COND], sizeof line[0], "-");
            snprintf(line[L_SKILL], sizeof line[0], "OPPONENTS   %s", level[2 - s2_league[league][4]]);
        }
        os_pixels_fill(fb, pal_near(0x101418), (size_t)FB_W * FB_H);
        LAY_MID();                                   /* (a taller picture: in the middle) */
        s2_text_centred(10, "SCREAMER 2", 0, 1, 2);
        for (int k = 0; k < NLINE; k++) s2_text_centred(40 + k * 18, line[show[k]], 3, k == sel ? 1 : 3, -1);
        s2_text_centred(40 + NLINE * 18 + 8, "ENTER   START        ESC   QUIT", 3, 3, -1);
        if (getenv("OS_S2MENU_SHOT")) { write_ppm(getenv("OS_S2MENU_SHOT")); printf("saved %s\n", getenv("OS_S2MENU_SHOT")); return 0; }
        s2_menu_show();
        os_event ev;
        while (host_poll(&ev)) {
            if (ev.type == OS_EVENT_QUIT) return 0;
            if (ev.type != OS_EVENT_KEY_DOWN) continue;
            const int k = ev.key;
            const int at = show[sel], step = k == OS_KEY_LEFT ? -1 : k == OS_KEY_RIGHT ? 1 : 0;
            if (k == OS_KEY_ESCAPE) { os_return_to_launcher(); return 0; }
            if (k == OS_KEY_UP) sel = (sel + NLINE - 1) % NLINE;
            if (k == OS_KEY_DOWN) sel = (sel + 1) % NLINE;
            if (step) {
                if (at == L_TRACK && g == 3) league = (league + step + open_league + 1) % (open_league + 1);
                else if (at == L_TRACK) v[at] = (v[at] + step + open_tracks) % open_tracks;
                else if (at == L_CAR) v[at] = (v[at] + step + (fifth ? 5 : 4)) % (fifth ? 5 : 4);
                else if (at == L_SKILL && g == 1) ghost = !ghost;
                else if ((at == L_COND && g != 0) || (at == L_SKILL && g >= 2) || (at == L_LAPS && (g == 1 || g == 2)) || (at == L_SETUP && !own_setup)) { }
                else v[at] = (v[at] + step + most[at]) % most[at];
            }
            if ((k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) && at == L_SETUP && own_setup && v[L_SETUP]) {
                if (s2_customize(str, nstr, v[L_TEAM], v[L_CAR], v[L_SETUP] - 1) < 0) return 0;
                continue;
            }
            if (k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) {
                char num[16];
                snprintf(num, sizeof num, "%d", v[L_SETUP]); setenv("OS_S2SETUPNO", num, 1);
                if (own_setup && v[L_SETUP]) {
                    const int *six = g_s2_setup[v[L_TEAM]][v[L_CAR]][v[L_SETUP] - 1];
                    char sx[64];
                    snprintf(sx, sizeof sx, "%d,%d,%d,%d,%d,%d", six[0], six[1], six[2], six[3], six[4], six[5]);
                    setenv("OS_S2SETUP", sx, 1);
                } else unsetenv("OS_S2SETUP");
                snprintf(num, sizeof num, "%d", track + 1); setenv("OS_TRACK", num, 1);
                snprintf(num, sizeof num, "%d", v[L_CAR]); setenv("OS_CAR", num, 1);
                snprintf(num, sizeof num, "%d", v[L_TEAM]); setenv("OS_TEAM", num, 1);
                snprintf(num, sizeof num, "%d", g == 0 ? v[L_COND] : 0); setenv("OS_COND", num, 1);
                snprintf(num, sizeof num, "%d", game_of[g]); setenv("OS_S2GAME", num, 1);
                snprintf(num, sizeof num, "%d", ghost); setenv("OS_S2GHOST", num, 1);
                snprintf(num, sizeof num, "%d", 2 - v[L_SKILL]); setenv("OS_DIFF", num, 1);
                snprintf(num, sizeof num, "%d", lap_of[v[L_LAPS]]); setenv("OS_LAPS", num, 1);
                unsetenv("OS_S2SEED");
                if (g == 3 && champ) {
                    /* a league begins (0x431ca): no points, its races not in daylight, a
                       number for the random draws */
                    memset(champ->points, 0, sizeof champ->points);
                    champ->on = 1; champ->league = league; champ->race = 0; champ->report = 0;
                    champ->left = league < 2 ? league : 2;
                    champ->number = (unsigned)host_chance() | 1u;
                    champ->team = v[L_TEAM]; champ->model = v[L_CAR];
                    return s2_champ_race(champ);
                }
                return s2_menu_order(track + 1);
            }
        }
        host_wait(8);
    }
}
