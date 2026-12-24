#ifndef OS_S2_POSITIONAL_SOUND_H
#define OS_S2_POSITIONAL_SOUND_H

#include "common/maths.h"

/* Driver parameters from S2 0xaf168. The host keeps the
 * previous horizontal distance for each playing voice. */
typedef struct {
    int frequency, volume, pan;
} s2_voice_levels;

static inline s2_voice_levels s2_positional_sound(float *previous, int dx, int dz,
    float pan_heading, int range, float octaves, int sample_rate, int sample_volume)
{
    float distance = (float)hypot((double)dx, (double)dz);
    float last = *previous < 0 ? distance : *previous;
    *previous = distance;
    if (distance >= range)
        return (s2_voice_levels){11025, 0, 32768};

    int base = (int)(sample_rate * exp2((double)octaves));
    int frequency = (int)(base + 5.0 * base * ((double)last - distance) / range);
    double gain = (range - (double)distance) / range;
    float lateral = (float)(dx * (double)cosf(pan_heading) + dz * (double)sinf(pan_heading));
    int pan = (int)(32768.0 - 32767.0 * cos((1.0 + (double)lateral / range) * 1.87));
    return (s2_voice_levels){frequency, (int)(sample_volume * (gain * gain)), pan};
}

#endif
