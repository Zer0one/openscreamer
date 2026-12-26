#ifndef OS_SERIES_SOUND_POSITION_H
#define OS_SERIES_SOUND_POSITION_H

#include "common/maths.h"
#include <stdint.h>

/* Shared S2/Rally place of a sound: the driver's parameters from S2 0xaf168 and
 * Rally 0xa9278, the same sums. The host keeps the previous horizontal distance
 * for each playing voice. The frequency is truncated as the DOS runtime does it
 * (FISTP with masked exceptions: integer indefinite for what an int cannot hold). */
typedef struct {
    int frequency, volume, pan;
} voice_levels;

static inline voice_levels positional_sound(float *previous, int dx, int dz,
    float pan_heading, int range, float octaves, int sample_rate, int sample_volume)
{
    float distance = (float)hypot((double)dx, (double)dz);
    float last = *previous < 0 ? distance : *previous;
    *previous = distance;
    if (distance >= range)
        return (voice_levels){11025, 0, 32768};

    int base = (int)(sample_rate * exp2((double)octaves));
    const double pitched = base + 5.0 * base * ((double)last - distance) / range;
    int frequency = pitched > -2147483649.0 && pitched < 2147483648.0 ? (int32_t)pitched : INT32_MIN;
    double gain = (range - (double)distance) / range;
    float lateral = (float)(dx * (double)cosf(pan_heading) + dz * (double)sinf(pan_heading));
    int pan = (int)(32768.0 - 32767.0 * cos((1.0 + (double)lateral / range) * 1.87));
    return (voice_levels){frequency, (int)(sample_volume * (gain * gain)), pan};
}

#endif
