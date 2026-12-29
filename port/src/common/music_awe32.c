/*
 * music_awe32.c - the driver HMI's MIDI player uses for the wavetable chip of a Sound Blaster AWE32
 * ("HMI MIDI Driver For AWE32", awemidi.com in HMIMDRV.386), read from its code: a MIDI message
 * becomes writes of the EMU8000's registers.  Addresses are the module's own.
 *
 * WHAT IT PLAYS.  General MIDI's 128 instruments and the drums, out of the card's own sound memory.  The
 * description of them -- which samples, their loops, envelopes and filters -- is inside the driver, in
 * the parts of a SoundFont of that time: presets, instruments, samples, and between them lists of
 * "generators", a number and its value.  That is the game's data and is not here: awe32_tables takes it
 * from the player's HMIMDRV.386.  All of the instruments' samples are in the card's memory.
 *
 * A NOTE (0x3a6c):
 *   - the preset's lists are gone through for the note (0x33c4): a zone counts if its key range has the
 *     note, up to four samples may sound together; each starts from the driver's own values for every
 *     generator (0x7510) and gets those of the preset, then of the instrument.  Whatever is
 *     read before a list's zone ends stays for the zones after it;
 *   - for each a voice of the 30 (0x31c0; the last two of the chip are the FM music's way through it): first
 *     the even ones, then the odd ones; a free voice that is silent, or one whose
 *     sound has run past its loop, at once, or else the quietest that is not being struck, a voice
 *     held by the pedal or still sounding only if there is no better;
 *   - the voice's registers, all of them, in one order; the last starts it.
 * Volume (0x4124) is an attenuation: a table of the velocity and one of the channel's volume, added, and a
 * third for the expression.  Pan and the reverb's and chorus's shares are looked at when a note begins,
 * and not again.  Modulation and a key's pressure deepen the vibrato, the bend moves the pitch
 * by the channel's range.
 *
 * Not here, as no song has them: the driver's own parameters (controllers 98 and 99), system messages, and
 * the loading of sounds into the card's memory.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/emu8000.h"
#include "common/music_awe32.h"
#include "engine/state.h"
#include "host/host.h"
#include "host/port.h"
#include "host/source.h"

/* the module in HMIMDRV.386 (its header of 0x30 bytes left out), and what is read in it */
enum {
    MODULE = 0x6a98, MODULE_BYTES = 0xd2b4,
    T_GENERATORS = 0x7510, T_DECAY = 0x7598, T_VELOCITY = 0x7698, T_VOLUME = 0x7718, T_EXPRESSION = 0x7798,
    T_INIT1 = 0x7ac0, T_INIT2 = 0x7bc0,
    T_PRESET = 0x8608, T_PRESET_BAG = 0x8810, T_PRESET_GEN = 0x897c,
    T_INSTRUMENT = 0x8ef0, T_INSTRUMENT_BAG = 0x9058, T_INSTRUMENT_GEN = 0x9624, T_SAMPLE = 0xc0a4
};
enum { VOICES = 30, GENERATORS = 67, LAYERS = 4, LISTED = 0x28 };

/* the generators, by SoundFont's numbers */
enum {
    G_START, G_END, G_LOOP_START, G_LOOP_END, G_SAMPLE_PITCH, G_LFO1_PITCH, G_LFO2_PITCH, G_MOD_PITCH, G_CUTOFF, G_RESONANCE,
    G_LFO1_CUTOFF, G_MOD_CUTOFF, G_LFO1_VOLUME = 13, G_CHORUS = 15, G_REVERB, G_PAN,
    G_LFO1_DELAY = 21, G_LFO1_RATE, G_LFO2_DELAY, G_LFO2_RATE,
    G_MOD_DELAY, G_MOD_ATTACK, G_MOD_HOLD, G_MOD_DECAY, G_MOD_SUSTAIN, G_MOD_RELEASE,
    G_VOL_DELAY = 33, G_VOL_ATTACK, G_VOL_HOLD, G_VOL_DECAY, G_VOL_SUSTAIN, G_VOL_RELEASE, G_KEY_HOLD, G_KEY_DECAY,
    G_INSTRUMENT, G_KEY_RANGE = 43, G_KEY = 46, G_VELOCITY, G_ATTENUATION, G_COARSE = 51, G_FINE, G_SAMPLE, G_LOOP_MODE, G_CORRECTION, G_SCALE, G_ROOT = 58
};

