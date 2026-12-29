/*
 * emu8000.c - the wavetable chip of a Sound Blaster AWE32 in software: 32 voices that play samples
 * out of the card's memory at 44100 Hz, each with a filter, two envelopes and two slow oscillators,
 * and a reverb, a chorus and an equalizer after them.
 *
 * THE MODEL IS 86Box's (src/sound/snd_emu8k.c, revision 914848ad8348 of 29 December 2026; GPL 2 or
 * later; Miran Grca, Sarah Walker and the authors of the 86Box project; its envelopes, filter,
 * interpolation, reverb, chorus and equalizer measured on a card by the AWE32Emu project).  It is cut
 * down here to what the game's driver asks of the chip (music_awe32.c), and works a frame at a time:
 *   - of the reverb the one room the driver sets, "Hall 2", and of the equalizer its one
 *     position, the treble's tenth (the bass is at its flat one): the words the driver writes for them
 *     are kept and not looked at.  The chorus is set by its registers
 *     (the driver's delay is 794 samples and the line here 2048);
 *   - no memory of the card's own beside the sound memory, and so none of the ports that fill it:
 *     the songs use the built-in sounds alone;
 *   - a filter's numbers are worked out again only when its cutoff has moved.
 * What a voice sounds like is unchanged by any of it.
 */
#include <stdlib.h>
#include <string.h>
#include "common/emu8000.h"
#include "common/maths.h"
#include "engine/state.h"

#define PI 3.14159265358979323846

enum { VOICES = 32, ADDRESS = 0xffffff, ROM_WORDS = EMU8000_ROM_BYTES / 2, CHORUS_LINE = 0x800, FULL = 1 << 21 };

enum { ENV_STOPPED, ENV_DELAY, ENV_ATTACK, ENV_HOLD, ENV_SUSTAIN, ENV_RAMP_DOWN, ENV_RAMP_UP };
enum { ATTACK_PENDING = 1, RELEASE_PENDING };

typedef struct {
    int32_t state, delay, hold, phase, value, sustain, attack, ramp, ramp_rest;
} envelope;

typedef struct {
    /* the registers */
    uint16_t pitch_now, pitch_target, volume_target, volume_now;    /* CPF, PTRX, VTFT, CVCF: their upper halves */
    uint8_t  reverb_send, pan_aux, chorus_send, control;            /* PTRX, CSL, CCCA */
    uint16_t cutoff_now, cutoff_target;
    uint32_t z1, z2, psst;
    uint16_t envvol, dcysusv, envval, dcysus, atkhldv, lfo1val, lfo2val, atkhld;
    uint16_t ip, ifatn, pefe, fmmod, tremfrq, fm2frq2;
    /* the voice at work */
    uint16_t trigger_clock;
    uint8_t  trigger_pending, on;
    uint64_t at, loop_start, loop_end;                              /* samples, 32.32 */
    int32_t  slide;                                                 /* the volume on its way to the target */
    envelope vol, mod;
    int64_t  lfo_speed[2];
    uint64_t lfo[2];
    int32_t  lfo_delay[2];
    int32_t  overshoot;                                             /* samples since the attack's end; -1: none */
    double   low, band;                                             /* the filter's two memories */
    double   octaves_target, octaves_now;                           /* the cutoff's modulation */
    double   filter_f, filter_q, filter_for;                        /* the filter's numbers, and for which modulation ... */
    int32_t  filter_ok;                                             /* ... if since the last write of its registers */
} voice;

typedef struct {
    voice    v[VOICES];
    double   treble[5];                 /* the equalizer's treble, set at the reset */
    uint16_t hwcf1, hwcf2, hwcf3;
    uint32_t hwcf4, hwcf5, hwcf6, hwcf7, smalr, smarr, smalw, smarw;
    uint16_t init[4][32];
    uint16_t clock;
    int32_t  reg, chan;
    double   eq[2][2];
    /* the chorus */
    int32_t  ch_write, ch_feedback, ch_delay, ch_depth;
    double   ch_right;
    uint64_t ch_step, ch_at;
    int32_t  ch_line[CHORUS_LINE];
    /* the reverb */
    float    comb[2][8][1664], comb_store[2][8], pass[2][4][600], early[2400];
    int32_t  comb_at[2][8], pass_at[2][4], early_at;
} chip;

static chip     g_chip;
static int16_t *g_emu_rom;

/* ------------------------------------------------------------- the tables */

static int    g_emu_tables;
static double g_emu_step[4096];             /* 2^(i/4096): a pitch's place in its octave */
static uint32_t g_emu_mantissa[4096];       /* the volume's, of an octave downwards */
static int64_t g_emu_lfo_speed[256];

