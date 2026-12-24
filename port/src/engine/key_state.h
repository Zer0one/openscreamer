/* A held key and a short press are separate facts. A down/up pair received
 * together must be visible for one frame; the next frame sees the release.
 * No window system or frontend types belong here. */
#ifndef OS_KEY_STATE_H
#define OS_KEY_STATE_H
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t held[128], pressed[128]; } os_key_state;

static inline void os_keys_begin(os_key_state *keys)
{
    memset(keys->pressed, 0, sizeof keys->pressed);
}

static inline void os_keys_event(os_key_state *keys, unsigned key, int down)
{
    if (key >= sizeof keys->held) return;
    keys->held[key] = (uint8_t)!!down;
    if (down) keys->pressed[key] = 1;
}

static inline void os_keys_read(const os_key_state *keys, uint8_t out[128])
{
    for (unsigned i = 0; i < 128; ++i) out[i] = keys->held[i] | keys->pressed[i];
}
#endif