typedef struct {
    int16_t  g[GENERATORS];
    uint32_t start, end, loop_start, loop_end;
} layer;

typedef struct {
    int32_t preset, bank, bank_next;                    /* bank_next: controller 0; -1: never given */
    int32_t pedal, reverb, chorus, pan, expression, volume, modulation, pressure, range, bend;
    int32_t rpn_on, rpn;
} channel;

typedef struct {
    uint16_t owner;                                     /* channel << 8 | note; 0xffff free; a low byte of 0xff: held by the pedal */
    uint16_t pitch;
    uint8_t  velocity, attenuation, mod_release, vol_release, vibrato;
    uint32_t loop, released;                            /* a sound whose loop ends with the note: where to; and that it has */
} voice;

static uint8_t *a_module;
static channel  a_channel[16];
static voice    a_voice[VOICES];

static unsigned byte_at(int at) { return at >= 0 && at < MODULE_BYTES ? a_module[at] : 0; }
static unsigned word_at(int at) { return byte_at(at) | byte_at(at + 1) << 8; }
static uint32_t long_at(int at) { return word_at(at) | (uint32_t)word_at(at + 2) << 16; }

/* ------------------------------------------------------------- the registers (0x307c .. 0x3170) */

/* A register is named by a word: its number in bits 12-14, the port in bits 10-11, bit 9 for the port's
   upper half, the voice in the lowest five. */
static unsigned port_of(unsigned name)
{
    static const unsigned base[4] = { EMU8000_DATA0, EMU8000_DATA1, EMU8000_DATA3, 0 };
    emu8000_out(EMU8000_POINTER, (name >> 7 & 0xe0) | (name & 0x1f));
    return base[name >> 10 & 3] | (name >> 8 & 2);
}
static void     put(unsigned name, unsigned value) { emu8000_out(port_of(name), value & 0xffff); }
static unsigned get(unsigned name) { return emu8000_in(port_of(name)); }
static void put_long(unsigned name, uint32_t value)
{
    const unsigned port = port_of(name);
    emu8000_out(port, value & 0xffff);
    emu8000_out(port + 2, value >> 16);
}
static uint32_t get_long(unsigned name)
{
    const unsigned port = port_of(name), low = emu8000_in(port);
    return low | (uint32_t)emu8000_in(port + 2) << 16;
}

/* 0x4f24: the driver waits by the chip's own clock */
static void chip_wait(int samples)
{
    int32_t l, r;
    while (samples-- > 0) emu8000_frame(&l, &r);
}

/* ------------------------------------------------------------- setting the chip up (0x55c4) */

static void chip_silent(void)                                               /* 0x4f8c, 0x5070 */
{
    static const uint16_t engines[][2] = {
        { 0x5400, 0x80 }, { 0x6600, 0 }, { 0x7400, 0 }, { 0x0800, 0xd000 }, { 0x1800, 0xff00 }, { 0x2800, 0 }, { 0x3800, 0 }, { 0x4800, 0x18 },
        { 0x5800, 0x18 }, { 0x6800, 0 }, { 0x7600, 0 }, { 0x5600, 0 }, { 0x4600, 0 }, { 0x4400, 0 }, { 0x6400, 0 }
    };
    static const uint16_t sound[][2] = {
        { 0x1000, 0 }, { 0x3000, 0xffff }, { 0x2000, 0xffff }, { 0x6000, 0 }, { 0x7000, 0 }, { 0x0000, 0 }, { 0x0400, 0 }, { 0x5000, 0 }, { 0x4000, 0 }
    };
    for (unsigned v = 0; v < 32; v++)
        for (size_t i = 0; i < sizeof engines / sizeof *engines; i++) put(engines[i][0] | v, engines[i][1]);
    chip_wait(2);
    for (unsigned v = 0; v < 32; v++) {
        for (size_t i = 0; i < sizeof sound / sizeof *sound; i++) put_long(sound[i][0] | v, sound[i][1]);
        put(0x7400 | v, 0x807f);
        put(0x5400 | v, 0x807f);
    }
}

