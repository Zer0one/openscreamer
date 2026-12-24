#ifndef OS_RALLY_INDEXED_H
#define OS_RALLY_INDEXED_H

#include <stdint.h>

/* STARTL 0xbd859 and 0xbd8cc. Either object shade flag forces the keyed
 * span even when the global depth table is disabled. */
static inline int rally_indexed_208_key(int texture_phase, int depth_row_active)
{
    return (texture_phase & 0x60000) != 0 || depth_row_active;
}

/* STARTL 0xbda22 and 0xbdb72. Only indices below 112 select a row
 * of the colour table. The second span also keys out texel zero. */
static inline uint8_t rally_indexed_208(uint8_t source, uint8_t destination,
                                       int key_zero, const uint8_t lookup[112*256])
{
    if (key_zero && source == 0) return destination;
    if (source >= 112) return source;
    return lookup[source * 256u + destination];
}
#endif
