/*
 * s2_menu_plain.c - the port's plain menu for Screamer 2.  Track and car, the set-up page, the
 * championship's report (OS_S2PLAINMENU=1).
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/flow.h"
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
 * THE ORDER for the race this menu starts (s2_race_order.h) is also how the menu remembers its
 * lines: when it comes next they start from the order it gave last, and a league's later races
 * are run by what the ENTER that began the league chose (the laps, the set-up).  The menu's
 * first time its lines start from the run's switches, where one is given.
 *
 * The league's next race: its track, the weather drawn, the others' level, over the order the
 * menu gave last.  Gives the order; the track's number.
 */
static int s2_champ_race(s2_champ_t *c)
{
    s2_race_order order;
    const int track = s2_track_order[c->race % 7] + 1;
    const int cond = s2_champ_weather(c->league, c->race, &c->left, c->number);
    if (s2_race_order_last()) order = *s2_race_order_last();
    else s2_race_order_from_options(&order);
    order.track = track;
    order.condition = cond;
    order.difficulty = s2_league[c->league][4];
    order.player[0].car = c->model;
    order.player[0].team = c->team;
    order.seed = s2_race_seed; order.seed_given = 1;
    order.league = c->league;
    order.mode = 2;
    s2_race_order_give(&order);
    return track;
}

/*
 * WHAT THE MENU KEEPS from one picture to the next.  It goes by steps (s2_menu_begin, then
 * s2_menu_step for every picture), and has three screens, each a picture and then its keys:
 * the page, the league's report before it, the set-up page out of it.
 */
enum { NLINE = 8, L_TRACK = 0, L_CAR, L_COND, L_SKILL, L_LAPS, L_GAME, L_TEAM, L_SETUP };
enum { S2_SCREEN_PAGE, S2_SCREEN_REPORT, S2_SCREEN_CUSTOM };
enum { S2_MENU_ON = -2, S2_MENU_CUSTOM = -3 };      /* what a screen's keys answer beside its own results */

static struct {
    int on;                     /* the plain menu is the part in hand */
    int screen;
    int shown;                  /* a picture was handed over: its keys come first in the next step */
    struct {
        char str[260][40];
        int nstr, first_track, first_laps, rookie;
        const char *team_name[4], *setup_name[5], *t_customize;
        s2_champ_t *champ;
        int v[NLINE], ghost, league, sel, pal_of;
        int open_tracks, open_league, fifth, g, track, own_setup;      /* (of the picture shown, for its keys) */
    } page;
    struct {
        s2_champ_t *c;
        int order[4], phase, won, races;
        const char *t_report, *t_done, *t_togo, *team[4], *t_won[3], *t_lost[2], *t_go;
    } report;
    struct {
        const char *title, *item[8], *tyre[3];
        int six[6], sel, team, car, which;
    } custom;
} g_menu;

#define pg (&g_menu.page)
#define rp (&g_menu.report)
#define cu (&g_menu.custom)

/* a screen's picture is ready for the host */
static void s2_menu_show(void)
{
    fps_draw();
    show_picture();
}

/*
 * LEAGUE REPORT (0x43914), after every race of a league: the points for the race, the four
 * by their points, how many races are done and to come; after the last, whether the league
 * is won and what that opens.  The game's own screen is its menu's (other fonts, the
 * teams' badges); this is the port's plain one with the same lines.
 * Its keys answer 1 = on to the next race, 0 = the league is over, -1 = the window was closed.
 */