static void init_words(int table, unsigned odd)
{
    static const uint16_t set[4] = { 0x2400, 0x2600, 0x3400, 0x3600 };
    for (unsigned i = 0; i < 128; i++) put(set[i >> 5] | (i & 31), word_at(table + 2 * (int)i) | (i & 1 ? odd : 0));
}

static void chip_effects(void)                                              /* 0x511c */
{
    put(0x1414, 0); put(0x1415, 0); put(0x1416, 0); put(0x1415, 0);
    init_words(T_INIT1, 0);
    chip_wait(0x400);
    for (unsigned v = 0; v < 20; v++) put_long(0x1400 | v, 0);
    init_words(T_INIT1, 0x8000);
    init_words(T_INIT2, 0x8000);
    put_long(0x1409, 0); put_long(0x140a, 0x83); put_long(0x140d, 0x8000); put_long(0x140e, 0);
    init_words(T_INIT2, 0);
}

/* 0x52a8: the last two voices bring the card's FM sound through the chip.  (What follows there, a
   dance with the pointer's port to start them, is the card's alone.) */
static void chip_fm(void)
{
    put(0x541e, 0x80);
    put_long(0x601e, 0xffffffe0u); put_long(0x701e, 0xffffe8); put_long(0x101e, 0); put_long(0x001e, 0); put_long(0x041e, 0xffffe3);
    put(0x541f, 0x80);
    put_long(0x601f, 0xfffff0); put_long(0x701f, 0xfffff8); put_long(0x101f, 0xff); put_long(0x001f, 0x8000); put_long(0x041f, 0xfffff3);
    put_long(0x301e, 0xffffffffu); put_long(0x301f, 0xffffffffu);
}

static void program_change(int chan, int program);

void awe32_init(void)
{
    emu8000_reset();
    if (!a_module) return;
    put(0x141d, 0x59); put(0x141e, 0x20); put(0x141f, 0);
    chip_silent();
    chip_effects();
    chip_fm();
    for (unsigned v = 0; v < VOICES; v++) { put_long(0x0400 | v, 0); put(0x5400 | v, 0x807f); }     /* 0x53e4, without its search for memory */
    put(0x141f, 4);
    memset(a_voice, 0, sizeof a_voice);
    for (int v = 0; v < VOICES; v++) a_voice[v].owner = 0xffff;
    memset(a_channel, 0, sizeof a_channel);
    for (int c = 0; c < 16; c++) {                                          /* 0x2ffc */
        channel *p = &a_channel[c];
        p->pan = 0x40; p->reverb = 0x24; p->expression = 0x7f; p->volume = 100; p->range = 2; p->bank_next = -1;
        program_change(c, 0);
    }
}

/* ------------------------------------------------------------- a note */

/* 0x39e8: hundredths of a semitone from a sample's own pitch, as the chip's pitch */
static unsigned chip_pitch(int cents)
{
    int octave = 0;
    if (cents < 0) do { cents += 1200; octave--; } while (cents < 0);
    else octave = cents / 1200;
    if (octave > 1) octave = 1;
    return (unsigned)(octave * 0x1000 + 0xe000) | (unsigned)((cents % 1200 << 12) / 1200);
}

/* How much is taken off a voice's loudness, in 3/8 dB.  `own` is the sample's own part of it, which the
   driver works out in two ways: 3/8 when a note begins (0x3a6c), 25/80 when the volume moves (0x4124). */
static unsigned loudness(const channel *c, int volume, int velocity, unsigned own)
{
    if (volume <= 10) return 0xff;
    const unsigned off = own + byte_at(T_VELOCITY + velocity) + byte_at(T_VOLUME + volume);
    const unsigned a = (off & 0xffff) * 8 / 3;
    if (a >= 0xff) return 0xff;
    return c->expression < 0x7f ? a + byte_at(T_EXPRESSION + c->expression) * (0xff - a) / 0x7f : a;
}