/* the rates are "floating" numbers of 7 bits: 1..16, 17..32, then steps twice as wide every 16 */
static int rate_divisor(unsigned rate)
{
    if (rate <= 16) return (int)rate;
    const unsigned code = rate - 1;
    return (int)(((code & 15) + 17) << ((code >> 4) - 1));
}

static int32_t attack_step(unsigned rate)
{
    if (!rate) return 0;
    const float ms = (float)(11878.0 / rate_divisor(rate));
    const int32_t samples = (int32_t)(44.1 * ms);
    return samples ? FULL / samples : 0;
}

/* a decay's step, in 1/65536: 100 dB in 47513 ms / divisor, FULL being 96 dB */
static int32_t decay_step(unsigned rate)
{
    if (!rate) return 0;
    const double db = 100.0 / (47.513 / rate_divisor(rate));
    return (int32_t)(db / 44100.0 * ((double)FULL / 96.0) * 65536.0 + 0.5);
}

static void tables_make(void)
{
    if (g_emu_tables) return;
    g_emu_tables = 1;
    for (int i = 0; i < 4096; i++) {
        g_emu_step[i] = exp2(i / 4096.0);
        g_emu_mantissa[i] = (uint32_t)(65536.0 * exp2(-i / 4096.0));
    }
    double hz = 0.01;
    for (int i = 0; i < 256; i++) { g_emu_lfo_speed[i] = (int64_t)(hz * 65536.0 / 44100.0 * 65536.0 * 65536.0); hz += 0.042; }
}

static void treble_make(void)
{
    /* the treble's shelf: +7.9 dB, 2457 Hz, slope 0.5 */
    const double a = pow(10.0, 7.90 / 40.0), w = 2.0 * PI * 2457.0 / 44100.0, c = cos(w);
    const double sq = 2.0 * sqrt(a) * (sin(w) / 2.0 * sqrt((a + 1.0 / a) * (1.0 / 0.5 - 1.0) + 2.0));
    const double a0 = (a + 1) - (a - 1) * c + sq;
    g_chip.treble[0] = a * ((a + 1) + (a - 1) * c + sq) / a0;
    g_chip.treble[1] = -2 * a * ((a - 1) + (a + 1) * c) / a0;
    g_chip.treble[2] = a * ((a + 1) + (a - 1) * c - sq) / a0;
    g_chip.treble[3] = 2 * ((a - 1) - (a + 1) * c) / a0;
    g_chip.treble[4] = ((a + 1) - (a - 1) * c - sq) / a0;
}

/* a pitch register as a step through the samples, 32.32: 0xe000 is the sample's own, 0x1000 an octave; 0 stands still */
static uint64_t pitch_step(int pitch)
{
    if (!pitch) return 0;
    const int octave = pitch >> 12;                                         /* 14 is the middle */
    return (uint64_t)(g_emu_step[pitch & 0xfff] * (double)((uint64_t)1 << (18 + octave)));
}

/* a triangle from 0, up first: +-32768 */
static int32_t triangle(uint64_t phase)
{
    const int d = (int)((phase >> 32) + 16384) & 65535;
    return d >= 32768 ? 32768 + (32768 - d) * 2 : d * 2 - 32768;
}

/* ------------------------------------------------------------- a voice */

/* The volume's attack is a phase of 14 bits; straight pieces in logarithm, as read off the card.
   What comes out is an attenuation in 1/4096 of an octave. */
static int32_t attack_attenuation(int32_t phase)
{
    if (phase >= 8192) return (16384 - phase) >> 1;
    if (phase >= 4096) return 12288 - phase;
    if (phase >= 2048) return 24576 - 4 * phase;
    if (phase >= 1024) return 49152 - 16 * phase;
    if (phase >= 512) return 65536 - 32 * phase;
    return 81920 - 64 * phase;
}

/* the other envelope's attack is a strong curve */
static int32_t mod_attack(int32_t phase)
{
    double x = (double)phase / FULL;
    x = x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x;
    return (int32_t)((1.0 - pow(1.0 - x, 13.5)) * FULL);
}

static int32_t ramp_step(envelope *e)
{
    const int64_t s = (int64_t)e->ramp + e->ramp_rest;
    e->ramp_rest = (int32_t)(s & 0xffff);
    return (int32_t)(s >> 16);
}

/* the volume a little over its height for 0.4 s after the attack, as measured: every 50 ms */
static int32_t overshoot_q12(int32_t samples)
{
    static const double over[9] = { 0.075, 0.081, 0.067, 0.053, 0.040, 0.029, 0.018, 0.007, 0.0 };
    const int i = samples / 2205;
    const double f = (double)(samples % 2205) / 2205;
    return (int32_t)(4096.0 * (1.0 + over[i] + (over[i + 1] - over[i]) * f));
}

