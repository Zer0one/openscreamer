/*
 * s2_link.c - Screamer 2's network game (s2_link.h).
 *
 * THE ORIGINAL'S FAULTS ARE CORRECTED WHERE `fixes` IS SET (host/settings.h, network_fixes: the
 * choice of whoever starts the game goes with the start, and all follow it), each where it is
 * and by itself, and are as they were where it is not:
 *   s2_routines.h, 0x371fd
 *     a game started again after the leader went back to the list counts its exchanges from
 *       nought on every machine: the original goes on counting, and a player who came in
 *       meanwhile can never meet the others;
 *     whoever starts says which players start, so that nobody waits for one the others have not seen;
 *   s2_routines.h, 0x43914
 *     when several have left a race of a championship all of them are taken out of it: the
 *       original looks at one too few, and waits for ever for the last;
 *     whoever takes the place of one who is gone has a slot of his own on the next grid;
 *     who has won a championship is told by the player, not by the team: two players may have
 *       the same one, and both had won or both had lost;
 *   s2_race.c, race_meet
 *     the places of a championship's race are taken once for all, as the first one leaves the
 *       board: the original takes them on each machine when that one's player leaves, and
 *       computer cars still on their way may have changed places meanwhile.
 * TWO THINGS ARE SO IN EITHER CASE:
 *   the first two of four leaving one race of a championship: there 0x43914 goes round for ever,
 *     and in a core the frontend with it (0x43914's own comment);
 *   when the host's session is over the others are gone at once: IPX has no such end, but here no
 *     packet can come any more.
 */
#include <stdio.h>
#include <string.h>

#include "host/clock.h"
#include "host/link.h"
#include "host/message.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "screamer2/s2_link.h"

s2_link *s2_link_now(void)
{
    s2_link *l = os_slot_kept(14, sizeof *l);
    if (!l) os_fail("openscreamer: no memory for Screamer 2's network game\n");
    return l;
}

/* (nothing corrected is the original's nought) */
uint32_t s2_link_word(void)
{
    const s2_link *l = s2_link_now();
    const uint32_t which = (l->fixes ? S2_LINK_NETWORK : 0) | (l->car_fix ? S2_LINK_CAR : 0)
                         | (l->physics == 20 ? S2_LINK_SLOW : l->physics == 40 ? S2_LINK_FAST : 0);
    return which ? S2_LINK_FIXED | which : 0;
}
void s2_link_word_take(uint32_t word)
{
    s2_link *l = s2_link_now();
    const uint32_t which = (word & ~15u) == S2_LINK_FIXED ? word & 15u : 0;
    l->fixes = (which & S2_LINK_NETWORK) != 0;
    l->car_fix = (which & S2_LINK_CAR) != 0;
    l->physics = screamer2_physics_of(which & S2_LINK_SLOW ? 20 : which & S2_LINK_FAST ? 40 : 30);
}

static uint32_t ticks_now(void) { return (uint32_t)(host_ms() / 10); }

/* An address is a machine's number (host/link.h), written so that the lower number is the lower
   address, after a mark that no empty record has. */
static void address_make(uint8_t to[S2_LINK_ADDRESS], unsigned number)
{
    memset(to, 0, S2_LINK_ADDRESS);
    to[0] = 1;
    to[S2_LINK_ADDRESS - 2] = (uint8_t)(number >> 8);
    to[S2_LINK_ADDRESS - 1] = (uint8_t)number;
}
static unsigned address_number(const uint8_t *a) { return (unsigned)a[S2_LINK_ADDRESS - 2] << 8 | a[S2_LINK_ADDRESS - 1]; }

int s2_link_open(void)
{
    s2_link *l = s2_link_now();
    memset(l, 0, sizeof *l);
    if (!link_open()) return 1;
    l->open = 1;
    l->nodes = 1;
    address_make(l->own, link_me());
    memcpy(l->node[0], l->own, sizeof l->own);
    return 0;
}