/* 0x31c0: a voice for a sample of a note */
static int voice_take(void)
{
    uint32_t best = 0xffffffffu;
    int choice = VOICES - 1, v = choice, found = 0;
    for (int first = 0; first < 2 && !found; first++)
        for (v = first; v < VOICES; v += 2) {
            const uint16_t owner = a_voice[v].owner;
            if (owner == 0xffff || owner < 0x1000) {
                uint32_t score = get_long(0x3000u | (unsigned)v) >> 16;
                if (owner != 0xffff) score += (owner & 0xff) == 0xff ? 0x500 : 0x200;
                if (!(get(0x5400u | (unsigned)v) & 0x8000)) score += 0x1000;
                if (score <= best) {
                    best = score;
                    if (!score) { found = 1; break; }
                    choice = v;
                }
            }
            if (a_voice[v].released && (get_long(0x0400u | (unsigned)v) & 0xffffff) >= a_voice[v].released) { found = 1; break; }
        }
    if (!found) v = choice;
    a_voice[v].owner = 0xfffe;                                              /* taken, and nobody's yet */
    a_voice[v].released = 0;
    put(0x5400u | (unsigned)v, 0x807f);
    return v;
}

/* the generators read so far (0x33c4) */
typedef struct { int n, key; uint8_t what[LISTED]; int16_t value[LISTED]; } listed;

/* one generator more; 0: no room, and the search is over */
static int list_add(listed *l, int what, int value)
{
    if (what == G_KEY) l->key = value;
    l->what[l->n] = (uint8_t)what;
    l->value[l->n] = (int16_t)value;
    return ++l->n < LISTED;
}

static int key_outside(const listed *l, int range) { return l->key < (range & 0xff) || l->key > (range >> 8 & 0xff); }

static void layer_make(layer *out, const listed *l, int sample, int note, int velocity)
{
    for (int i = 0; i < GENERATORS; i++) out->g[i] = (int16_t)word_at(T_GENERATORS + 2 * i);
    out->g[G_KEY] = (int16_t)note;
    out->g[G_VELOCITY] = (int16_t)velocity;
    for (int i = 0; i < l->n; i++) if (l->what[i] < GENERATORS) out->g[l->what[i]] = l->value[i];
    const int at = T_SAMPLE + 16 * sample;
    out->start = long_at(at) + (uint32_t)out->g[G_START];
    out->end = long_at(at + 4) + (uint32_t)out->g[G_END];
    out->loop_start = long_at(at + 8) + (uint32_t)out->g[G_LOOP_START];
    out->loop_end = long_at(at + 12) + (uint32_t)out->g[G_LOOP_END];
}

/* 0x33c4: the samples a note sounds */
static int layers_find(int preset, int note, int velocity, layer *out)
{
    int n = 0;
    listed l = { .n = 0, .key = note };
    const int bag = (int)word_at(T_PRESET + 4 * preset + 2), bag_end = (int)word_at(T_PRESET + 4 * preset + 6);
    for (int b = bag; b < bag_end; b++) {
        const int from = l.n, gen_end = (int)word_at(T_PRESET_BAG + 2 * b + 2);
        for (int g = (int)word_at(T_PRESET_BAG + 2 * b), sounded = 0; g < gen_end; g++) {
            const int what = (int)byte_at(T_PRESET_GEN + 3 * g), value = (int)word_at(T_PRESET_GEN + 3 * g + 1);
            if (what == G_KEY_RANGE) { if (key_outside(&l, value)) break; continue; }
            if (!list_add(&l, what, value)) return n;
            if (sounded) break;
            if (what != G_INSTRUMENT) continue;
            const int zone_end = (int)word_at(T_INSTRUMENT + 2 * value + 2);
            for (int z = (int)word_at(T_INSTRUMENT + 2 * value); z < zone_end; z++) {
                const int zone_from = l.n, end = (int)word_at(T_INSTRUMENT_BAG + 2 * z + 2);
                for (int i = (int)word_at(T_INSTRUMENT_BAG + 2 * z); i < end; i++) {
                    const int w = (int)byte_at(T_INSTRUMENT_GEN + 3 * i), x = (int)word_at(T_INSTRUMENT_GEN + 3 * i + 1);
                    if (w == G_KEY_RANGE) { if (key_outside(&l, x)) break; continue; }
                    if (w == G_SAMPLE) {
                        layer_make(&out[n], &l, x, note, velocity);
                        if (++n == LAYERS) return n;
                        sounded = 1;
                        l.n = zone_from;
                        break;
                    }
                    if (!list_add(&l, w, x)) return n;
                }
            }
            l.n = from;
        }
    }
    return n;
}

