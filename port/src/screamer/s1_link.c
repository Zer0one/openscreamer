/*
 * s1_link.c - Screamer's network game (s1_link.h).  The rules, the times and the numbers are
 * STARTL's: 0x2d654 the list, 0x2db92 the page of those who wait for the track, 0x1ead0 the
 * exchange of a race's picture.
 *
 * ITS FAULTS ARE CORRECTED WHERE `fixes` IS SET (host/settings.h, network_fixes: the choice of
 * whoever starts the game goes with the start, and all follow it), and are as they were where not:
 *   whoever leaves a race with Esc, or because his time is over, says so, and the others go on at
 *     once: the original says nothing, and all of them stand still until he counts as silent
 *     (more than three seconds);
 *   when the one who chooses the track is gone without a word, the others go back to the menu, as
 *     they can with Esc: the original waits for him for ever and takes no key;
 *   whoever starts, and whoever has chosen the track, says which players are in it, so that nobody
 *     waits for one the others have not seen.
 * THREE THINGS ARE SO IN EITHER CASE, being the line's and not the game's: the three places where
 * the original waits inside a loop of its own -- the draw of who chooses, the race's beginning, a
 * picture's records -- are left and come back to at every picture; when the host's session is over
 * the others are gone at once, for no packet can come any more; and the first player is who has the
 * lowest number, the session's host, as IPX's lowest address was.
 */
#include <string.h>

#include "common/maths.h"
#include "host/clock.h"
#include "host/link.h"
#include "host/message.h"
#include "host/settings.h"
#include "screamer/s1_link.h"

enum { WAIT = 0x50, SILENT = 4 * WAIT };           /* hundredths: until a record is sent again; three times, and he is gone */

