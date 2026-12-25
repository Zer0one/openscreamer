/* s1_draw_transform.h - what Screamer's engine works out otherwise than its sequels': the way back from a turn */
#ifndef OPENSCREAMER_S1_DRAW_TRANSFORM_H
#define OPENSCREAMER_S1_DRAW_TRANSFORM_H

#include "common/maths.h"
#include "screamerrally/sr_draw_transform.h"

/* An angle the game keeps from 0 to a whole turn, cut (0x22bcc's callers).  The port keeps it halved
   about 0, with the turn's own rounding: the thousandth of a step gives that back. */
static inline int s1_heading(float radians)
{
    return (int)floor((double)radians * (1024.0 / M_PI) + 0.001) & 2047;
}

/* STARTL 0x8b360: the turn itself is the sequels' (0x81d90, sr_rotation_make), but where they lay the
   finished matrix on its side Screamer works out the way back by itself, 0x81e34, from the table at
   2047 less each angle -- one step short of the angle turned round -- and rounds its own products. */
static inline sr_rotation s1_rotation_inverse(const int angles[3])
{
    const int16_t *pitch = sr_turn_table[(2047 - angles[0]) & 2047], *yaw = sr_turn_table[(2047 - angles[1]) & 2047],
                  *roll = sr_turn_table[(2047 - angles[2]) & 2047];
    const int sp = pitch[0], cp = pitch[1], sy = yaw[0], cy = yaw[1], sr = roll[0], cr = roll[1];
    const int a = sp * sy >> 14, b = sp * cy >> 14;
    return (sr_rotation){{
        { (cy * cr + a * sr) >> 14, (cy * sr - a * cr) >> 14, sy * cp >> 14 },
        { -(cp * sr >> 14), cp * cr >> 14, sp },
        { (b * sr - sy * cr) >> 14, (-(sy * sr) - b * cr) >> 14, cp * cy >> 14 }
    }};
}

/* 0x83511: the eye, from which the faces turned away and the order of the others are told, is first
   moved a fifth further from the block's middle; not when one of the three does not fit 32 bits. */
static inline void s1_eye_stretch(int eye[3])
{
    int out[3];
    for (int i = 0; i < 3; i++) {
        const int64_t v = (int64_t)eye[i] * 0x13333;
        if (v != (int32_t)v) return;
        out[i] = (int32_t)v >> 16;
    }
    for (int i = 0; i < 3; i++) eye[i] = out[i];
}
#endif