static unsigned most(unsigned value, unsigned top) { return value > top ? top : value; }

/* a voice's registers for its sample of a note */
static void voice_strike(int number, layer *s, int chan, int note)
{
    const channel *c = &a_channel[chan];
    voice *p = &a_voice[number];
    int16_t *g = s->g;
    const unsigned v = (unsigned)number;
    put(0x0800 | v, 0xe000);
    if (chan == 9) {
        if (g[G_MOD_ATTACK] == 0x7f) g[G_MOD_DELAY] = (int16_t)0xb7ff;
        if (g[G_VOL_ATTACK] == 0x7f) g[G_VOL_DELAY] = (int16_t)0xb7ff;
    } else if (g[G_VOL_ATTACK] < 0x7d) {                                    /* a slow attack: softer notes are duller */
        const int velocity = g[G_VELOCITY] < 0x46 ? 0x46 : g[G_VELOCITY];
        g[G_CUTOFF] = (int16_t)((g[G_CUTOFF] * velocity + 0x40) / 0x7f);
    }

    int cents = (int16_t)((g[G_KEY] + g[G_COARSE]) * 100 + g[G_FINE] - (g[G_ROOT] * 100 - 6000 + g[G_CORRECTION]));
    if (g[G_SCALE] == 1) cents = (int16_t)(cents / 2);

    /* the volume's hold and decay, longer or shorter by the key */
    int hold = g[G_VOL_HOLD], decay = (uint16_t)g[G_VOL_DECAY];
    if (chan != 9) {
        hold = (int16_t)(hold - g[G_KEY_HOLD] * (g[G_KEY] - 0x3c));
        if (hold < 0) hold = 0;
        decay -= g[G_KEY_DECAY] * (g[G_KEY] - 0x3c);
        decay = decay < 0 ? 0 : decay > 0xffff ? 0xffff : decay;
    }
    hold = 0x7f - hold / 0x5c;
    int rate = 0;
    while (rate < 0x7f && (unsigned)decay <= word_at(T_DECAY + 2 * rate)) rate++;

    uint32_t loop_start = s->loop_start, loop_end = s->loop_end + 1;
    p->loop = 0;
    if (!(g[G_LOOP_MODE] & 1)) { loop_start = s->end + 4; loop_end = s->end + 8; }
    else if (s->end - s->loop_end >= 0x14) p->loop = s->end + 4;

    unsigned pitch = chip_pitch((int16_t)(cents - g[G_SAMPLE_PITCH]));
    p->pitch = (uint16_t)pitch;
    p->attenuation = (uint8_t)g[G_ATTENUATION];
    p->velocity = (uint8_t)g[G_VELOCITY];
    p->vibrato = (uint8_t)g[G_LFO1_PITCH];
    p->vol_release = (uint8_t)g[G_VOL_RELEASE];
    p->mod_release = (uint8_t)g[G_MOD_RELEASE];
    if (c->bend) pitch = (int)pitch + c->bend > 0xffff ? 0xffff : (pitch + (unsigned)c->bend) & 0xffff;
    const unsigned off = loudness(c, c->volume, g[G_VELOCITY] & 0x7f, (unsigned)(0x7f - g[G_ATTENUATION]) * 3 >> 3);

#define TWO(high, low) (((unsigned)(uint16_t)g[high] << 8 | (uint16_t)g[low]) & 0xffff)
    put(0x5400 | v, 0x80);
    put_long(0x3000 | v, 0xffff);
    put(0x4400 | v, (uint16_t)g[G_VOL_DELAY]);
    put(0x4600 | v, (unsigned)hold << 8 | (uint16_t)g[G_VOL_ATTACK]);
    put(0x6400 | v, (uint16_t)g[G_MOD_DELAY]);
    put(0x6600 | v, TWO(G_MOD_HOLD, G_MOD_ATTACK));
    put(0x7400 | v, TWO(G_MOD_SUSTAIN, G_MOD_DECAY));
    put(0x0800 | v, pitch);
    put(0x1800 | v, (unsigned)(uint16_t)g[G_CUTOFF] << 8 | off);
    put(0x5600 | v, (uint16_t)g[G_LFO1_DELAY]);
    put(0x7600 | v, (uint16_t)g[G_LFO2_DELAY]);
    put(0x2800 | v, TWO(G_MOD_PITCH, G_MOD_CUTOFF));
    const int vibrato = g[G_LFO1_PITCH] + c->modulation + c->pressure;
    put(0x3800 | v, (unsigned)(vibrato > 0x7f ? 0x7f : vibrato) << 8 | (uint16_t)g[G_LFO1_CUTOFF]);
    put(0x4800 | v, TWO(G_LFO1_VOLUME, G_LFO1_RATE));
    put(0x5800 | v, TWO(G_LFO2_PITCH, G_LFO2_RATE));
    put_long(0x1000 | v, most((unsigned)(c->reverb + g[G_REVERB]) & 0xffff, 0xff) << 8 | (get_long(0x1000 | v) & 0xffff00ffu));
    int pan = 0xff - 2 * (g[G_PAN] + c->pan - 0x40);
    pan = pan >= 0xfe ? 0xff : pan < 0 ? 0 : pan;
    put_long(0x6000 | v, (uint32_t)pan << 24 | loop_start);
    put_long(0x7000 | v, (uint32_t)most((unsigned)(c->chorus + g[G_CHORUS]) & 0xffff, 0xff) << 24 | loop_end);
    put_long(0x0400 | v, (uint32_t)g[G_RESONANCE] << 28 | (s->start - 0x2e));
    put(0x5400 | v, (unsigned)(uint16_t)g[G_VOL_SUSTAIN] << 8 | (unsigned)rate);
#undef TWO
    p->owner = (uint16_t)(chan << 8 | note);
}