void s2_link_close(void)
{
    s2_link *l = s2_link_now();
    if (l->open) printf("Screamer 2 link: left, players=%d steps=%d sent_again=%u\n", l->nodes, l->step, l->resent);
    link_close();
    memset(l, 0, sizeof *l);
}

void s2_link_address(uint8_t to[S2_LINK_ADDRESS]) { memcpy(to, s2_link_now()->own, S2_LINK_ADDRESS); }

int s2_link_find(const uint8_t *address)
{
    const s2_link *l = s2_link_now();
    for (int i = 0; i < l->nodes; i++) if (!memcmp(l->node[i], address, S2_LINK_ADDRESS)) return i;
    return -1;
}

void s2_link_sort(void)
{
    s2_link *l = s2_link_now();
    for (int i = 1; i < l->nodes; i++)
        for (int k = i; k && memcmp(l->node[k - 1], l->node[k], S2_LINK_ADDRESS) > 0; k--) {
            uint8_t t[S2_LINK_ADDRESS];
            memcpy(t, l->node[k], sizeof t); memcpy(l->node[k], l->node[k - 1], sizeof t); memcpy(l->node[k - 1], t, sizeof t);
        }
    const int me = s2_link_find(l->own);
    l->me = me < 0 ? 0 : me;
}

int s2_link_add(const uint8_t *address)
{
    s2_link *l = s2_link_now();
    uint8_t whole[S2_LINK_ADDRESS];
    address_make(whole, address_number(address));
    if (memcmp(whole, address, sizeof whole)) return 2;          /* (no address of ours) */
    if (s2_link_find(address) >= 0) return 1;
    if (l->nodes == S2_LINK_NODES) return 2;
    memcpy(l->node[l->nodes++], address, S2_LINK_ADDRESS);
    return 0;
}

void s2_link_remove(int node)
{
    s2_link *l = s2_link_now();
    if (node < 0 || node >= l->nodes) return;
    l->nodes--;
    memmove(l->node[node], l->node[node + 1], (size_t)(l->nodes - node) * S2_LINK_ADDRESS);
}

int s2_link_adopt(const uint8_t (*address)[S2_LINK_ADDRESS], int count)
{
    s2_link *l = s2_link_now();
    int mine = 0;
    for (int k = 0; k < count; k++) mine |= !memcmp(address[k], l->own, S2_LINK_ADDRESS);
    for (int i = l->nodes - 1; i >= 0; i--) {
        int named = 0;
        for (int k = 0; k < count; k++) named |= !memcmp(address[k], l->node[i], S2_LINK_ADDRESS);
        if (mine ? !named : named) s2_link_remove(i);         /* (not one of them: they have gone, the others are still here) */
    }
    if (mine) for (int k = 0; k < count; k++) (void)s2_link_add(address[k]);
    s2_link_sort();
    return mine;
}

/* What comes from another machine is only taken when it can be meant: these words choose among
   the game's own cars, badges and set-ups. */
static int word(const uint8_t *record, int at) { int32_t v; memcpy(&v, record + at, sizeof v); return v; }
static int can_be_meant(const uint8_t *record, unsigned from)
{
    uint8_t address[S2_LINK_ADDRESS];
    address_make(address, from);
    if (memcmp(record + 0xc8, address, sizeof address)) return 0;
    if (word(record, 0xc) < 0 || word(record, 0xc) > 4 || word(record, 0x10) < 0 || word(record, 0x10) > 3) return 0;
    if ((word(record, 0x14) & 0xff) > 3 || word(record, 0x14) >> 8 < 0 || word(record, 0x14) >> 8 > 4) return 0;
    if (word(record, 0x50) < 0 || word(record, 0x50) > S2_LINK_NODES || record[0x1b]) return 0;
    for (int k = 0; k < 6; k++) if (word(record, 0x28 + 4 * k) < -1 || word(record, 0x28 + 4 * k) > 4) return 0;
    return 1;
}

