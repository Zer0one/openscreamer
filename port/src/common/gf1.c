/*
 * gf1.c - the wavetable chip of a Gravis UltraSound in software: voices that play samples out of the
 * card's own memory, each with a volume that goes from one value to another by itself.
 *
 * THE MODEL IS 86Box's (src/sound/snd_gus.c, revision 914848ad8348 of 29 December 2026; GPL 2 or
 * later; Sarah Walker, Miran Grca, win2kgamer, mr b0nk 500 and the authors of the 86Box project).  It
 * is cut down here to what the game's driver asks of the chip (music_gravis.c): the 8-bit samples LOADPATS
 * leaves in the card, the 24 voices it sets, no ports, timers, DMA, recording or InterWave.  What
 * a voice sounds like is unchanged by it.
 */
#include <string.h>
#include "common/gf1.h"
#include "engine/state.h"

/* a voice's control register, and its volume ramp's: the same bits */
enum { STOPPED = 1, STOP = 2, ROLL_ON = 4, LOOP = 8, BOTH_WAYS = 0x10, ASK = 0x20, BACKWARDS = 0x40 };

typedef struct {
    int32_t at, start, end;                             /* in the memory, 20.9 */
    int32_t volume, volume_start, volume_end, volume_step;      /* the upper 12 bits of 22 count */
    uint16_t pitch;
    uint8_t control, ramp, pan, wave_asks, ramp_asks;
} chip_voice;

const int8_t *gf1_memory;
static chip_voice g_gf1[GF1_VOICES];
static uint32_t   g_gf1_chosen;
static double     g_gf1_volume[4096];                   /* what a volume's 12 bits come to: 0.0235 dB a step */

static void volumes_make(void)
{
    if (g_gf1_volume[4095] != 0.0) return;
    double out = 1.0;
    for (int i = 4095; i >= 0; i--) { g_gf1_volume[i] = out; out /= 1.002709201; }
}

void gf1_reset(void)
{
    volumes_make();
    memset(g_gf1, 0, sizeof g_gf1);
    for (int i = 0; i < GF1_VOICES; i++) {
        g_gf1[i].control = g_gf1[i].ramp = STOPPED | STOP;
        g_gf1[i].pan = 7;
        g_gf1[i].volume = 5 << 14;                      /* (0x4970: the driver leaves it at the least it uses) */
    }
    g_gf1_chosen = 0;
}

void gf1_voice(unsigned voice) { g_gf1_chosen = voice < GF1_VOICES ? voice : 0; }

void gf1_byte(unsigned reg, unsigned value)
{
    chip_voice *v = &g_gf1[g_gf1_chosen];
    value &= 0xff;
    switch (reg) {
    case 0x00: v->control = value & 0x7f; v->wave_asks = (value & 0xa0) == 0xa0; break;
    case 0x06: v->volume_step = (int32_t)((value & 63) << 10 >> 3 * (value >> 6)); break;
    case 0x07: v->volume_start = (int32_t)(value << 14); break;
    case 0x08: v->volume_end = (int32_t)(value << 14); break;
    case 0x0c: v->pan = value & 15; break;
    case 0x0d: v->ramp = value & 0x7f; v->ramp_asks = (value & 0xa0) == 0xa0; break;
    default: break;
    }
}

void gf1_word(unsigned reg, unsigned value)
{
    chip_voice *v = &g_gf1[g_gf1_chosen];
    const int32_t high = (int32_t)((value & 0x1fff) << 16), low = (int32_t)(value & 0xffff);
    switch (reg) {
    case 0x01: v->pitch = (uint16_t)value; break;
    case 0x02: v->start = high | (v->start & 0xffff); break;
    case 0x03: v->start = (v->start & ~0xffff) | low; break;
    case 0x04: v->end = high | (v->end & 0xffff); break;
    case 0x05: v->end = (v->end & ~0xffff) | low; break;
    case 0x09: v->volume = low << 6; break;
    case 0x0a: v->at = high | (v->at & 0xffff); break;
    case 0x0b: v->at = (v->at & ~0xffff) | low; break;
    default: break;
    }
}

unsigned gf1_volume(void) { return (unsigned)(g_gf1[g_gf1_chosen].volume >> 6) & 0xffff; }
int gf1_ramp_stopped(void) { return (g_gf1[g_gf1_chosen].ramp & (STOPPED | STOP)) != 0; }

int gf1_attention(unsigned *voice, int *wave, int *ramp)
{
    for (unsigned i = 0; i < GF1_VOICES; i++) {
        chip_voice *v = &g_gf1[i];
        if (!v->wave_asks && !v->ramp_asks) continue;
        *voice = i;
        *wave = v->wave_asks;
        /* (as in 86Box: a voice that asks for both is said to ask for the wave alone, and both are answered) */
        *ramp = v->ramp_asks && !v->wave_asks;
        v->wave_asks = v->ramp_asks = 0;
        return 1;
    }
    return 0;
}

/* A place that moves between two others: past an end it turns, begins again or stays, by the control's bits. */
static int32_t moved(int32_t at, int32_t step, int32_t start, int32_t end, uint8_t *control, int may_roll_on, uint8_t *asks)
{
    int32_t past;
    if (*control & BACKWARDS) {
        at -= step;
        if (at > start) return at;
        past = start - at;
    } else {
        at += step;
        if (at < end) return at;
        past = at - end;
    }
    if (*control & LOOP) {
        if (*control & BOTH_WAYS) *control ^= BACKWARDS;
        at = *control & BACKWARDS ? end - past : start + past;
    } else if (!may_roll_on) {
        *control |= STOPPED;
        at = *control & BACKWARDS ? start : end;
    }
    if (*control & ASK) *asks = 1;
    return at;
}

void gf1_frame(int32_t *left, int32_t *right)
{
    int32_t l = 0, r = 0;
    for (int i = 0; i < GF1_VOICES; i++) {
        chip_voice *v = &g_gf1[i];
        if (!(v->control & (STOPPED | STOP))) {
            const int32_t at = v->at >> 9, part = v->at & 511;
            int32_t s = 0;
            if (gf1_memory) {
                s = gf1_memory[at & (GF1_MEMORY - 1)];
                if (v->pitch < 1024) s = (s * (511 - part) + gf1_memory[(at + 1) & (GF1_MEMORY - 1)] * part) >> 9;
            }
            s = (int16_t)(s * 24.0 * g_gf1_volume[v->volume >> 10 & 4095]);
            l += s * (15 - v->pan) / 7;
            r += s * v->pan / 7;
            v->at = moved(v->at, v->pitch >> 1, v->start, v->end, &v->control, v->ramp & ROLL_ON, &v->wave_asks);
        }
        if (!(v->ramp & (STOPPED | STOP)))
            v->volume = moved(v->volume, v->volume_step, v->volume_start, v->volume_end, &v->ramp, 0, &v->ramp_asks);
    }
    *left = l;
    *right = r;
}

void gf1_state_list(os_state *io)
{
    volumes_make();                                     /* (a state may come before the chip is first asked for) */
    os_state_var(io, g_gf1);
    os_state_var(io, g_gf1_chosen);
}