static void note_on(int chan, int note, int velocity)
{
    layer s[LAYERS];
    int v[LAYERS];
    const int n = layers_find(a_channel[chan].preset, note, velocity, s);
    for (int i = 0; i < n; i++) v[i] = voice_take();
    for (int i = 0; i < n; i++) voice_strike(v[i], &s[i], chan, note);
}

/* 0x3308: a voice let go.  A sound whose loop is for the held note alone goes on to its end. */
static void voice_release(int number)
{
    voice *p = &a_voice[number];
    const unsigned v = (unsigned)number;
    put(0x7400 | v, 0x8000u | p->mod_release);
    put(0x5400 | v, 0x8000u | p->vol_release);
    if (p->loop) {
        put_long(0x7000 | v, (get_long(0x7000 | v) & 0xff000000u) | (p->loop + 4));
        put_long(0x6000 | v, (get_long(0x6000 | v) & 0xff000000u) | p->loop);
    }
    p->released = p->loop;
    p->owner = 0xffff;
}

static int plays(int v, int chan) { return a_voice[v].owner >> 8 != 0xff && (a_voice[v].owner >> 8 & 15) == chan; }

static void note_off(int chan, int note)                                    /* 0x4068 */
{
    for (int v = 0; v < VOICES; v++) {
        if (a_voice[v].owner >> 8 == 0xff || (a_voice[v].owner & 0xfff) != (chan << 8 | note)) continue;
        if (a_channel[chan].pedal) a_voice[v].owner |= 0xff;
        else voice_release(v);
    }
}