static void s2_report_begin(s2_champ_t *c, char str[][40], int nstr)
{
    static const int points_of[4] = { 10, 6, 3, 0 };
    rp->c = c;
    for (int k = 0; k < 4; k++) rp->order[k] = k;
    rp->phase = 0; rp->won = 0;
    static const char *const team_first[4] = { "CONDOR", "ANGELS", "WASP", "ZEUS" };
    rp->t_report = "LEAGUE REPORT"; rp->t_done = "RACES COMPLETED:"; rp->t_togo = "RACES TO GO:";
    for (int k = 0; k < 4; k++) rp->team[k] = team_first[k];
    rp->t_won[0] = "CONGRATULATIONS !!!"; rp->t_won[1] = "YOU'VE WON"; rp->t_won[2] = "";
    rp->t_lost[0] = "BETTER LUCK"; rp->t_lost[1] = "NEXT TIME !"; rp->t_go = "ACCELERATE TO CONTINUE";
    for (int i = 0; i < nstr; i++) {
        if (!strcmp(str[i], "ACCELERATE TO CONTINUE")) rp->t_go = str[i];
        if (!strcmp(str[i], "CONDOR") && i + 3 < nstr) for (int k = 0; k < 4; k++) rp->team[k] = str[i + k];
        if (!strncmp(str[i], "CONGRATULATIONS", 15) && i + 5 < nstr) { rp->t_won[0] = str[i]; rp->t_won[1] = str[i + 1]; rp->t_lost[0] = str[i + 4]; rp->t_lost[1] = str[i + 5]; }
    }
    for (int p = 0; p < c->nres && p < 4; p++) if (c->res[p].car >= 0 && c->res[p].car < 4) c->points[c->res[p].car] += points_of[p];
    c->race++; c->report = 0;
    for (int a = 0; a < 4; a++)                                  /* by points, the most first */
        for (int b = a + 1; b < 4; b++)
            if (c->points[rp->order[b]] > c->points[rp->order[a]]) { const int k = rp->order[a]; rp->order[a] = rp->order[b]; rp->order[b] = k; }
    rp->races = s2_league[c->league][0];
    pal_load("build/dec/MAP1H01/MAP1.COL");
}

/* its picture; 0: a test's picture went into a file instead, and the menu ends */
static int s2_report_draw(void)
{
    s2_champ_t *c = rp->c;
    char line[80];
    os_pixels_fill(fb, pal_near(0x101418), (size_t)FB_W * FB_H);
    LAY_MID();                                   /* (a taller picture: in the middle) */
    if (rp->phase == 0) {
        s2_text_centred(14, rp->t_report, 0, 1, 2);
        for (int k = 0; k < 4; k++) {               /* (0x43914: "n.", the team's badge, the name, the points) */
            const int y = 44 + k * 22, colour = 1;
            snprintf(line, sizeof line, "%d.", k + 1);
            s2_text(70, y, line, 0, colour, 2);
            hud_sprite_draw(104, y + 2, ((c->team + rp->order[k]) & 3) + 4);
            s2_text(126, y, rp->order[k] == 0 ? s2_name : "CPU", 0, colour, 2);
            snprintf(line, sizeof line, "%d", c->points[rp->order[k]]);
            s2_text(250 - s2_text_wide(line, 0, 2), y, line, 0, colour, 2);
        }
        if (c->race < rp->races) {
            snprintf(line, sizeof line, "%s %d", rp->t_done, c->race); s2_text_centred(140, line, 3, 3, -1);
            snprintf(line, sizeof line, "%s %d", rp->t_togo, rp->races - c->race); s2_text_centred(152, line, 3, 3, -1);
        }
    } else {
        snprintf(line, sizeof line, "LEAGUE %d", c->league + 1);
        if (rp->won) { s2_text_centred(60, rp->t_won[0], 0, 1, 2); s2_text_centred(90, rp->t_won[1], 0, 1, 2); s2_text_centred(120, line, 0, 1, 2); }
        else { s2_text_centred(70, rp->t_lost[0], 0, 1, 2); s2_text_centred(100, rp->t_lost[1], 0, 1, 2); }
    }
    s2_text_centred(178, rp->t_go, 3, 1, -1);
    if (getenv("OS_S2MENU_SHOT")) { write_ppm(getenv("OS_S2MENU_SHOT")); printf("saved %s\n", getenv("OS_S2MENU_SHOT")); return 0; }
    s2_menu_show();
    return 1;
}