static int releases(const voice *v) { return v->dcysusv & 0x8000; }

static int32_t volume_ramp(voice *v)
{
    /* a release goes on once a turn of the voices, a decay with every sample */
    if (releases(v)) return rate_divisor((v->dcysusv & 0x7f) + 1u) << 5;
    return ramp_step(&v->vol);
}

static int32_t volume_envelope(voice *v, int latch)
{
    envelope *e = &v->vol;
    switch (e->state) {
    case ENV_DELAY:
        if (--e->delay <= 0) { e->state = ENV_ATTACK; e->delay = 0; }
        return FULL - 1;
    case ENV_ATTACK:
        if (!latch) return 0;
        e->phase += rate_divisor(v->atkhldv & 0x7f) << 7;
        if (e->phase >= FULL) {
            e->phase = FULL;
            v->overshoot = 0;
            e->value = 0;
            e->state = e->hold ? ENV_HOLD : ENV_RAMP_UP;
        }
        return attack_attenuation(e->phase >> 7) << 5;
    case ENV_HOLD:
        if (--e->hold <= 0) e->state = ENV_RAMP_UP;
        return e->value;
    case ENV_RAMP_DOWN:
        e->value -= volume_ramp(v);
        if (e->value <= e->sustain) { e->value = e->sustain; e->state = ENV_SUSTAIN; }
        return e->value;
    case ENV_RAMP_UP:
        e->value += volume_ramp(v);
        if (e->value >= e->sustain) { e->value = e->sustain; e->state = ENV_SUSTAIN; }
        return e->value;
    case ENV_SUSTAIN: return e->value;
    default: return FULL - 1;
    }
}

static void mod_envelope(envelope *e)
{
    switch (e->state) {
    case ENV_DELAY:
        if (--e->delay <= 0) { e->state = ENV_ATTACK; e->delay = 0; }
        break;
    case ENV_ATTACK:
        e->phase += e->attack;
        e->value = mod_attack(e->phase);
        if (e->phase >= FULL) { e->phase = FULL; e->value = FULL; e->state = e->hold ? ENV_HOLD : ENV_RAMP_DOWN; }
        break;
    case ENV_HOLD:
        if (--e->hold <= 0) e->state = ENV_RAMP_DOWN;
        break;
    case ENV_RAMP_DOWN:
        e->value -= ramp_step(e);
        if (e->value <= e->sustain) { e->value = e->sustain; e->state = ENV_SUSTAIN; }
        break;
    case ENV_RAMP_UP:
        e->value += ramp_step(e);
        if (e->value >= e->sustain) { e->value = e->sustain; e->state = ENV_SUSTAIN; }
        break;
    default: break;
    }
}

/* a signed byte of a register as a part of 0x4000 */
static int32_t depth_of(int byte)
{
    const int32_t d = (int8_t)(byte & 0xff);
    return d * 0x4000 / (d < 0 ? 0x80 : 0x7f);
}

static int32_t clamp(int32_t x, int32_t top) { return x < 0 ? 0 : x > top ? top : x; }

/* one sample of the envelopes and the slow oscillators: the targets of pitch, volume and filter */
static void voice_modulate(voice *v, int advance, int latch)
{
    int32_t attenuation = (v->ifatn & 0xff) << 13, pitch = v->ip;
    int32_t filter = (int32_t)(((int32_t)(v->ifatn >> 8) << 21) / 0xff);
    if (advance) attenuation += volume_envelope(v, latch);
    mod_envelope(&v->mod);
    for (int i = 0; i < 2; i++) {
        if (v->lfo_delay[i]) v->lfo_delay[i]--;
        else v->lfo[i] = (v->lfo[i] + (uint64_t)v->lfo_speed[i]) & 0xffffffffffffu;
    }
    const int32_t wave1 = triangle(v->lfo[0]), wave2 = triangle(v->lfo[1]), mod = v->mod.value;

    pitch += ((mod >> 9) * depth_of(v->pefe >> 8)) >> 14;
    pitch += (wave1 * depth_of(v->fmmod >> 8)) >> 17;
    pitch += (wave2 * depth_of(v->fm2frq2 >> 8)) >> 17;
    filter += ((mod >> 9) * depth_of(v->pefe)) >> 5;
    filter += (wave1 * depth_of(v->fmmod)) >> 9;
    const int32_t tremolo = (wave1 * depth_of(v->tremfrq >> 8)) >> 11;
    if (tremolo < 0) attenuation -= tremolo;                                /* the card only takes away */
    v->octaves_target = (double)mod / FULL * (int8_t)(v->pefe & 0xff) / 127.0 * 6.0 + wave1 / 32768.0 * (int8_t)(v->fmmod & 0xff) / 127.0 * 3.0;

    if (latch) {
        const unsigned a = (unsigned)clamp(attenuation, FULL - 1) >> 5;
        v->volume_target = (uint16_t)(a >= 0xf800 ? 0 : !a ? 0xffff : g_emu_mantissa[a & 0xfff] >> (a >> 12));
    }
    v->cutoff_target = (uint16_t)(clamp(filter, FULL - 1) >> 5);
    v->pitch_target = (uint16_t)(pitch_step(clamp(pitch, 0xffff)) >> 18);
}