/* ------------------------------------------------------------- the messages (0x2810) */

/* 0x4124.  A voice let go is 0xff.. and counts as channel 15's: its loudness is set too. */
static void set_volume(int chan, int volume)
{
    a_channel[chan].volume = volume;
    for (int v = 0; v < VOICES; v++) {
        if ((a_voice[v].owner >> 8 & 15) != chan) continue;
        const unsigned off = loudness(&a_channel[chan], volume, a_voice[v].velocity & 0x7f, (0x7fu - a_voice[v].attenuation) * 25 / 80);
        const unsigned now = get(0x1800u | (unsigned)v) & 0xff00;
        put(0x1800u | (unsigned)v, now | off);
    }
}

static void set_pedal(int chan, int value)                                  /* 0x4248 */
{
    a_channel[chan].pedal = value >= 0x40;
    if (value >= 0x40) return;
    for (int v = 0; v < VOICES; v++) if ((a_voice[v].owner & 0xff) == 0xff && plays(v, chan)) voice_release(v);
}

static void set_vibrato(int chan)                                           /* 0x42dc */
{
    for (int v = 0; v < VOICES; v++) {
        if (!plays(v, chan)) continue;
        const unsigned deep = most((unsigned)(a_channel[chan].pressure + a_channel[chan].modulation + a_voice[v].vibrato), 0x7f);
        const unsigned now = get(0x3800u | (unsigned)v) & 0xff;
        put(0x3800u | (unsigned)v, deep << 8 | now);
    }
}

static void set_bend(int chan, int bend)                                    /* 0x4b8c */
{
    channel *c = &a_channel[chan];
    c->bend = (int16_t)((bend - 0x2000) * (int16_t)((c->range ? c->range : 2) * 0x155) / 0x2000);
    for (int v = 0; v < VOICES; v++) {
        if (!plays(v, chan)) continue;
        const int pitch = c->bend + a_voice[v].pitch;
        put(0x0800u | (unsigned)v, pitch > 0xfffe ? 0xffff : (unsigned)pitch & 0xffff);
    }
}

static void all_off(int chan, int pedal)                                    /* 0x44b0 */
{
    for (int v = 0; v < VOICES; v++) {
        if (!plays(v, chan)) continue;
        if (pedal && a_channel[chan].pedal) a_voice[v].owner |= 0xff;
        else voice_release(v);
    }
}

static void program_change(int chan, int program)                           /* 0x48c4 */
{
    channel *c = &a_channel[chan];
    if (c->bank_next != -1) c->bank = c->bank_next;
    c->preset = 0;
    if (chan == 9) {                                                        /* the drums: the nearest set below */
        int best = 0, found = 0;
        for (int i = 0; byte_at(T_PRESET + 4 * i + 1) != 0xff; i++) {
            const int number = (int)byte_at(T_PRESET + 4 * i);
            if (byte_at(T_PRESET + 4 * i + 1) == 0x80 && number <= program && number >= best) { best = number; c->preset = i; found = 1; }
        }
        if (found) return;
    }
    for (int bank = chan == 9 ? 0 : c->bank; ; bank = 0) {
        for (int i = 0; byte_at(T_PRESET + 4 * i + 1) != 0xff; i++)
            if ((int)byte_at(T_PRESET + 4 * i + 1) == bank && (int)byte_at(T_PRESET + 4 * i) == program) { c->preset = i; return; }
        if (!bank) return;
    }
}