static int s2_report_keys(void)
{
    s2_champ_t *c = rp->c;
    os_event ev;
    while (host_poll(&ev)) {
        if (ev.type == OS_EVENT_QUIT) return -1;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        const int k = ev.key;
        if (k != OS_KEY_RETURN && k != OS_KEY_KP_ENTER && k != OS_KEY_SPACE && k != OS_KEY_UP) continue;   /* (the accelerator too) */
        if (rp->phase == 0 && c->race < rp->races) return 1;
        if (rp->phase == 1) { c->on = 0; return 0; }
        /* the league is over (0x43914): won if the player is first in the list */
        rp->won = rp->order[0] == 0;
        if (rp->won) {
            const int *l = s2_league[c->league];
            if (l[2]) c->fifth[c->team & 3] = 1;
            if (l[3] > c->open_league) c->open_league = l[3];
            if (l[1] == 0) { if (c->fifth[0] && c->fifth[1] && c->fifth[2] && c->fifth[3]) c->open_tracks = 4; }
            else if (l[1] > c->open_tracks) c->open_tracks = l[1];
            s2_champ_save(c);
        }
        rp->phase = 1;
    }
    return S2_MENU_ON;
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
/* CAR CUSTOMIZATION: its keys answer 0 when it is left, -1 when the window is closed */
static const int item_of[6] = { 0, 5, 2, 1, 3, 4 };       /* (0x3e161's items -> the six numbers) */

static void s2_customize_begin(char (*str)[40], int nstr, int team, int car, int which)
{
    cu->team = team; cu->car = car; cu->which = which;
    static const char *const item_first[8] = { "HANDLING", "BRAKES", "TIRE TYPE", "TIRE PRESSURE", "FRONT SUSPENSIONS", "REAR SUSPENSIONS", "SAVE", "EXIT" };
    static const char *const tyre_first[3] = { "A - Dry", "B - Wet", "C - Snow" };
    cu->title = "CAR CUSTOMIZATION";
    for (int k = 0; k < 8; k++) cu->item[k] = item_first[k];
    for (int k = 0; k < 3; k++) cu->tyre[k] = tyre_first[k];
    for (int i = 0; i < nstr; i++) {
        if (!strcmp(str[i], "CAR CUSTOMIZATION") && i + 9 < nstr) { cu->title = str[i]; for (int k = 0; k < 8; k++) cu->item[k] = str[i + 1 + k]; }
        if (!strcmp(str[i], "A - Dry") && i + 2 < nstr) for (int k = 0; k < 3; k++) cu->tyre[k] = str[i + k];
    }
    cu->sel = 0;
    memcpy(cu->six, g_s2_setup[cu->team][cu->car][cu->which], sizeof cu->six);
}

/* its picture; 0: a test's picture went into a file instead, and the menu ends */
static int s2_customize_draw(void)
{
    char line[64];
    os_pixels_fill(fb, pal_near(0x101418), (size_t)FB_W * FB_H);
    LAY_MID();                                   /* (a taller picture: in the middle) */
    s2_text_centred(10, cu->title, 0, 1, 2);
    snprintf(line, sizeof line, "CAR %d   CUSTOM %d", cu->car + 1, cu->which + 1);
    s2_text_centred(32, line, 3, 3, -1);
    for (int k = 0; k < 8; k++) {
        const int y = 46 + k * 16 + (k >= 6 ? 6 : 0);
        if (k < 6) {
            const int v = cu->six[item_of[k]];
            if (k == 2) snprintf(line, sizeof line, "%s   %s", cu->item[k], s2_caps(cu->tyre[v]));
            else snprintf(line, sizeof line, "%s   %c%c%c%c%c", cu->item[k], v == 0 ? '1' : '-', v == 1 ? '2' : '-', v == 2 ? '3' : '-', v == 3 ? '4' : '-', v == 4 ? '5' : '-');
        } else snprintf(line, sizeof line, "%s", cu->item[k]);
        s2_text_centred(y, line, 3, k == cu->sel ? 1 : 3, -1);
    }
    if (getenv("OS_S2MENU_SHOT")) { write_ppm(getenv("OS_S2MENU_SHOT")); printf("saved %s\n", getenv("OS_S2MENU_SHOT")); return 0; }
    s2_menu_show();
    return 1;
}

static int s2_customize_keys(void)
{
    os_event ev;
    while (host_poll(&ev)) {
        if (ev.type == OS_EVENT_QUIT) return -1;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        const int k = ev.key;
        const int step = k == OS_KEY_LEFT ? -1 : k == OS_KEY_RIGHT ? 1 : 0;
        if (k == OS_KEY_ESCAPE) return 0;
        if (k == OS_KEY_UP && cu->sel > 0) cu->sel--;
        if (k == OS_KEY_DOWN && cu->sel < 7) cu->sel++;
        if (step && cu->sel < 6) {
            const int at = item_of[cu->sel], top = cu->sel == 2 ? 2 : 4;
            cu->six[at] += step;
            if (cu->six[at] < 0) cu->six[at] = 0;
            if (cu->six[at] > top) cu->six[at] = top;
        }
        if ((k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) && cu->sel >= 6) {
            if (cu->sel == 6) { memcpy(g_s2_setup[cu->team][cu->car][cu->which], cu->six, sizeof cu->six); s2_setups_save(); }
            return 0;
        }
    }
    return S2_MENU_ON;
}

/* the lines: the kind of game -- ARCADE, TIME ATTACK (three laps against the ghost of
   the best race so far, by day: the ghost on or off takes the skill's line), TIME
   ATTACK's FREE RUN, CHAMPIONSHIP (a league takes the track's line; its weather and the
   others' skill are the league's) -- then track, car, by day / night / in fog, the
   others' skill, the laps, the team */
static const int lap_of[4] = { 1, 3, 5, 10 };
static const int game_of[4] = { 1, 4, 8, 2 };
static const int show[NLINE] = { L_GAME, L_TEAM, L_CAR, L_SETUP, L_TRACK, L_COND, L_SKILL, L_LAPS };
static const int most[NLINE] = { 7, 5, 3, 3, 4, 4, 4, 5 };

/* the menu begins: its lines, its window; after a league's race the report first.  0: there is
   no menu to show, and the program is to end */
int s2_menu_begin(void)
{
    g_menu.on = 1;
    pg->nstr = text_lines("build/dec/LOCAL/STRINGS.TXT", pg->str, 260);
    pg->first_track = -1; pg->first_laps = -1; pg->rookie = -1;
    static const char *const team_first[4] = { "CONDOR", "ANGELS", "WASP", "ZEUS" };
    for (int k = 0; k < 4; k++) pg->team_name[k] = team_first[k];
    for (int i = 0; i < pg->nstr; i++) {
        if (pg->first_track < 0 && !strcmp(pg->str[i], "ENGLAND")) pg->first_track = i;
        if (!strcmp(pg->str[i], "1 LAP")) pg->first_laps = i;
        if (pg->rookie < 0 && !strcmp(pg->str[i], ":ROOKIE")) pg->rookie = i;
        if (!strcmp(pg->str[i], "CONDOR") && i + 3 < pg->nstr) for (int k = 0; k < 4; k++) pg->team_name[k] = pg->str[i + k];
    }
    pg->champ = s2_champ();
    /* (the lines' first values: what the order this menu gave last said; the first time a line
       stands as it starts, or as a switch of the run says -- OS_TRACK, OS_CAR, OS_COND, OS_DIFF,
       OS_LAPS, OS_TEAM, OS_S2GAME, OS_S2GHOST, OS_S2SETUPNO) */
    const s2_race_order *last = s2_race_order_last();
    const int v_first[NLINE] = { 0, getenv("OS_CAR") ? atoi(getenv("OS_CAR")) : 1, getenv("OS_COND") ? atoi(getenv("OS_COND")) : 0,
                                 getenv("OS_DIFF") ? 2 - atoi(getenv("OS_DIFF")) : 0, 1, 0, getenv("OS_TEAM") ? atoi(getenv("OS_TEAM")) : 0,
                                 getenv("OS_S2SETUPNO") ? atoi(getenv("OS_S2SETUPNO")) : 0 };
    memcpy(pg->v, v_first, sizeof v_first);
    if (last) {
        pg->v[L_CAR] = last->player[0].car; pg->v[L_COND] = last->condition; pg->v[L_SKILL] = 2 - last->difficulty;
        pg->v[L_TEAM] = last->player[0].team; pg->v[L_SETUP] = last->player[0].setup;
    }
    static const char *const setup_first[5] = { "Standard", "Custom 1", "Custom 2", "Custom 3", "Custom 4" };
    for (int k = 0; k < 5; k++) pg->setup_name[k] = setup_first[k];
    pg->t_customize = "CUSTOMIZE";
    for (int i = 0; i < pg->nstr; i++) {
        if (!strcmp(pg->str[i], "Standard") && i + 4 < pg->nstr) for (int k = 0; k < 5; k++) pg->setup_name[k] = pg->str[i + k];
        if (!strcmp(pg->str[i], "CUSTOMIZE")) pg->t_customize = pg->str[i];
    }
    s2_setups_load();
    pg->ghost = last ? last->ghost : getenv("OS_S2GHOST") ? atoi(getenv("OS_S2GHOST")) != 0 : 1;
    pg->league = pg->champ ? pg->champ->league : 0;
    if (last || getenv("OS_TRACK")) {                /* (the track's line counts in the menu's order) */
        const int t = last ? last->track : atoi(getenv("OS_TRACK"));
        for (int k = 0; k < 7; k++) if (s2_track_order[k] == t - 1) pg->v[L_TRACK] = k;
    }
    if (last || getenv("OS_LAPS")) {
        const int l = last ? last->laps : atoi(getenv("OS_LAPS"));
        for (int k = 0; k < 4; k++) if (lap_of[k] == l) pg->v[L_LAPS] = k;
    }
    if (last || getenv("OS_S2GAME")) {
        const int m = last ? last->mode : atoi(getenv("OS_S2GAME"));
        for (int k = 0; k < 4; k++) if (game_of[k] == m) pg->v[L_GAME] = k;
    }
    for (int k = 0; k < NLINE; k++) pg->v[k] = ((pg->v[k] % most[k]) + most[k]) % most[k];
    pg->sel = 0; pg->pal_of = -1;
    s2_splits_forget();                              /* (0x3f7a3: a free run's best lap is this visit's) */

    if (!host_window()) os_fail(NULL);
    host_title("OpenScreamer");
    const int shown = host_picture(FB_W, FB_H);
    if (!fb) fb = malloc(sizeof *fb * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (!shown || !fb) return 0;
    g_fnt_file = "build/dec/GAME1/GAMEL.FNT";
    g_spr_file = "build/dec/GAME1/GAMEL.SPR";
    hud_load();
    if (pg->champ && getenv("OS_S2REPORTTEST")) {        /* a test: the report after race n of league 1 with the player second, or (n = 9) after its last */
        const int n = atoi(getenv("OS_S2REPORTTEST"));
        memset(pg->champ->points, 0, sizeof pg->champ->points);
        pg->champ->on = pg->champ->report = 1; pg->champ->league = 0; pg->champ->race = n == 9 ? 3 : n - 1; pg->champ->nres = 4;
        for (int k = 0; k < 4; k++) { pg->champ->res[k].car = n == 9 ? k : (k + 1) & 3; pg->champ->res[k].done = 1; }
    }
    /* back from a league's race: its report, and on to the next */
    if (pg->champ && pg->champ->on && pg->champ->report) {
        s2_report_begin(pg->champ, pg->str, pg->nstr);
        g_menu.screen = S2_SCREEN_REPORT;
        return 1;
    }
    if (pg->champ) pg->champ->on = 0;
    g_menu.screen = S2_SCREEN_PAGE;
    return 1;
}

/* the page's picture; 0: a test's picture went into a file instead, and the menu ends */
static int s2_page_draw(void)
{
    char line[NLINE][64];
    static const char *game[4] = { "ARCADE", "TIME ATTACK", "TIME ATTACK   FREE RUN", "CHAMPIONSHIP" };
    static const char *cond[3] = { "DAY", "NIGHT", "FOG" };
    static const char *level[3] = { "ROOKIE", "NORMAL", "PRO" };
    pg->open_tracks = s2_open_all() || !pg->champ ? 7 : pg->champ->open_tracks + 3;
    pg->open_league = s2_open_all() || !pg->champ ? 3 : pg->champ->open_league;
    pg->fifth = s2_open_all() || (pg->champ && pg->champ->fifth[pg->v[L_TEAM]]);
    pg->g = pg->v[L_GAME];
    if (pg->v[L_TRACK] >= pg->open_tracks) pg->v[L_TRACK] = 0;
    if (pg->v[L_CAR] == 4 && !pg->fifth) pg->v[L_CAR] = 0;
    pg->track = s2_track_order[pg->v[L_TRACK]];
    if (pg->pal_of != pg->track) {                       /* the colours are the chosen track's */
        char file[96];
        snprintf(file, sizeof file, "build/dec/MAP%dH01/MAP%d.COL", pg->track + 1, pg->track + 1);
        if (!os_exists(file)) snprintf(file, sizeof file, "build/dec/MAP%dL01/MAP%d.COL", pg->track + 1, pg->track + 1);
        pal_load(file);
        pg->pal_of = pg->track;
    }
    snprintf(line[L_GAME], sizeof line[0], "%s", game[pg->g]);
    snprintf(line[L_TEAM], sizeof line[0], "TEAM   %s", pg->team_name[pg->v[L_TEAM]]);
    pg->own_setup = pg->g != 0 && pg->v[L_CAR] < 4;          /* (0x3d234: not arcade, not the fifth car) */
    if (pg->own_setup) snprintf(line[L_SETUP], sizeof line[0], pg->v[L_SETUP] && pg->sel < NLINE && show[pg->sel] == L_SETUP ? "%s   ENTER %s" : "%s", s2_caps(pg->setup_name[pg->v[L_SETUP]]), pg->t_customize);
    else snprintf(line[L_SETUP], sizeof line[0], "%s", s2_caps(pg->setup_name[0]));
    snprintf(line[L_CAR], sizeof line[0], "CAR   %d", pg->v[L_CAR] + 1);
    snprintf(line[L_TRACK], sizeof line[0], "TRACK   %s", pg->first_track >= 0 && pg->first_track + pg->track < pg->nstr ? pg->str[pg->first_track + pg->track] : "?");
    snprintf(line[L_COND], sizeof line[0], "%s", cond[pg->g == 0 ? pg->v[L_COND] : 0]);
    snprintf(line[L_SKILL], sizeof line[0], "OPPONENTS   %s", pg->rookie >= 0 && pg->rookie + pg->v[L_SKILL] < pg->nstr ? pg->str[pg->rookie + pg->v[L_SKILL]] + 1 : level[pg->v[L_SKILL]]);
    snprintf(line[L_LAPS], sizeof line[0], "%s", pg->first_laps >= 0 && pg->first_laps + pg->v[L_LAPS] < pg->nstr ? pg->str[pg->first_laps + pg->v[L_LAPS]] : "3 LAPS");
    if (pg->g == 1) { snprintf(line[L_SKILL], sizeof line[0], "GHOST CAR   %s", pg->ghost ? "ON" : "OFF"); snprintf(line[L_LAPS], sizeof line[0], "%s", pg->first_laps >= 0 && pg->first_laps + 1 < pg->nstr ? pg->str[pg->first_laps + 1] : "3 LAPS"); }
    if (pg->g == 2) { snprintf(line[L_SKILL], sizeof line[0], "-"); snprintf(line[L_LAPS], sizeof line[0], "-"); }
    if (pg->g == 3) {
        snprintf(line[L_TRACK], sizeof line[0], "LEAGUE %d   %d TRACKS", pg->league + 1, s2_league[pg->league][0]);
        snprintf(line[L_COND], sizeof line[0], "-");
        snprintf(line[L_SKILL], sizeof line[0], "OPPONENTS   %s", level[2 - s2_league[pg->league][4]]);
    }
    os_pixels_fill(fb, pal_near(0x101418), (size_t)FB_W * FB_H);
    LAY_MID();                                   /* (a taller picture: in the middle) */
    s2_text_centred(10, "SCREAMER 2", 0, 1, 2);
    for (int k = 0; k < NLINE; k++) s2_text_centred(40 + k * 18, line[show[k]], 3, k == pg->sel ? 1 : 3, -1);
    s2_text_centred(40 + NLINE * 18 + 8, "ENTER   START        ESC   QUIT", 3, 3, -1);
    if (getenv("OS_S2MENU_SHOT")) { write_ppm(getenv("OS_S2MENU_SHOT")); printf("saved %s\n", getenv("OS_S2MENU_SHOT")); return 0; }
    s2_menu_show();
    return 1;
}

/* its keys: the track of the race to start, 0 to leave, or S2_MENU_ON, S2_MENU_CUSTOM */
static int s2_page_keys(void)
{
    os_event ev;
    while (host_poll(&ev)) {
        if (ev.type == OS_EVENT_QUIT) return 0;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        const int k = ev.key;
        const int at = show[pg->sel], step = k == OS_KEY_LEFT ? -1 : k == OS_KEY_RIGHT ? 1 : 0;
        if (k == OS_KEY_ESCAPE) { os_return_to_launcher(); return 0; }
        if (k == OS_KEY_UP) pg->sel = (pg->sel + NLINE - 1) % NLINE;
        if (k == OS_KEY_DOWN) pg->sel = (pg->sel + 1) % NLINE;
        if (step) {
            if (at == L_TRACK && pg->g == 3) pg->league = (pg->league + step + pg->open_league + 1) % (pg->open_league + 1);
            else if (at == L_TRACK) pg->v[at] = (pg->v[at] + step + pg->open_tracks) % pg->open_tracks;
            else if (at == L_CAR) pg->v[at] = (pg->v[at] + step + (pg->fifth ? 5 : 4)) % (pg->fifth ? 5 : 4);
            else if (at == L_SKILL && pg->g == 1) pg->ghost = !pg->ghost;
            else if ((at == L_COND && pg->g != 0) || (at == L_SKILL && pg->g >= 2) || (at == L_LAPS && (pg->g == 1 || pg->g == 2)) || (at == L_SETUP && !pg->own_setup)) { }
            else pg->v[at] = (pg->v[at] + step + most[at]) % most[at];
        }
        if ((k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) && at == L_SETUP && pg->own_setup && pg->v[L_SETUP]) {
            s2_customize_begin(pg->str, pg->nstr, pg->v[L_TEAM], pg->v[L_CAR], pg->v[L_SETUP] - 1);
            return S2_MENU_CUSTOM;          /* (its pictures now; these keys go on when it is left) */
        }
        if (k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER || k == OS_KEY_SPACE) {
            /* THE ORDER: what the lines say; what the menu has no line for (the gearbox, the
               name) as the run's switches have it */
            s2_race_order order;
            s2_race_order_from_options(&order);
            order.player[0].setup = pg->v[L_SETUP];
            order.player[0].setup_given = pg->own_setup && pg->v[L_SETUP];
            if (order.player[0].setup_given)
                memcpy(order.player[0].setup_values, g_s2_setup[pg->v[L_TEAM]][pg->v[L_CAR]][pg->v[L_SETUP] - 1], sizeof order.player[0].setup_values);
            order.track = pg->track + 1;
            order.player[0].car = pg->v[L_CAR];
            order.player[0].team = pg->v[L_TEAM];
            order.condition = pg->g == 0 ? pg->v[L_COND] : 0;
            order.mode = game_of[pg->g];
            order.ghost = pg->ghost;
            order.difficulty = 2 - pg->v[L_SKILL];
            order.laps = lap_of[pg->v[L_LAPS]];
            order.seed_given = 0;
            s2_race_order_give(&order);
            if (pg->g == 3 && pg->champ) {
                /* a league begins (0x431ca): no points, its races not in daylight, a
                   number for the random draws */
                memset(pg->champ->points, 0, sizeof pg->champ->points);
                pg->champ->on = 1; pg->champ->league = pg->league; pg->champ->race = 0; pg->champ->report = 0;
                pg->champ->left = pg->league < 2 ? pg->league : 2;
                pg->champ->number = (unsigned)host_chance() | 1u;
                pg->champ->team = pg->v[L_TEAM]; pg->champ->model = pg->v[L_CAR];
                return s2_champ_race(pg->champ);
            }
            return pg->track + 1;
        }
    }
    return S2_MENU_ON;
}

/*
 * THE STEP, once a picture (engine/flow.h's answers): the keys of the picture that was shown,
 * then the picture of the screen they leave the menu on.  OS_STEP_OVER with the track of the
 * race to start (its order given, s2_race_order.h), or 0: the program is to end.
 */
/*
 * THE PLAIN MENU'S STATE (engine/state.h): none.  It is the port's own stand-in behind a test
 * switch (OS_S2PLAINMENU=1), not the game's menu, and its record is not listed: while it is on
 * the screen no state is made, and the frontend is told why.  A race begun from it has its
 * state as any other.
 */
void s2_menu_plain_state_list(os_state *io)
{
    if (os_state_writing(io) && g_menu.on) os_state_cannot(io, "Screamer 2's plain test menu (OS_S2PLAINMENU) has no saved states.");
}

os_step_next s2_menu_step(int *track)
{
    *track = 0;
    if (g_menu.shown) {
        g_menu.shown = 0;
        if (g_menu.screen == S2_SCREEN_REPORT) {
            const int go = s2_report_keys();
            if (go == -1) return OS_STEP_OVER;
            if (go == 1) { *track = s2_champ_race(pg->champ); return OS_STEP_OVER; }
            if (go == 0) {                           /* the league is over: the page */
                pg->league = pg->champ->league < pg->champ->open_league ? pg->champ->league + 1 : pg->champ->league;
                pg->champ->on = 0;
                g_menu.screen = S2_SCREEN_PAGE;
            } else host_wait(8);
        } else {
            if (g_menu.screen == S2_SCREEN_CUSTOM) {
                const int go = s2_customize_keys();
                if (go == -1) return OS_STEP_OVER;
                if (go == S2_MENU_ON) host_wait(8);
                else g_menu.screen = S2_SCREEN_PAGE;         /* left: the page's keys go on where they stopped */
            }
            if (g_menu.screen == S2_SCREEN_PAGE) {
                const int go = s2_page_keys();
                if (go == S2_MENU_CUSTOM) g_menu.screen = S2_SCREEN_CUSTOM;
                else if (go == S2_MENU_ON) host_wait(8);
                else { *track = go; return OS_STEP_OVER; }
            }
        }
    }
    if (!(g_menu.screen == S2_SCREEN_REPORT ? s2_report_draw() : g_menu.screen == S2_SCREEN_CUSTOM ? s2_customize_draw() : s2_page_draw()))
        return OS_STEP_OVER;
    g_menu.shown = 1;
    return OS_STEP_PICTURE;
}