static uint32_t ticks_now(void) { return (uint32_t)(host_ms() / 10); }
static int within(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
static float inside(float v, float most) { return v >= -most && v <= most ? v : 0.0f; }

/* what comes from another machine is only taken as far as it means something here */
static void word_take(s1_link_word *to, const s1_link_word *from)
{
    *to = *from;
    to->car = within(to->car, 0, 12);
    to->track = within(to->track, 0, 11);
    to->difficulty = within(to->difficulty, 0, 4);
    to->laps = within(to->laps, 1, 25);
    to->cheat &= 0x37;
    to->fixes = to->fixes != 0;
    to->physics = screamer_physics_of(to->physics);
    to->count = within(to->count, 0, S1_LINK_PLAYERS);
    to->name[3] = 0;
    for (int i = 0; to->name[i]; i++) if (to->name[i] < 'A' || to->name[i] > 'Z') to->name[i] = 'A';
}

static void car_take(s1_link_car *to, const s1_link_car *from)
{
    *to = *from;
    to->look &= 0xf000;
    if (to->env != 0x8000 && to->env != 0xff00) to->env = 0;
    to->laps = within(to->laps, 0, 25);
    to->place = within(to->place, 1, S1_LINK_PLAYERS);
    to->progress = inside(to->progress, 1.0e6f);
    to->time = inside(to->time, 1.0e6f);
    to->push_x = inside(to->push_x, 1.0f); to->push_y = inside(to->push_y, 1.0f);
    to->x = inside(to->x, 1.0e7f); to->y = inside(to->y, 1.0e7f); to->z = inside(to->z, 1.0e7f);
    to->pitch = inside(to->pitch, 1.0e3f); to->yaw = inside(to->yaw, 1.0e3f); to->roll = inside(to->roll, 1.0e3f);
    to->shadow = inside(to->shadow, 1.0e7f);
    to->shadow_pitch = inside(to->shadow_pitch, 1.0e3f); to->shadow_roll = inside(to->shadow_roll, 1.0e3f);
}

static int find(const s1_link *l, uint32_t who)
{
    for (int i = 0; i < l->players; i++) if (l->who[i] == who) return i;
    return -1;
}

static int named(const s1_link_word *w, uint32_t who)
{
    for (int i = 0; i < w->count; i++) if (w->who[i] == who) return 1;
    return 0;
}

/* the list is by the machines' numbers */
static int add(s1_link *l, uint32_t who)
{
    int at = l->players++;
    while (at && l->who[at - 1] > who) { l->who[at] = l->who[at - 1]; l->player[at] = l->player[at - 1]; at--; }
    l->who[at] = who;
    l->player[at] = (s1_link_word){ 0 };
    l->me = find(l, link_me());
    return at;
}

static void take_out(s1_link *l, int at)
{
    l->players--;
    for (int i = at; i < l->players; i++) { l->who[i] = l->who[i + 1]; l->player[i] = l->player[i + 1]; }
    l->me = find(l, link_me());
}

/* the players are those `w` names.  0: this one is not among them */
static int players_are(s1_link *l, const s1_link_word *w)
{
    if (!named(w, link_me())) return 0;
    for (int i = l->players - 1; i >= 0; i--) if (!named(w, l->who[i])) take_out(l, i);
    for (int i = 0; i < w->count; i++) if (find(l, w->who[i]) < 0 && l->players < S1_LINK_PLAYERS) add(l, w->who[i]);
    return 1;
}

/* this player's word, to everybody */
static void say(s1_link *l, const s1_link_word *mine, int type)
{
    s1_link_word *w = &l->player[l->me];
    *w = *mine;
    w->type = type;
    w->fixes = l->fixes; w->physics = l->physics;
    w->count = l->players;
    memcpy(w->who, l->who, sizeof w->who);
    link_send(LINK_ALL, w, sizeof *w);
}

int s1_link_open(s1_link *l)
{
    *l = (s1_link){ 0 };
    if (!link_open()) return 0;
    l->open = 1;
    add(l, link_me());
    return 1;
}

void s1_link_leave(s1_link *l, int tell)
{
    if (l->open) {
        const s1_link_word bye = { .type = S1_LINK_BYE };
        if (tell) link_send(LINK_ALL, &bye, sizeof bye);
        printf("Screamer link: left, players=%d steps=%d sent_again=%u\n", l->players, l->step, l->resent);
    }
    link_close();
    *l = (s1_link){ 0 };
}

/* the next word of the menu; 0: there is none for now.  What is no such word is passed over */
static int word_next(s1_link_word *w, unsigned *from)
{
    union { s1_link_word w; unsigned char bytes[LINK_PACKET]; } in;
    for (size_t size; (size = link_receive(from, &in, sizeof in)) != 0;)
        if (size == sizeof in.w && *from != link_me()) { word_take(w, &in.w); return 1; }
    return 0;
}

int s1_link_lobby(s1_link *l, const s1_link_word *mine)
{
    unsigned from;
    s1_link_word w;
    if (!link_here()) return S1_LINK_LEFT;
    say(l, mine, S1_LINK_HERE);
    while (word_next(&w, &from)) {
        int at = find(l, from);
        if (w.type == S1_LINK_BYE) { if (at >= 0) take_out(l, at); }
        else if (w.type == S1_LINK_HERE) {
            if (w.count >= S1_LINK_PLAYERS && !named(&w, link_me())) return S1_LINK_LEFT;
            if (at < 0) { if (l->players == S1_LINK_PLAYERS) continue; at = add(l, from); }
            l->player[at] = w;
        } else if (w.type == S1_LINK_START && at >= 0) {
            if (w.fixes && !players_are(l, &w)) {       /* (they play without this one) */
                for (int i = l->players - 1; i >= 0; i--) if (named(&w, l->who[i])) take_out(l, i);
                continue;
            }
            l->started = 1; l->fixes = w.fixes; l->physics = w.physics; l->heard = ticks_now();
            return S1_LINK_DONE;
        }
        else if (w.type == S1_LINK_TRACK && l->players < 2) return S1_LINK_LEFT;    /* 0x2d8ea: they have begun */
    }
    return S1_LINK_WAIT;
}

void s1_link_start(s1_link *l, const s1_link_word *mine, int fixes, int physics)
{
    l->started = 1; l->fixes = fixes; l->physics = physics; l->heard = ticks_now();
    say(l, mine, S1_LINK_START);
}

int s1_link_chooses(const s1_link *l) { return l->chosen && l->chooser == l->who[l->me]; }

const s1_link_word *s1_link_chooser(const s1_link *l)
{
    const int at = l->chosen ? find(l, l->chooser) : -1;
    return at < 0 ? NULL : &l->player[at];
}

int s1_link_choose(s1_link *l, const s1_link_word *mine)
{
    unsigned from;
    s1_link_word w;
    if (!link_here()) return S1_LINK_LEFT;
    if (!l->chosen && !l->me) {                          /* the first of the list draws: the clock is the lot */
        int lot = (int)(ticks_now() & 7);
        if (lot >= l->players) lot = l->players - ((lot & 1) + 1);
        s1_link_word drawn = *mine;
        drawn.track = lot;
        l->chosen = 1; l->chooser = l->who[lot];
        say(l, &drawn, S1_LINK_CHOOSER);
        l->player[0].track = mine->track;
    }
    while (word_next(&w, &from)) {
        const int at = find(l, from);
        if (at < 0) continue;
        if (w.type == S1_LINK_BYE) {
            if (l->chosen && l->chooser == from) return S1_LINK_LEFT;
            if (l->fixes) take_out(l, at);
            if (l->players < 2) return S1_LINK_LEFT;
        } else if (w.type == S1_LINK_CHOOSER && !l->chosen) {
            l->chosen = 1; l->chooser = l->who[within(w.track, 0, l->players - 1)];
            l->fixes = w.fixes; l->physics = w.physics;  /* (two started in one moment: as the first player has it) */
            l->heard = ticks_now();
        } else if ((w.type == S1_LINK_TRACK || w.type == S1_LINK_GO) && !s1_link_chooses(l)) {
            l->chosen = 1; l->chooser = from;
            l->player[at] = w;
            l->heard = ticks_now();
            if (w.type != S1_LINK_GO) continue;
            if (l->fixes && !players_are(l, &w)) return S1_LINK_LEFT;
            l->race = w;
            return S1_LINK_DONE;
        }
    }
    if (s1_link_chooses(l)) say(l, mine, S1_LINK_TRACK);
    else if (l->fixes && ticks_now() - l->heard > SILENT) return S1_LINK_LEFT;
    return S1_LINK_WAIT;
}

void s1_link_go(s1_link *l, const s1_link_word *mine)
{
    say(l, mine, S1_LINK_GO);
    l->race = l->player[l->me];
}

void s1_link_race_begin(s1_link *l)
{
    l->racing = 1; l->step = 0; l->busy = 0;
    l->gone = l->finished = 0;
    memset(l->now, 0, sizeof l->now);
    l->before = (s1_link_car){ .step = -1 };
}

/* One packet for all, not one each: the host then has it for himself and for the others in the same
   moment, and nobody can be a step further while somebody still waits for this one. */
static void others(const s1_link_car *car) { link_send(LINK_ALL, car, sizeof *car); }

void s1_link_race_say(s1_link *l, const s1_link_car *mine)
{
    s1_link_car *own = &l->now[l->me];
    if (l->busy) return;
    *own = *mine;
    own->step = l->step;
    l->here = 1u << l->me; l->retries = 0;
    others(own);
    l->since = ticks_now(); l->busy = 1;
}

int s1_link_race(s1_link *l, int retries, const s1_link_car *mine)
{
    const unsigned all = (1u << l->players) - 1;
    unsigned from;
    union { s1_link_car c; s1_link_word w; unsigned char bytes[LINK_PACKET]; } in;
    s1_link_race_say(l, mine);
    const s1_link_car *own = &l->now[l->me];
    /* Nobody waits for one who is at the end, so he may fall behind: he takes the newest there is. */
    const int over = (own->flags & S1_LINK_FINISHED) != 0;
    for (;;) {
        if (!link_here()) l->gone |= all & ~(1u << l->me);
        const uint32_t now = ticks_now();
        if (now - l->since > WAIT + (now & 3)) {
            l->since = now; l->resent++;
            if (l->before.step >= 0) others(&l->before);
            others(own);
            if (++l->retries > retries) l->gone |= all & ~(l->here | l->finished);
        }
        while (over || ((l->here | l->gone | l->finished) & all) != all) {
            const size_t size = link_receive(&from, &in, sizeof in);
            if (!size) break;
            const int at = find(l, from);
            if (at < 0 || at == l->me || l->gone >> at & 1) continue;
            if (size == sizeof in.w && in.w.type == S1_LINK_BYE) { if (!(l->finished >> at & 1)) l->gone |= 1u << at; continue; }
            if (size != sizeof in.c || (over ? in.c.step < l->step : in.c.step != l->step)) continue;
            car_take(&l->now[at], &in.c);
            l->here |= 1u << at;
            if (over) l->step = in.c.step;
            if (in.c.flags & S1_LINK_FINISHED) l->finished |= 1u << at;
        }
        if (((l->here | l->gone | l->finished) & all) == all) {
            l->before = *own; l->step++; l->busy = 0;
            return S1_LINK_DONE;
        }
        if (!link_wait()) return S1_LINK_WAIT;
    }
}