static void controller(int chan, int number, int value)                     /* 0x454c */
{
    channel *c = &a_channel[chan];
    switch (number) {
    case 0:
        if (c->bank_next == -1) c->bank = value;
        c->bank_next = value;
        break;
    case 1: c->modulation = value / 30; set_vibrato(chan); break;
    case 6: if (c->rpn_on && !c->rpn) c->range = value; break;              /* 0x43a0 */
    case 7: set_volume(chan, value); break;
    case 10: c->pan = value; break;
    case 11: c->expression = value; set_volume(chan, c->volume); break;
    case 0x40: set_pedal(chan, value); break;
    case 0x5b: c->reverb = value * 90 / 100; break;
    case 0x5d: c->chorus = value * 90 / 100; break;
    case 0x64: c->rpn_on = 1; c->rpn = (c->rpn & 0xff00) | value; break;
    case 0x65: c->rpn_on = 1; c->rpn = (c->rpn & 0xff) | value << 8; break;
    case 0x78: all_off(chan, 0); break;
    case 0x79:                                                              /* 0x4420 */
        c->rpn_on = c->rpn = 0;
        c->modulation = 0;
        set_pedal(chan, 0);
        c->expression = 0x7f;
        set_volume(chan, c->volume);
        set_bend(chan, 0x2000);
        c->pressure = 0;
        set_vibrato(chan);
        break;
    case 0x7b: all_off(chan, 1); break;
    default: break;
    }
}

void awe32_message(int status, int a, int b)
{
    const int chan = status & 15;
    if (!a_module) return;
    a &= 127; b &= 127;
    switch (status & 0xf0) {
    case 0x80: note_off(chan, a); break;
    case 0x90: if (b) note_on(chan, a, b); else note_off(chan, a); break;
    case 0xa0: a_channel[chan].pressure = a / 30; set_vibrato(chan); break;     /* 0x4b48: a key's pressure, by the key's number */
    case 0xb0: controller(chan, a, b); break;
    case 0xc0: program_change(chan, a); break;
    case 0xd0: break;                                                           /* 0x4b40: a channel's pressure does nothing */
    case 0xe0: set_bend(chan, b << 7 | a); break;
    default: break;
    }
}

/* ------------------------------------------------------------- the files */

int awe32_tables(const uint8_t *hmimdrv, size_t size)
{
    if (size < MODULE + MODULE_BYTES) return 0;
    const uint8_t *m = hmimdrv + MODULE;
    uint32_t sum = 2166136261u;                                             /* (FNV-1a over all that is read) */
    for (int i = T_GENERATORS; i < MODULE_BYTES; i++) sum = (sum ^ m[i]) * 16777619u;
    if (sum != 0x5d4d13d4u) return 0;
    uint8_t *copy = malloc(MODULE_BYTES);
    if (!copy) return 0;
    memcpy(copy, m, MODULE_BYTES);
    free(a_module);
    a_module = copy;
    return 1;
}

static int a_rom;                                                           /* the chip has its sound memory */

/* a file of `size` bytes, read whole and closed */
static uint8_t *whole(FILE *f, size_t size)
{
    uint8_t *b = f ? malloc(size) : NULL;
    if (b && fread(b, 1, size, f) != size) { free(b); b = NULL; }
    if (f) fclose(f);
    return b;
}

int awe32_ready(void)
{
    enum { HMIMDRV_BYTES = 117852 };
    char path[1200];
    if (!a_rom && os_source_beside(host_system_dir(), "awe32.raw", path, sizeof path)) {
        uint8_t *b = whole((fopen)(path, "rb"), EMU8000_ROM_BYTES);
        a_rom = b && emu8000_rom(b, EMU8000_ROM_BYTES);
        if (!a_rom) printf("music: \"%s\" is not the AWE32's sound memory\n", path);
        free(b);
    }
    if (!a_module) {
        uint8_t *b = whole(os_game_file_open("HMIMDRV.386"), HMIMDRV_BYTES);
        if (b && !awe32_tables(b, HMIMDRV_BYTES)) printf("music: the game's HMIMDRV.386 is not the one that is known\n");
        free(b);
    }
    return a_rom && a_module;
}

/* ------------------------------------------------------------- the rest */

void awe32_frame(float *left, float *right)
{
    int32_t l[2], r[2];
    for (int i = 0; i < 2; i++) emu8000_frame(&l[i], &r[i]);
    *left = (float)(l[0] + l[1]) * 0.5f;
    *right = (float)(r[0] + r[1]) * 0.5f;
}

void awe32_state_list(os_state *io)
{
    os_state_var(io, a_channel);
    os_state_var(io, a_voice);
    emu8000_state_list(io);
}
