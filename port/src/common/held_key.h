/* held_key.h - a key held down goes on by itself, as a PC's keyboard repeats it.
 *
 * The three games' CD players leave the keyboard's own repeat as they find it: half a second, then
 * 10.9 a second.  The host's repeats are not used -- a controller and a libretro frontend have
 * none -- so the keyboard and the controller go at the same pace in both programs. */
#ifndef OPENSCREAMER_HELD_KEY_H
#define OPENSCREAMER_HELD_KEY_H

#include "engine/keys.h"

typedef struct { int key; float again; } held_key;

static inline void held_key_down(held_key *h, int key) { h->key = key; h->again = 0.5f; }

/* an event: the key let go, or the window left */
static inline void held_key_event(held_key *h, const os_event *ev)
{
    if (ev->type == OS_EVENT_FOCUS_LOST || (ev->type == OS_EVENT_KEY_UP && ev->key == h->key)) h->key = 0;
}

/* `dt` seconds on: the key, when it is to act once more; 0 */
static inline int held_key_due(held_key *h, float dt)
{
    if (!h->key || (h->again -= dt) > 0.0f) return 0;
    h->again += 1.0f / 10.9f;
    return h->key;
}

#endif
