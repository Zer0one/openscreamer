#ifndef OPENSCREAMER_RALLY_SB16_H
#define OPENSCREAMER_RALLY_SB16_H

/* Italian STARTL 0xd9706..0xd97d0. HMI keeps the signed high word
 * before doubling. Its full-level path bypasses the multiplier. */
typedef struct { int left, right; } rally_sb16_levels;

static inline int rally_sb16_product(int value, int gain)
{
    return 2 * ((value * gain) >> 16);
}

static inline rally_sb16_levels rally_sb16_voice(int volume, int master, int pan)
{
    int left = volume, right = volume;
    if (pan != 32768) {
        left = rally_sb16_product(volume, pan < 32768 ? 32767 : 65535 - pan);
        right = rally_sb16_product(volume, pan < 32768 ? pan : 32767);
    }
    if (master < 0x7ff0) {
        left = rally_sb16_product(left, master);
        right = rally_sb16_product(right, master);
    } else if (left >= 0x7ff0 && right >= 0x7ff0) {
        left = right = 32768;
    }
    return (rally_sb16_levels){left, right};
}

static inline int rally_sb16_output(int sum)
{
    return sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum;
}
#endif