static int16_t rom_at(uint32_t address) { return address < ROM_WORDS ? g_emu_rom[address] : 0; }

/* the peak a resonance of `q` gives, in dB: 1.5 a step, less towards the top of the filter's range */
static double resonance_db(int q, double hz)
{
    static const double top[16] = { 0.0, 0.5, 1.25, 1.75, 2.5, 3.25, 4.25, 5.0, 6.25, 7.25, 9.0, 10.75, 12.5, 13.75, 15.25, 16.75 };
    double t = log(hz / 2653.0) / log(6870.0 / 2653.0);
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    return (1.0 - t) * q * 1.5 + t * top[q];
}

/* the sample a voice is at: a cubic B-spline over four words, then the filter */
static int32_t voice_sample(voice *v)
{
    static const int32_t input[16] = { 65536, 61869, 57079, 53269, 49145, 44820, 40877, 37690, 32845, 30653, 28607, 26392, 24630, 22463, 20487, 18470 };
    const uint32_t a = (uint32_t)(v->at >> 32) & ADDRESS;
    const float g = (float)(uint16_t)(v->at >> 16) / 65536.0f, g2 = g * g, g3 = g2 * g, u = 1.0f - g;
    int32_t dat = (int32_t)((u * u * u * (float)rom_at(a) + (3.0f * g3 - 6.0f * g2 + 4.0f) * (float)rom_at(a + 1)
                             + (-3.0f * g3 + 3.0f * g2 + 3.0f * g + 1.0f) * (float)rom_at(a + 2) + g3 * (float)rom_at(a + 3)) / 6.0f);
    const int q = v->control >> 4, cutoff = v->ifatn >> 8;
    if (!q && cutoff == 0xff && v->octaves_now >= 0.0) return dat;          /* open: the sound as it is */
    if (!v->filter_ok || v->filter_for != v->octaves_now) {
        double hz = 101.81 * exp2(cutoff * 29.3843 / 1200.0 + v->octaves_now);
        hz = hz < 101.81 ? 101.81 : hz > 44100.0 / 6.0 ? 44100.0 / 6.0 : hz;
        v->filter_f = 2.0 * sin(PI * hz / 44100.0);
        v->filter_q = 1.0 / (0.931 * pow(10.0, resonance_db(q, hz) / 20.0));
        v->filter_for = v->octaves_now;
        v->filter_ok = 1;
    }
    v->low += v->filter_f * v->band;
    v->band += v->filter_f * ((double)dat * input[q] / 65536.0 - v->low - v->filter_q * v->band);
    return (int32_t)(v->low > 32767.0 ? 32767.0 : v->low < -32768.0 ? -32768.0 : v->low);
}

/* ------------------------------------------------------------- the effects */

static int32_t chorus_tap(double delay)
{
    const double where = (double)g_chip.ch_write - delay;
    const int whole = (int)floor(where), part = (int)((where - whole) * 65536.0);
    const int32_t a = g_chip.ch_line[whole & (CHORUS_LINE - 1)], b = g_chip.ch_line[(whole + 1) & (CHORUS_LINE - 1)];
    return a + (int32_t)(((int64_t)(b - a) * part) >> 16);
}

/* one line that feeds back, its delay swinging; the right side reads it earlier */
static void chorus(int32_t in, int32_t out[2])
{
    const double phase = (double)(g_chip.ch_at >> 16) / 4294967296.0;
    const double swing = (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase) * g_chip.ch_depth, left = g_chip.ch_delay + swing;
    const int32_t l = chorus_tap(left), r = chorus_tap(left - g_chip.ch_right);
    g_chip.ch_line[g_chip.ch_write] = in + ((l * g_chip.ch_feedback) >> 8);
    g_chip.ch_write = (g_chip.ch_write + 1) & (CHORUS_LINE - 1);
    g_chip.ch_at = (g_chip.ch_at + g_chip.ch_step) & 0xffffffffffffu;
    out[0] += l; out[1] += r;
}

