#ifndef RALLY_CONTROL_SAMPLER_H
#define RALLY_CONTROL_SAMPLER_H

#include <stdint.h>
#include "common/maths.h"

typedef struct {
    int32_t enabled, axis_binding, kind, slot, axis, polarity, value;
} rally_binding;

typedef struct {
    int32_t detected, centre, idle_midpoint, idle_span, port;
    float positive, negative;
} rally_axis_calibration;

typedef struct {
    rally_binding bank[2][6];
    rally_axis_calibration calibration[4][10];
    int32_t port[10];
} rally_control_file;

_Static_assert(sizeof(rally_control_file) == 1496, "Rally control file layout");

typedef struct {
    int (*axis_ticks)(int port, int axis, int *ticks);
    int (*buttons)(int port);
} rally_gameport;

/* STARTL 0x29290. The two bindings for a pedal or steering axis share
 * the first converted word, including its sensitivity and switch mode. */
static inline void rally_sample_bank(const rally_control_file *file, int player,
                                     const int keys[6], const rally_gameport *device,
                                     int32_t words[6])
{
    const rally_binding *bank = file->bank[player];
    for (int i = 0; i < 6; ++i) {
        const rally_binding *b = bank+i;
        if (b->enabled != 1) continue;
        if (b->kind != 0 && b->kind != 2) {
            words[i] = keys[i] ? 1023 : 0;
            continue;
        }
        words[i] = 0;
        if ((unsigned)b->slot >= 10) continue;
        if (b->axis_binding != 1) {
            if (device->buttons(file->port[b->slot]) & b->value) words[i] = 1023;
            continue;
        }
        if ((unsigned)b->axis >= 4) continue;
        int previous = 0;
        for (; previous < i; ++previous) {
            const rally_binding *p = bank+previous;
            if (p->enabled == 1 && p->axis_binding == 1 && (p->kind == 0 || p->kind == 2) &&
                p->axis == b->axis && p->slot == b->slot) break;
        }
        if (previous < i) {
            words[i] = words[previous];
            continue;
        }
        const rally_axis_calibration *cal = &file->calibration[b->axis][b->slot];
        int ticks;
        if (!device->axis_ticks(cal->port, b->axis, &ticks)) continue;
        int64_t delta = (ticks & 4095) - (int64_t)cal->centre;
        double scaled = delta * (double)(delta > 0 ? cal->positive : cal->negative);
        if (!isfinite(scaled)) continue;
        int v = scaled > 1023 ? 1023 : scaled < -1023 ? -1023 : (int)scaled;
        if (b->kind == 2 && (v > 511 || v < -511)) v = v > 0 ? 1023 : -1023;
        if (v > -102 && v < 102) v = 0;
        if (b->kind == 0 && b->value)
            v = (int32_t)((uint32_t)v * (uint32_t)b->value) / 10;
        words[i] = v;
    }
}

/* The live key bytes at 0x3fef8, one bit a menu command. Every make code,
 * a held key's repeats too, sets a byte (0x3fec4) and a break clears it.
 * 0x3ff99 clears four bytes from the scan code of the arrow just used, so
 * Left (0x4b) takes Right (0x4d) with it and Right takes Down (0x50). The
 * keys stay unseen until their next make. */
static inline void rally_consume_arrow(unsigned command, unsigned *consumed)
{
    if (command == 4) *consumed |= 4|8;
    if (command == 8) *consumed |= 8|2;
}

static inline unsigned rally_live_keys(unsigned down, unsigned *consumed)
{
    *consumed &= down;
    return down & ~*consumed;
}

/* STARTL 0x3045c / 0x302e0. A held binding consumes the poll even
 * when its menu command was already emitted on the previous frame. */
static inline int rally_navigation_mask(const rally_binding bank[6], const int32_t words[6],
                                        unsigned navigation_keys, int allow_accelerator, int *held)
{
    static const int command[] = {16,32,4,8,2,1};
    static const int key_priority[] = {32,16,2,1,4,8,64};
    int next = 0;
    for (int i = 0; bank && i < 6; ++i) {
        const rally_binding *b = bank+i;
        int word = words[i];
        if (b->kind == 1 && (i != 0 || !allow_accelerator)) continue;
        int threshold = b->kind == 0 && b->value ?
                        (int32_t)((uint32_t)b->value * 768u)/10 : 768;
        if ((b->axis_binding == 0 && word != 0) ||
            (b->axis_binding == 1 && (word < 0 ? -(int64_t)word : word) > threshold &&
             (b->polarity < 0) == (word < 0))) {
            next = command[i];
            break;
        }
    }
    if (!next) {
        for (int i = 0; i < 7; ++i)
            if (navigation_keys & key_priority[i]) {
                next = key_priority[i];
                break;
            }
    }
    int changed = next != *held;
    *held = next;
    return changed ? next : 0;
}

#endif
