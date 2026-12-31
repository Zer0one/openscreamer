/*
 * s1_race_link.c - a race of the network game: between Screamer's race and s1_link.c.
 *
 * FROM THE GAME (the race's picture 0x201c0, its set-up 0x12d08).  Up to eight cars and no computer's;
 * each starts from the start node of the opponents' line of his number in the list.  At every
 * picture each player tells where his car stands and how it looks, and takes the others' records;
 * then come the places, the touches (s1_sim_collision.c, s1_player_meets) and the others' cars as
 * they were told, without spinning wheels or lean.  Their engines are not heard: the routine for it
 * is only called for the computer's cars.
 *   the places       1 + those who have come further, the ones who are gone among them (0x20450)
 *   the clock        the total time is that of the first of the list who is on his way, for all who
 *                    come after him (0x18a60)
 *   the leader       is held back: a car goes  place / players x share + (1 - share)  of its way,
 *                    share = 0.7 x (sqrt(0.1 x players) - 0.3)  (0x16fdf; s1_sim_drive.c)
 *   at the end       a car stands where it was seen last; its player waits for the others (0x21112)
 *
 * WHEN THE RECORDS GO.  The original sends its record and waits for the others' in the middle of a
 * picture's sums, when the player's car has moved (s1_race_link_meet; so with the fixes off).  At the
 * port's 50 pictures a second that leaves the others' 5 to 15 ms, as the machines' pictures happen to
 * fall, which a wireless network may need for itself: a third of the pictures was lost at 5 ms.  With
 * the fixes on (s1_race_link_early) it is sent as soon as the picture's steps are done, and the others'
 * are taken before the next picture's: they have a whole picture's time, and the others are shown as
 * they were a picture ago.  The player's own car is as quick either way.
 */

#include <stdlib.h>
#include <string.h>

#include "common/maths.h"
#include "common/view.h"
#include "host/message.h"
#include "common/draw.h"
#include "engine/state.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_collision.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"

static struct {
    int begun;                  /* all have been met at the start */
    int asked;                  /* steps were run since the last exchange: the next picture needs one */
    int fresh;                  /* the others' records have not been in a step yet */
    int last;                   /* the step in hand is the picture's last */
    int touches;                /* ... and the exchange's touches are still to be looked at */
    unsigned touched;           /* +0x2fc: whom this car touches */
    float push[2];              /* +0x80c, +0x814 */
} net;

static s1_link *line(void) { return &s1_kept_get()->link; }

int s1_race_linked(void) { return s1_race_order_now()->network; }
int s1_race_link_place(void) { return line()->me; }

/* the others are the opponents, by the list without this player */
static int player_of(int k) { return k < line()->me ? k : k + 1; }
static int is_in(const s1_link *l, int p) { return !((l->gone | l->finished) >> p & 1); }

int s1_race_link_car(int k) { return line()->player[player_of(k)].car; }

const s1_link_car *s1_race_link_other(int k)
{
    const s1_link *l = line();
    const int p = player_of(k);
    return is_in(l, p) ? &l->now[p] : NULL;
}

/* 0x1ecf4: what is told of this player's car */
static void own_car(s1_link_car *c)
{
    memset(c, 0, sizeof *c);
    c->flags = (int32_t)net.touched | (g_crash.on || g_pc.launch ? S1_LINK_CRASHED : 0) | (g_finished ? S1_LINK_FINISHED : 0)
             | (g_cd.on ? S1_LINK_STANDS : 0);
    c->laps = g_laps; c->place = g_player_rank;
    c->progress = g_progress; c->time = g_total_time;
    c->push_x = net.push[0]; c->push_y = net.push[1];
    if (g_pobj) {
        c->look = g_pobj->phase; c->env = g_ppose.env;
        c->x = g_pobj->x; c->y = g_pobj->y; c->z = g_pobj->z;
        c->pitch = g_pobj->pitch; c->yaw = g_pobj->yaw; c->roll = g_pobj->roll;
    }
    if (g_pshadow) { c->shadow = g_pshadow->z; c->shadow_pitch = g_pshadow->pitch; c->shadow_roll = g_pshadow->roll; }
}

/* a test (OS_LINKLOG): what one player tells and what the others show of him */
static void told(const char *what, int who, int step, const s1_link_car *c)
{
    printf("link %s %d step %d flags %x place %d lap %d at %.0f %.0f %.0f yaw %.4f time %.2f far %.3f\n", what, who, step, (unsigned)c->flags,
           c->place, c->laps, c->x, c->y, c->z, c->yaw, c->time, c->progress);
}

/* 0x18a60: the race's clock is that of the first of the list still on his way, for all who come after
   him.  Corrected: one who stands over the CD player leads no clock, and goes by the others' meanwhile. */
static void clock_shared(const s1_link *l)
{
    const int stands = l->fixes && g_cd.on;
    if (!g_race_on || g_finished || g_game_over) return;
    for (int p = 0; p < (stands ? l->players : l->me); p++) {
        if (p == l->me || !is_in(l, p) || (l->fixes && l->now[p].flags & S1_LINK_STANDS)) continue;
        g_total_time = l->now[p].time;
        break;
    }
}

