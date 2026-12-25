/*
 * s1_race_order.c - the order for a Screamer race (s1_race_order.h): the menu's, kept in
 * Screamer's record between the parts, or the one the options make for a race without the menu.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/host.h"
#include "host/port.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_order.h"
#include "engine/state.h"

/* The order the part in hand runs by, taken once: the program's variables are put back
   between the parts, so each part takes its own. */
static s1_race_order g_order;
static int g_order_taken;

s1_kept *s1_kept_get(void)
{
    s1_kept *k = os_slot(4);
    if (!k) {
        k = os_keep_calloc(1, sizeof *k);
        if (!k) os_fail("openscreamer: no memory for Screamer's record\n");
        os_slot_set(4, k);
    }
    return k;
}

int s1_race_order_turns(void)
{
    const char *mirror = getenv("OS_MIRROR"), *updown = getenv("OS_UPDOWN");
    return (mirror && atoi(mirror) ? 0x10 : 0) | (updown && atoi(updown) ? 0x20 : 0);
}

void s1_race_order_from_options(s1_race_order *order)
{
    const char *mode = getenv("OS_MODE"), *file = getenv("OS_REPLAYFILE");
    memset(order, 0, sizeof *order);
    order->car = getenv("OS_CAR") ? atoi(getenv("OS_CAR")) : 0;
    order->difficulty = getenv("OS_DIFF") ? atoi(getenv("OS_DIFF")) : 1;
    order->laps = getenv("OS_LAPS") ? atoi(getenv("OS_LAPS")) : 0;
    order->mode = !mode ? 1 : !strcmp(mode, "cones") ? S1_MODE_CONES
                : !strcmp(mode, "slalom") ? S1_MODE_SLALOM
                : !strcmp(mode, "attack") ? S1_MODE_ATTACK : 1;
    order->ghost = getenv("OS_GHOST") != NULL;
    order->championship = getenv("OS_CHAMP") != NULL;
    order->cheat = getenv("OS_CHEAT") ? atoi(getenv("OS_CHEAT")) : 0;
    order->intro = getenv("OS_INTRO") != NULL;
    order->speech = getenv("OS_NOSPEECH") == NULL;
    order->music = getenv("OS_NOMUSIC") == NULL;
    if (!file) order->cheat |= s1_race_order_turns();
    if (file) {
        order->replay = 1;
        snprintf(order->replay_file, sizeof order->replay_file, "%s", file);
    }
}

void s1_race_order_give(const s1_race_order *order)
{
    s1_kept *k = s1_kept_get();
    k->order = *order;
    k->order.from_menu = 1;
    k->back = 0;
}

const s1_race_order *s1_race_order_now(void)
{
    if (!g_order_taken) {
        const s1_kept *k = os_slot(4);
        if (k && k->order.from_menu) g_order = k->order;
        else s1_race_order_from_options(&g_order);
        g_order_taken = 1;
    }
    return &g_order;
}

void s1_race_order_done(const s1_race_result *result)
{
    s1_kept *k = s1_kept_get();
    k->order.from_menu = 0;
    k->back = 1;
    k->result = *result;
}

void s1_race_order_end(void)
{
    s1_kept *k = os_slot(4);
    if (k) k->order.from_menu = k->order.replay = k->back = 0;
}

/* THE ORDER'S STATE (engine/state.h): the part's own copy of the order it runs by. */
void s1_race_order_state_list(os_state *io)
{
    os_state_var(io, g_order);
    os_state_var(io, g_order_taken);
}