/* "Hall 2": early reflections, and eight combs and four all-passes a side */
static void reverb(int32_t sent, int32_t out[2])
{
    static const int16_t comb[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, pass[4] = { 556, 441, 341, 225 };
    static const int16_t tap[2][17] = {
        { 57, 250, 327, 432, 596, 702, 778, 1030, 1135, 1388, 1493, 1570, 1646, 1927, 2003, 2197, 2273 },
        { 44, 220, 309, 397, 573, 662, 750, 1014, 1102, 1367, 1455, 1544, 1632, 1896, 1984, 2161, 2249 }
    };
    static const float weight[17] = { 0.4528f, 0.3256f, 0.3362f, 0.1924f, 0.1673f, 0.4171f, 0.1225f, 0.2145f, 0.3240f, 0.1304f,
                                      0.1673f, 0.1871f, 0.1265f, 0.1897f, 0.1049f, 0.0949f, 0.0837f };
    const float room = 0.7f + 0.672f * 0.28f, damp = 0.06f, gain = 0.988f, early = 0.324f;
    const float in = (float)sent / 32768.0f, part = in * (1.0f - room);
    g_chip.early[g_chip.early_at] = in;
    for (int side = 0; side < 2; side++) {
        float first = 0.0f, sum = 0.0f;
        for (int t = 0; t < 17; t++) {
            const int p = g_chip.early_at - tap[side][t];
            first += g_chip.early[p < 0 ? p + 2400 : p] * weight[t];
        }
        for (int i = 0; i < 8; i++) {
            float *line = g_chip.comb[side][i], *store = &g_chip.comb_store[side][i];
            int32_t *at = &g_chip.comb_at[side][i];
            const float x = line[*at];
            *store = x * (1.0f - damp) + *store * damp;
            line[*at] = part + *store * room;
            if (++*at >= comb[i] + side * 23) *at = 0;
            sum += x;
        }
        sum *= 0.125f;
        for (int i = 0; i < 4; i++) {
            float *line = g_chip.pass[side][i];
            int32_t *at = &g_chip.pass_at[side][i];
            const float x = line[*at];
            line[*at] = sum + x * 0.5f;
            if (++*at >= pass[i] + side * 23) *at = 0;
            sum = x - sum;
        }
        out[side] += (int32_t)((sum * gain + first * early) * 32768.0f);
    }
    if (++g_chip.early_at >= 2400) g_chip.early_at = 0;
}

/* ------------------------------------------------------------- a frame */

void emu8000_frame(int32_t *left, int32_t *right)
{
    int32_t mix[2] = { 0, 0 }, to_reverb = 0, to_chorus = 0;
    *left = *right = 0;
    if (!g_emu_rom) return;
    const uint16_t clock = ++g_chip.clock;
    const int heard = g_chip.hwcf3 & 4;
    for (int c = 0; c < VOICES; c++) {
        voice *v = &g_chip.v[c];
        if (v->volume_now) {
            int32_t dat = voice_sample(v);
            if (heard && !(v->control & 4)) {
                dat = (int32_t)(((int64_t)dat * v->volume_now) >> 16);
                if (v->overshoot >= 0) {
                    dat = (int32_t)(((int64_t)dat * overshoot_q12(v->overshoot)) >> 12);
                    if (++v->overshoot >= 8 * 2205) v->overshoot = -1;
                }
                const int pan = (int)(v->psst >> 24);
                mix[0] += (dat * pan) >> 8;
                mix[1] += (dat * (255 - pan)) >> 8;
                to_reverb += (dat * v->reverb_send) >> 8;
                to_chorus += (dat * v->chorus_send) >> 8;
            }
        }
        if (v->on) {
            /* A volume goes out once in 32 samples, each voice at its own; a note's beginning or end
               takes hold at the first of them two samples or more after it was written, and
               a release leaves that one as it was. */
            int latch = (clock & 31) == ((c + 1) & 31);
            if (v->trigger_pending && latch && (uint16_t)(clock - v->trigger_clock) >= 2) {
                latch = v->trigger_pending != RELEASE_PENDING;
                v->trigger_pending = 0;
            }
            voice_modulate(v, !v->trigger_pending && (latch || !releases(v)), latch && !v->trigger_pending);
        }
        v->at += (uint64_t)v->pitch_now << 18;
        v->pitch_now = v->pitch_target;
        if (v->at >= v->loop_end) v->at = (v->at - (v->loop_end - v->loop_start)) & ((uint64_t)ADDRESS << 32 | 0xffffffffu);
        const int32_t d = v->volume_target - v->slide;
        v->slide += d > 0 ? (d + 63) >> 6 : d >> 6;
        v->volume_now = (uint16_t)v->slide;
        v->cutoff_now = v->cutoff_target;
        v->octaves_now = v->octaves_target;
    }
    reverb(to_reverb, mix);
    chorus(to_chorus, mix);
    for (int side = 0; side < 2; side++) {
        double *z = g_chip.eq[side];
        const double x = mix[side], y = g_chip.treble[0] * x + z[0];
        z[0] = g_chip.treble[1] * x - g_chip.treble[3] * y + z[1];
        z[1] = g_chip.treble[2] * x - g_chip.treble[4] * y;
        mix[side] = (int32_t)(((int64_t)lrint(y) * 57737) >> 16);
    }
    *left = mix[0];
    *right = mix[1];
}

/* ------------------------------------------------------------- the ports */

static uint32_t half(uint32_t whole, int high, unsigned value) { return high ? (whole & 0xffff) | value << 16 : (whole & 0xffff0000u) | value; }
static unsigned half_of(uint32_t whole, int high) { return high ? whole >> 16 : whole & 0xffff; }
static uint32_t ccca(const voice *v) { return (uint32_t)v->control << 24 | ((uint32_t)(v->at >> 32) & ADDRESS); }
static uint32_t csl(const voice *v) { return (uint32_t)v->chorus_send << 24 | ((uint32_t)(v->loop_end >> 32) & ADDRESS); }

static void place(uint64_t *at, uint32_t address) { *at = (*at & 0xffffffffu) | (uint64_t)(address & ADDRESS) << 32; }

/* the 32-bit registers of a voice */
static uint32_t long_read(const voice *v, int reg)
{
    switch (reg) {
    case 0: return (uint32_t)v->pitch_now << 16 | (uint16_t)(v->at >> 16);
    case 1: return (uint32_t)v->pitch_target << 16 | (uint32_t)v->reverb_send << 8 | v->pan_aux;
    case 2: return (uint32_t)v->volume_now << 16 | v->cutoff_now;
    case 3: return (uint32_t)v->volume_target << 16 | v->cutoff_target;
    case 4: return v->z2;
    case 5: return v->z1;
    case 6: return v->psst;
    default: return csl(v);
    }
}

static void long_write(voice *v, int reg, int high, unsigned value)
{
    const uint32_t w = half(long_read(v, reg), high, value);
    switch (reg) {
    case 0: v->pitch_now = (uint16_t)(w >> 16); if (!high) v->at = (v->at & ~(uint64_t)0xffff0000u) | (uint64_t)(w & 0xffff) << 16; break;
    case 1: v->pitch_target = (uint16_t)(w >> 16); v->reverb_send = (uint8_t)(w >> 8); v->pan_aux = (uint8_t)w; break;
    case 2: v->volume_now = (uint16_t)(w >> 16); v->cutoff_now = (uint16_t)w; if (high) v->slide = v->volume_now; break;
    case 3: v->volume_target = (uint16_t)(w >> 16); v->cutoff_target = (uint16_t)w; break;
    case 4: v->z2 = w; break;
    case 5: v->z1 = w; break;
    case 6: v->psst = w; place(&v->loop_start, w); break;
    default: v->chorus_send = (uint8_t)(w >> 24); place(&v->loop_end, w); break;
    }
}

static void mod_begin(voice *v)
{
    v->mod.phase = v->mod.value = 0;
    v->mod.state = v->mod.delay ? ENV_DELAY : v->mod.attack ? ENV_ATTACK : ENV_STOPPED;
}

static void volume_begin(voice *v)
{
    v->trigger_clock = g_chip.clock;
    v->trigger_pending = ATTACK_PENDING;
    v->vol.phase = v->envvol & 0x8000 ? (v->envvol & 0x3fff) << 7 : 0;      /* without a delay the register is where the attack begins */
    v->overshoot = -1;
    v->vol.state = v->vol.delay ? ENV_DELAY : v->vol.attack ? ENV_ATTACK : ENV_STOPPED;
}

static int32_t delay_of(unsigned value) { return value & 0x8000 ? 0 : (int32_t)((0x8000 - (value & 0x7fff)) << 5); }

/* DCYSUSV: the volume's decay and sustain, its release, and the voice's engines on or off */
static void volume_decay(voice *v, unsigned value)
{
    const int was = v->on;
    v->dcysusv = (uint16_t)value;
    v->on = !(value & 0x80);
    if (!v->on || v->trigger_pending == RELEASE_PENDING) v->trigger_pending = 0;
    if (v->on && !was) {
        v->low = v->band = 0.0;
        v->lfo[0] = v->lfo[1] = 0;
        if (!(v->atkhldv & 0x8000)) volume_begin(v);
        if (!(v->atkhld & 0x8000)) mod_begin(v);
    }
    const int sustain = value >> 8 & 0x7f;
    v->vol.sustain = sustain ? (0x7f - sustain) << 14 : FULL;
    v->vol.ramp = decay_step(value & 0x7f);
    if (!(value & 0x8000)) return;
    if (v->on) { v->trigger_clock = g_chip.clock; v->trigger_pending = RELEASE_PENDING; }
    if (v->vol.state == ENV_HOLD) v->vol.value = 0;
    else if (v->vol.state == ENV_DELAY || v->vol.state == ENV_ATTACK) {
        v->vol.value = attack_attenuation(v->vol.phase >> 7) << 5;
        if (v->vol.value > FULL) v->vol.value = FULL;
    }
    v->vol.state = v->vol.value >= v->vol.sustain ? ENV_RAMP_DOWN : ENV_RAMP_UP;
}

static void mod_decay(voice *v, unsigned value)
{
    v->dcysus = (uint16_t)value;
    const int sustain = value >> 8 & 0x7f;
    v->mod.sustain = sustain ? FULL - ((0x7f - sustain) << 14) : 0;
    v->mod.ramp = decay_step(value & 0x7f);
    if (!(value & 0x8000)) return;
    if (v->mod.state == ENV_DELAY || v->mod.state == ENV_ATTACK || v->mod.state == ENV_HOLD) {
        v->mod.value = mod_attack(v->mod.phase);
        if (v->mod.value >= FULL) v->mod.value = FULL - 1;
    }
    v->mod.state = v->mod.value >= v->mod.sustain ? ENV_RAMP_DOWN : ENV_RAMP_UP;
}

static void attack_hold(envelope *e, unsigned value)
{
    e->attack = attack_step(value & 0x7f);
    e->hold = (int32_t)(4096 * (0x7f - (value >> 8 & 0x7f)));
}

/* the words that set the chip up: of these only the chorus is worked out from them (see the top) */
static void init_write(int set, unsigned value)
{
    g_chip.init[set][g_chip.chan] = (uint16_t)value;
    if (g_chip.init[0][0] == 0x03ff) return;                                /* the first of two passes over them */
    if (set == 2 && g_chip.chan == 9) g_chip.ch_feedback = value & 0xff;
    if (set == 2 && g_chip.chan == 12) g_chip.ch_delay = value & 0x3ff;
    if (set == 3 && g_chip.chan == 3) g_chip.ch_depth = value & 0xff;
}

static uint32_t *chip_long(void)
{
    switch (g_chip.chan) {
    case 9: return &g_chip.hwcf4;
    case 10: return &g_chip.hwcf5;
    case 13: return &g_chip.hwcf6;
    case 14: return &g_chip.hwcf7;
    case 20: return &g_chip.smalr;
    case 21: return &g_chip.smarr;
    case 22: return &g_chip.smalw;
    case 23: return &g_chip.smarw;
    default: return NULL;
    }
}

static void data12_write(voice *v, int high, unsigned value)
{
    if (g_chip.reg == 0) {
        const uint32_t w = half(ccca(v), high, value);
        v->control = (uint8_t)(w >> 24);
        place(&v->at, w);
        v->filter_ok = 0;
        return;
    }
    if (g_chip.reg == 1) {
        uint32_t *w = chip_long();
        if (w) {
            *w = half(*w, high, value);
            if (high && g_chip.init[0][0] != 0x03ff && g_chip.chan == 9) g_chip.ch_right = (double)(*w & 0x1fffff) / 256.0;
            if (high && g_chip.init[0][0] != 0x03ff && g_chip.chan == 10) g_chip.ch_step = (uint64_t)*w << 24;
        } else if (!high && g_chip.chan == 29) g_chip.hwcf1 = (uint16_t)value;
        else if (!high && g_chip.chan == 30) g_chip.hwcf2 = (uint16_t)value;
        else if (!high && g_chip.chan == 31) g_chip.hwcf3 = (uint16_t)value;
        return;
    }
    switch (g_chip.reg * 2 + high) {
    case 4: init_write(0, value); break;
    case 5: init_write(1, value); break;
    case 6: init_write(2, value); break;
    case 7: init_write(3, value); break;
    case 8: v->envvol = (uint16_t)value; v->vol.delay = delay_of(value); break;
    case 9:
        v->atkhldv = (uint16_t)value;
        attack_hold(&v->vol, value);
        if (!(value & 0x8000) && v->on) { v->lfo[0] = v->lfo[1] = 0; volume_begin(v); }
        break;
    case 10: volume_decay(v, value); break;
    case 11: v->lfo1val = (uint16_t)value; v->lfo_delay[0] = delay_of(value); break;
    case 12: v->envval = (uint16_t)value; v->mod.delay = delay_of(value); break;
    case 13:
        v->atkhld = (uint16_t)value;
        attack_hold(&v->mod, value);
        if (!(value & 0x8000) && v->on) mod_begin(v);
        break;
    case 14: mod_decay(v, value); break;
    case 15: v->lfo2val = (uint16_t)value; v->lfo_delay[1] = delay_of(value); break;
    default: break;
    }
}

void emu8000_out(unsigned port, unsigned value)
{
    voice *v = &g_chip.v[g_chip.chan];
    value &= 0xffff;
    switch (port) {
    case EMU8000_DATA0: case EMU8000_DATA0 + 2: long_write(v, g_chip.reg, port & 2, value); break;
    case EMU8000_DATA1: data12_write(v, 0, value); break;
    case EMU8000_DATA2: data12_write(v, 1, value); break;
    case EMU8000_DATA3:
        switch (g_chip.reg) {
        case 0: v->ip = (uint16_t)value; break;
        case 1: v->ifatn = (uint16_t)value; v->filter_ok = 0; break;
        case 2: v->pefe = (uint16_t)value; break;
        case 3: v->fmmod = (uint16_t)value; break;
        case 4: v->tremfrq = (uint16_t)value; v->lfo_speed[0] = g_emu_lfo_speed[value & 0xff]; break;
        case 5: v->fm2frq2 = (uint16_t)value; v->lfo_speed[1] = g_emu_lfo_speed[value & 0xff]; break;
        default: break;
        }
        break;
    case EMU8000_POINTER: g_chip.chan = value & 31; g_chip.reg = value >> 5 & 7; break;
    default: break;
    }
}

unsigned emu8000_in(unsigned port)
{
    const voice *v = &g_chip.v[g_chip.chan];
    switch (port) {
    case EMU8000_DATA0: case EMU8000_DATA0 + 2: return half_of(long_read(v, g_chip.reg), port & 2);
    case EMU8000_DATA1: case EMU8000_DATA2: {
        const int high = port == EMU8000_DATA2;
        if (g_chip.reg == 0) return half_of(ccca(v), high);
        if (g_chip.reg == 1) {
            const uint32_t *w = chip_long();
            if (w) return half_of(*w, high);
            return high && g_chip.chan == 27 ? g_chip.clock : 0xffff;
        }
        if (g_chip.reg < 4) return g_chip.init[(g_chip.reg - 2) * 2 + high][g_chip.chan];
        const uint16_t w[8] = { v->envvol, v->atkhldv, v->dcysusv, v->lfo1val, v->envval, v->atkhld, v->dcysus, v->lfo2val };
        return w[(g_chip.reg - 4) * 2 + high];
    }
    case EMU8000_DATA3: {
        const uint16_t w[8] = { v->ip, v->ifatn, v->pefe, v->fmmod, v->tremfrq, v->fm2frq2, 0xffff, 0x000c };
        return w[g_chip.reg];
    }
    default: return 0xffff;
    }
}

/* ------------------------------------------------------------- the rest */

int emu8000_rom(const uint8_t *bytes, size_t size)
{
    if (size != EMU8000_ROM_BYTES) return 0;
    int16_t *rom = malloc(EMU8000_ROM_BYTES);
    if (!rom) return 0;
    for (int i = 0; i < ROM_WORDS; i++) rom[i] = (int16_t)(bytes[2 * i] | bytes[2 * i + 1] << 8);
    /* the tool that reads a card puts a word before the first: "1MGM" stands at word 3 then */
    if (rom[3] == 0x314d && rom[4] == 0x474d) { memmove(rom, rom + 1, EMU8000_ROM_BYTES - 2); rom[ROM_WORDS - 1] = 0; }
    free(g_emu_rom);
    g_emu_rom = rom;
    return 1;
}

void emu8000_reset(void)
{
    tables_make();
    memset(&g_chip, 0, sizeof g_chip);
    for (int i = 0; i < VOICES; i++) g_chip.v[i].overshoot = -1;
    g_chip.hwcf1 = 0x59; g_chip.hwcf2 = 0x20;
    treble_make();
}

/* the chip is numbers alone: no address in it */
void emu8000_state_list(os_state *io) { tables_make(); os_state_var(io, g_chip); }