int s1_race_link_ready(void)
{
    s1_link *l = line();
    s1_link_car mine;
    if (net.begun && !net.asked) return 1;
    if (!l->racing) s1_link_race_begin(l);
    own_car(&mine);
    /* (0x12da3: the start waits for a minute, as long as another machine may need for its loading) */
    if (s1_link_race(l, net.begun ? 3 : 0x50, &mine) == S1_LINK_WAIT) return 0;
    if (!net.begun) { net.begun = 1; net.fresh = 1; s1_race_link_others(); }
    net.asked = 0;
    net.fresh = net.touches = 1;
    if (g_cd.on) clock_shared(l);           /* (no step runs that would) */
    return 1;
}

void s1_race_link_say(void)
{
    s1_link_car mine;
    net.asked = 1;
    own_car(&mine);
    if (getenv("OS_LINKLOG")) told("told", line()->me, line()->step, &mine);
    s1_link_race_say(line(), &mine);
}

int s1_race_link_early(void) { return line()->fixes; }
int s1_race_link_physics(void) { return line()->physics; }

int s1_race_link_meet(void)
{
    s1_link *l = line();
    if (!l->busy) s1_player_sync();
    s1_link_car mine;
    own_car(&mine);
    if (!l->busy && getenv("OS_LINKLOG")) told("told", l->me, l->step, &mine);
    if (s1_link_race(l, 3, &mine) == S1_LINK_WAIT) return 0;
    net.fresh = net.touches = 1;
    return 1;
}

/* 0x16fdf: how much of its way the car goes */
static float pace(void)
{
    const int players = line()->players;
    const float share = (float)((sqrt(players * 0.1) - 0.3) * 0.7), rest = (float)(1.0 - share);
    return (float)((double)g_player_rank / players * share + rest);
}

void s1_race_link_step(int last)
{
    net.last = last;
    g_pc.pace_to = pace();
}

/* 0x1ef58, 0x1f0f8: a car as it was told */
static void car_show(int k, const s1_link_car *c)
{
    s1_opponent *o = &g_opp[k];
    scene_object *car = o->obj, *shadow = g_opp_shadow[k];
    if (!car) return;
    o->x = c->x; o->y = c->y; o->z = c->z;
    o->mk_laps = c->laps;
    s1_car_circles(car->m, c->x, c->y, c->yaw, o->circle);
    car->x = c->x; car->y = c->y; car->z = c->z;
    car->yaw = c->yaw; car->pitch = c->pitch; car->roll = c->roll;
    car->phase = c->look;
    g_opp_pose[k].env = c->env;
    if (!shadow) return;
    shadow->x = c->x; shadow->y = c->y; shadow->z = c->shadow;
    shadow->yaw = c->yaw; shadow->pitch = c->shadow_pitch; shadow->roll = c->shadow_roll;
}

void s1_race_link_others(void)
{
    const s1_link *l = line();
    if (net.fresh) {
        net.fresh = 0;
        for (int k = 0; k < g_nopp; k++) {
            const int p = player_of(k);
            g_opp[k].progress = l->now[p].progress;
            if (is_in(l, p) && getenv("OS_LINKLOG")) told("shown", p, l->now[p].step, &l->now[p]);
            if (is_in(l, p)) car_show(k, &l->now[p]);
            else if (l->gone >> p & 1 && g_opp[k].obj) {        /* 0x1eb84: his car is taken away */
                g_opp[k].obj->z = -1.0e7f;
                if (g_opp_shadow[k]) g_opp_shadow[k]->z = -1.0e7f;
            }
        }
        clock_shared(l);
    }
    if (!g_race_on || !g_clock_on) return;
    g_player_rank = 1;
    for (int k = 0; k < g_nopp; k++) if (g_opp[k].progress > g_progress) g_player_rank++;
}

int s1_race_link_touching(void) { return net.last && net.touches; }

void s1_race_link_touched(unsigned who, float x, float y)
{
    net.touches = 0;
    net.touched = who;
    if (who) { net.push[0] = x; net.push[1] = y; }
}

int s1_race_link_robot_leaves(void)
{
    const char *at = getenv("OS_ROBOT") ? strchr(getenv("OS_ROBOT"), ',') : NULL;
    return at && line()->step >= atoi(at + 1);
}

int s1_race_link_over(void)
{
    const s1_link *l = line();
    for (int p = 0; p < l->players; p++) if (p != l->me && is_in(l, p)) return 0;
    return 1;
}

/* 0x2a6cf: those who came in, by their times */
static void table(const s1_link *l, s1_race_result *result)
{
    s1_link_result *row = result->table;
    int n = 0;
    for (int p = 0; p < l->players; p++) {
        if (p != l->me && !(l->finished >> p & 1)) continue;
        memcpy(row[n].name, l->player[p].name, sizeof row[n].name);
        row[n].car = l->player[p].car;
        row[n++].time = p == l->me ? g_total_time : l->now[p].time;
    }
    for (int i = 0; i < n; i++)                 /* (two of one time change places each time they are met) */
        for (int j = 0; j < n - i - 1; j++)
            if (row[j].time >= row[j + 1].time) { const s1_link_result t = row[j]; row[j] = row[j + 1]; row[j + 1] = t; }
    result->finishers = n;
}

void s1_race_link_leave(s1_race_result *result)
{
    s1_link *l = line();
    if (!l->open) return;
    if (g_finished && result) table(l, result);
    s1_link_leave(l, l->fixes || g_finished);
}

/* THE STATE (engine/state.h): there is none while the line is open; a race that goes on alone when the
   others' session is over has this too */
void s1_race_link_state_list(os_state *io) { os_state_var(io, net); }
