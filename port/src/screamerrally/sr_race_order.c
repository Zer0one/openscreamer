/*
 * sr_race_order.c - the order for a Rally race (sr_race_order.h): the menu's, kept with the
 * menu's state, or the one the options make for a race without the menu.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "screamerrally/sr_race_order.h"
#include "screamerrally/sr_save_host.h"

/* The order the part in hand runs by.  A race takes it once, as it begins: the menu's order
   stops being in force while its race still runs (a replay that has ended), and the race goes
   on by what it was told.  The program's variables are put back between the parts, so each
   part takes its own. */
static sr_race_order g_order;
static int g_order_taken;

int sr_race_order_entrants(const sr_choice *choice)
{
    const sr_ui_state *k = os_slot(12);
    return k && k->battle_active ? k->battle.count : choice->mode >= SR_TIME_ATTACK ? 1 : 6;
}

/*
 * STILL WRITTEN TO THE OPTIONS, as every launch and every race from the menu did until the
 * order: the six values under the names a race without the menu reads.  Rally reads none of
 * them from there any more.  Another game does while its own passage is the old one -- the
 * level becomes the first value of Screamer's options page -- and what a game leaves for the
 * next one is ended for the three games together, not here.
 */
static void left_in_options(const sr_race_order *order)
{
    char b[64];
    snprintf(b, sizeof b, "%d", order->choice.track); setenv("OS_TRACK", b, 1);
    snprintf(b, sizeof b, "%d", order->choice.car); setenv("OS_CAR", b, 1);
    snprintf(b, sizeof b, "%d", order->choice.condition); setenv("OS_COND", b, 1);
    snprintf(b, sizeof b, "%d", order->choice.laps); setenv("OS_RALLY_LAPS", b, 1);
    snprintf(b, sizeof b, "%d", order->choice.difficulty); setenv("OS_DIFF", b, 1);
    snprintf(b, sizeof b, "%d", order->entrants); setenv("OS_RALLY_ENTRANTS", b, 1);
}

void sr_race_order_give(sr_ui_state *k, const sr_choice *choice, int replay)
{
    k->order.choice = *choice;
    k->order.entrants = sr_race_order_entrants(choice);
    k->order.replay = replay;
    k->order.from_menu = 1;
    left_in_options(&k->order);
}

/* what a race is told when no menu told it: each option, or the value the race has without it.
   The rest of the choice is not read then: a race without the menu has no mode, team or set-up
   of the menu's (sr_race_host.c). */
static void from_options(sr_race_order *order)
{
    memset(order, 0, sizeof *order);
    order->choice.track = getenv("OS_TRACK") ? atoi(getenv("OS_TRACK")) : 1;
    order->choice.car = getenv("OS_CAR") ? atoi(getenv("OS_CAR")) : 0;
    order->choice.condition = getenv("OS_COND") ? atoi(getenv("OS_COND")) : 0;
    order->choice.difficulty = getenv("OS_DIFF") ? atoi(getenv("OS_DIFF")) : 2;
    order->choice.laps = getenv("OS_RALLY_LAPS") ? atoi(getenv("OS_RALLY_LAPS")) : 3;
    order->entrants = getenv("OS_RALLY_ENTRANTS") ? atoi(getenv("OS_RALLY_ENTRANTS")) : 6;
}

const sr_race_order *sr_race_order_now(void)
{
    if (!g_order_taken) {
        sr_ui_state *k = os_slot(12);
        if (k && k->order.from_menu) {
            k->order.entrants = sr_race_order_entrants(&k->order.choice);    /* (a Battle is known as the race begins) */
            g_order = k->order;
            left_in_options(&g_order);
        } else from_options(&g_order);
        g_order_taken = 1;
    }
    return &g_order;
}

void sr_race_order_end(void)
{
    sr_ui_state *k = os_slot(12);
    if (k) k->order.from_menu = k->order.replay = 0;
}
