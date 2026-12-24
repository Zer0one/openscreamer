#ifndef OS_RALLY_POSITIONAL_SOUND_H
#define OS_RALLY_POSITIONAL_SOUND_H

#include <math.h>
#include "screamerrally/sr_sim_car.h"

/* Driver parameters from RALLY 0xa9278. The host keeps the
 * previous horizontal distance for each playing voice. */
typedef struct {
    int frequency, volume, pan;
} rally_voice_levels;

static inline rally_voice_levels rally_positional_sound(float *previous, int dx, int dz,
    float pan_heading, int range, float octaves, int sample_rate, int sample_volume)
{
    float distance = (float)hypot((double)dx, (double)dz);
    float last = *previous < 0 ? distance : *previous;
    *previous = distance;
    if (distance >= range)
        return (rally_voice_levels){11025, 0, 32768};

    int base = (int)(sample_rate * exp2((double)octaves));
    int frequency = rally_trunc_i32(base + 5.0 * base * ((double)last - distance) / range);
    double gain = (range - (double)distance) / range;
    float lateral = (float)(dx * (double)cosf(pan_heading) + dz * (double)sinf(pan_heading));
    int pan = (int)(32768.0 - 32767.0 * cos((1.0 + (double)lateral / range) * 1.87));
    return (rally_voice_levels){frequency, (int)(sample_volume * (gain * gain)), pan};
}

#endif
