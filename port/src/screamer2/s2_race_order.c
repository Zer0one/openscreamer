/*
 * s2_race_order.c - the order for a Screamer 2 race (s2_race_order.h): a menu's, kept between
 * the parts, or the one the options make for a race without a menu.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/state.h"
#include "host/host.h"
#include "host/port.h"
#include "screamer2/s2_race_order.h"
#include "screamer2/s2_sim.h"

/* The order the part in hand runs by, taken once: the program's variables are put back
   between the parts, so each part takes its own. */
static s2_race_order g_order;
static int g_order_taken;

void s2_race_order_from_options(s2_race_order *order)
{
    const char *name = getenv("OS_S2NAME"), *setup = getenv("OS_S2SETUP");
    s2_race_player *me = &order->player[0];
    memset(order, 0, sizeof *order);
    order->track = getenv("OS_TRACK") ? atoi(getenv("OS_TRACK")) : 1;
    order->condition = getenv("OS_COND") ? atoi(getenv("OS_COND")) : 0;
    order->difficulty = getenv("OS_DIFF") ? atoi(getenv("OS_DIFF")) : 1;      /* (an arcade race of the original's with its options as they start: 1) */
    order->laps = getenv("OS_LAPS") ? atoi(getenv("OS_LAPS")) : 3;
    order->mode = getenv("OS_S2GAME") ? atoi(getenv("OS_S2GAME")) : 1;
    order->league = getenv("OS_S2LEAGUE") ? atoi(getenv("OS_S2LEAGUE")) : 0;
    if (getenv("OS_S2SEED")) { order->seed_given = 1; order->seed = (unsigned)strtoul(getenv("OS_S2SEED"), NULL, 10); }
    order->ghost = getenv("OS_S2GHOST") ? atoi(getenv("OS_S2GHOST")) != 0 : 1;
    order->players = 1;
    if (order->mode & 0x40) order->players = 2;          /* (a test: two players with no menu -- the second's car is the next team's) */
    me->team = getenv("OS_TEAM") ? atoi(getenv("OS_TEAM")) : 0;
    me->car = getenv("OS_CAR") ? atoi(getenv("OS_CAR")) : 1;                    /* (every team's choice starts as car 1: 0x32d53) */
    me->automatic = !getenv("OS_S2AUTO") || atoi(getenv("OS_S2AUTO"));
    if (name && strlen(name) == 3) memcpy(me->name, name, 4);
    me->setup = getenv("OS_S2SETUPNO") ? atoi(getenv("OS_S2SETUPNO")) : 0;
    if (setup && sscanf(setup, "%d,%d,%d,%d,%d,%d", &me->setup_values[0], &me->setup_values[1], &me->setup_values[2],
                        &me->setup_values[3], &me->setup_values[4], &me->setup_values[5]) == 6) me->setup_given = 1;
    if (order->players == 2) {
        order->player[1] = *me;
        order->player[1].team = (me->team + 1) & 3;
        order->player[1].setup = 0; order->player[1].setup_given = 0;
    }
}

static s2_race_order *kept(void)
{
    s2_race_order *k = os_slot(11);
    if (!k) {
        k = os_keep_calloc(1, sizeof *k);
        if (!k) os_fail("openscreamer: no memory for Screamer 2's race order\n");
        os_slot_set(11, k);
    }
    return k;
}

void s2_race_order_give(const s2_race_order *order)
{
    s2_race_order *k = kept();
    *k = *order;
    k->from_menu = 1;
}

const s2_race_order *s2_race_order_now(void)
{
    if (!g_order_taken) {
        const s2_race_order *k = os_slot(11);
        if (k && k->from_menu) g_order = *k;
        else s2_race_order_from_options(&g_order);
        g_order_taken = 1;
    }
    return &g_order;
}

const s2_race_order *s2_race_order_last(void)
{
    return os_slot(11);
}

void s2_race_order_done(void)
{
    s2_race_order *k = os_slot(11);
    if (k) k->from_menu = 0;
}

void s2_race_order_end(void)
{
    s2_race_order_done();
}

/* THE ORDER'S STATE (engine/state.h): the order kept between the parts (os_slot 11), and the
   part's own copy of the order it runs by. */
void s2_race_order_kept_state_list(os_state *io)
{
    s2_slot_state(io, 11, sizeof (s2_race_order));
}

void s2_race_order_state_list(os_state *io)
{
    os_state_var(io, g_order);
    os_state_var(io, g_order_taken);
}