int s2_link_receive(uint8_t *record)
{
    unsigned from;
    uint8_t in[LINK_PACKET];
    for (size_t size; (size = link_receive(&from, in, sizeof in)); )
        if (size == S2_LINK_RECORD && can_be_meant(in, from)) { memcpy(record, in, S2_LINK_RECORD); return 1; }
    return 0;                                        /* (a race's word that came late is nobody's) */
}

void s2_link_send(const void *bytes, size_t size, int node)
{
    const s2_link *l = s2_link_now();
    if (node == 9) link_send(LINK_ALL, bytes, size);
    else if (node >= 0 && node < l->nodes) link_send(address_number(l->node[node]), bytes, size);
}

void s2_link_race_begin(int players)
{
    s2_link *l = s2_link_now();
    l->players = players < S2_LINK_PLAYERS ? players : S2_LINK_PLAYERS;
    memset(l->now, 0, sizeof l->now); memset(&l->before, 0, sizeof l->before);
    l->step = 0; l->busy = 0; l->here = l->gone = 0;
    l->over = l->taken = 0; l->wait = 4.0f;
}

/* (one packet for all, not one each: the host then has it for himself and for the others in the same
   moment, and nobody can be a frame further while somebody still waits for this one) */
static void others(const void *bytes, size_t size) { s2_link_send(bytes, size, 9); }

/* 0x31c40: this player's words to the others, and theirs; again after 0x28 hundredths or so, the
   ones before too, in case somebody still needs them.  Who has not answered after so many times
   is out of the race, and so is who says that he leaves. */
int s2_link_race(int tag, int retries, const s2_link_words *mine)
{
    s2_link *l = s2_link_now();
    const unsigned all = (1u << l->players) - 1;
    s2_link_words *own = &l->now[l->me];
    unsigned from;
    union { s2_link_words w; uint8_t bytes[LINK_PACKET]; } in;
    if (!l->busy) {
        *own = *mine; own->unused = 0; own->tag = tag; own->step = l->step; own->number = l->me;
        l->here = 1u << l->me; l->retries = 0;
        others(own, sizeof *own);
        l->since = ticks_now(); l->busy = 1;
    }
    for (;;) {
        if (!link_here()) l->gone |= all & ~(1u << l->me);
        const uint32_t now = ticks_now();
        if (now - l->since > 0x28 + (now & 3)) {
            l->since = now; l->resent++;
            if (l->before.tag) others(&l->before, sizeof l->before);
            others(own, sizeof *own);
            if (++l->retries > retries) l->gone |= all & ~l->here;
        }
        while (((l->here | l->gone) & all) != all) {
            const size_t size = link_receive(&from, &in, sizeof in);
            if (!size) break;
            uint8_t address[S2_LINK_ADDRESS];
            address_make(address, from);
            const int at = s2_link_find(address);
            if (size != sizeof in.w || at < 0 || at >= l->players || at == l->me || in.w.step != l->step) continue;
            if (in.w.tag != S2_LINK_RACE_BEGIN && in.w.tag != S2_LINK_RACE_FRAME && in.w.tag != S2_LINK_RACE_END) continue;
            /* (what comes from another machine is only taken as far as it means something here) */
            for (int k = 0; k < 6; k++) in.w.control[k] = in.w.control[k] < -1023 ? -1023 : in.w.control[k] > 1023 ? 1023 : in.w.control[k];
            if (!(in.w.every >= 0.001f && in.w.every <= 0.25f)) in.w.every = own->every;
            if (!(in.w.raw >= 0.001f && in.w.raw <= 0.25f)) in.w.raw = own->raw;
            l->now[at] = in.w;
            l->here |= 1u << at;
            if (in.w.tag == S2_LINK_RACE_END) l->gone |= 1u << at;
        }
        if (((l->here | l->gone) & all) == all) {
            l->before = *own; l->step++; l->busy = 0;
            return S2_LINK_DONE;
        }
        if (!link_wait()) return S2_LINK_WAIT;
    }
}

const s2_link_words *s2_link_lead(void)
{
    const s2_link *l = s2_link_now();
    int i = 0;
    while (i < l->me && l->gone >> i & 1) i++;
    return &l->now[i];
}
