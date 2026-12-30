/*
 * music_gravis.c - the driver HMI's MIDI player uses for a Gravis UltraSound ("HMI MIDI Driver For GUS",
 * gusmidi.com in HMIMDRV.386), read from its code: a MIDI message becomes writes of the GF1's
 * registers.  Addresses are the module's own.
 *
 * WHAT IT PLAYS.  Nothing of the game's: the instruments are what a program of Gravis's,
 * LOADPATS, had left in the card's memory before the game was started, with a table of them that
 * the driver finds there (gravis_patches.c does both).
 *
 * A NOTE (0x5df4): the instrument's sample whose range has the note, the last of those that follow each
 * other; a voice (0x735c), from the third on: the first free one, or else among those that are
 * let go, or if there are none among all, the oldest, silenced at once; then its registers.
 *
 * THE ENVELOPE is the sample's: six levels and how fast to each.  The chip goes to a level by itself and
 * says when it is there; the driver looks 120 times a second and sends it to the next (0x6920).  A
 * sample that says so waits at the third until its note ends (0x6384), and the sixth ends the
 * voice: its loop with it, and at the sample's end it is free (0x68a0).
 *
 * VOLUME (0x4f94) = table[velocity] x (master + 64) x table[channel's volume] / 48705; an envelope's level is taken of it.
 * When the channel's volume changes, a voice goes to where its envelope would now be, and from there to the same next level.
 * Pan is heard at once.  The bend moves the pitch, modulation is a vibrato worked out in steps (0x56b8).
 *
 * Not here, as no instrument of these songs has it: samples without an envelope, and instruments of several
 * layers; and the loading of instruments during the game.
 */
#include <stdio.h>
#include <string.h>
#include "common/gf1.h"
#include "common/gravis_patches.h"
#include "common/maths.h"
#include "common/music_gravis.h"
#include "engine/state.h"

enum { MASTER = 0x6e, NO_PAN = 0x10, LEVEL_LEAST = 5, LEVEL_MOST = 0xfb };

/* what a voice is doing (+0x13 of the driver's record) */
enum { PLAYING = 1, SUSTAINED = 2, LET_GO = 4, ENDING = 8 };
/* the chip's control bits (gf1.c) */
enum { STOPPED = 3, LOOP = 8, BOTH_WAYS = 0x10, ASK = 0x20, BACKWARDS = 0x40 };

typedef struct {
    int32_t  program;                                   /* -1: never told */
    int32_t  pedal, volume, bend, pan;                  /* bend: 1024 the middle; volume: with the expression in it */
    int32_t  depth, rate, sweep;                        /* of the vibrato that modulation makes */
    int32_t  asked_volume, expression, range, rpn_high, rpn_low;
} channel;

typedef struct {
    int32_t  sample;                                    /* its number (gravis_patches.h) */
    int32_t  part;                                      /* how far a level's way was gone when the volume changed, in 1024ths */
    int32_t  bent;                                      /* the pitch with the bend; `pitch`: without */
    int32_t  pitch, vibrato;                            /* vibrato: its greatest, on the pitch's scale */
    int32_t  volume;
    uint32_t age;
    uint8_t  tremolo_low, tremolo_high, tremolo_step;
    uint8_t  status, control, ramp;
    uint8_t  resume;                                    /* 1 + the level it was on its way to when the volume changed */
    uint8_t  count, sweep, quarter, period;             /* the vibrato's */
    uint8_t  stage, velocity, channel, held, to, from;
    uint8_t  note, pedalled;                            /* the note, 0 when let go; and that it was let go under the pedal */
    uint8_t  taken, let_go;                             /* for the choice of a voice */
} voice;

static channel  g_gravis_channel[16];
static voice    g_gravis_voice[GF1_VOICES];
static uint32_t g_gravis_clock;
static int32_t  g_gravis_vibrating;                     /* 0x823a: how many voices have a vibrato */

/* 0x75c8: velocity, and a channel's volume, to loudness */
static const uint8_t loudness[128] = {
    0, 129, 145, 155, 161, 166, 171, 174, 177, 180, 182, 185, 187, 188, 190, 192, 193, 195, 196, 197, 198, 199, 201, 202, 203, 203, 204, 205, 206, 207, 208, 208,
    209, 210, 211, 211, 212, 213, 213, 214, 214, 215, 215, 216, 217, 217, 218, 218, 219, 219, 219, 220, 220, 221, 221, 222, 222, 222, 223, 223, 224, 224, 224, 225,
    225, 226, 227, 228, 229, 230, 231, 231, 232, 233, 234, 234, 235, 236, 236, 237, 238, 238, 239, 239, 240, 241, 241, 242, 242, 243, 243, 244, 244, 244, 245, 245,
    246, 246, 247, 247, 247, 248, 248, 249, 249, 249, 250, 250, 250, 251, 251, 251, 252, 252, 252, 253, 253, 253, 254, 254, 254, 254, 255, 255, 255, 255, 255, 255
};
/* 0x7648: a semitone more, in 1024ths */
static const int32_t semitone[12] = { 1024, 1085, 1149, 1218, 1290, 1367, 1448, 1534, 1625, 1722, 1825, 1933 };
/* 0x7864: the notes in thousandths of a hertz, and one more that is none */
static const int32_t note_pitch[129] = {
    8175, 8661, 9177, 9722, 10300, 10913, 11562, 12249, 12978, 13750, 14567, 15433, 16351, 17323, 18354, 19445, 20601, 21826, 23124, 24499, 25956, 27500, 29135, 30867,
    32703, 34647, 36708, 38890, 41203, 43653, 46249, 48999, 51913, 55000, 58270, 61735, 65406, 69295, 73416, 77781, 82406, 87307, 92498, 97998, 103826, 110000, 116540, 123470,
    130812, 138591, 146832, 155563, 164813, 174614, 184997, 195997, 207652, 220000, 233081, 246941, 261625, 277182, 293664, 311126, 329627, 349228, 369994, 391995, 415304, 440000, 466163, 493883,
    523251, 554365, 587329, 622253, 659255, 698456, 739988, 783990, 830609, 880000, 932327, 987766, 1046502, 1108730, 1174659, 1244507, 1318510, 1396912, 1479977, 1567981, 1661218, 1760000, 1864655, 1975533,
    2093004, 2217461, 2349318, 2489015, 2637020, 2793825, 2959955, 3135963, 3322437, 3520000, 3729310, 3951066, 4186009, 4434922, 4698636, 4978031, 5274040, 5587651, 5919910, 6271926, 6644875, 7040000, 7458620, 7902132,
    8372018, 8869844, 9397272, 9956063, 10548081, 11175303, 11839821, 12543854, 0
};

/* ------------------------------------------------------------- the chip's frames */

/* The driver waits for a voice to fall silent before it gives it to another note.  The chip goes on
   meanwhile, and what it plays then is heard before what it plays next: it is kept here. */
enum { AHEAD = 2048 };
static int32_t  g_gravis_ahead[AHEAD][2];
static uint32_t g_gravis_ahead_from, g_gravis_ahead_count;

static void chip_goes_on(void)
{
    int32_t l, r;
    gf1_frame(&l, &r);
    if (g_gravis_ahead_count >= AHEAD) return;
    int32_t *at = g_gravis_ahead[(g_gravis_ahead_from + g_gravis_ahead_count++) % AHEAD];
    at[0] = l;
    at[1] = r;
}

static void chip_next(int32_t *l, int32_t *r)
{
    if (!g_gravis_ahead_count) { gf1_frame(l, r); return; }
    *l = g_gravis_ahead[g_gravis_ahead_from][0];
    *r = g_gravis_ahead[g_gravis_ahead_from][1];
    g_gravis_ahead_from = (g_gravis_ahead_from + 1) % AHEAD;
    g_gravis_ahead_count--;
}

/* ------------------------------------------------------------- the voices */

static const gravis_sample *sample_of(const voice *v)
{
    static const gravis_sample none;
    const gravis_sample *s = gravis_sample_at(v->sample);
    return s ? s : &none;
}

static void ramp_write(const voice *v) { gf1_byte(0x0d, v->ramp); }
static void place_write(unsigned low, unsigned high, uint32_t at) { gf1_word(low, at & 0xffff); gf1_word(high, at >> 16); }
static int  level_at(const voice *v, int part) { return part * v->volume / 0xff; }
static int  at_least(int level) { return level < LEVEL_LEAST ? LEVEL_LEAST : level; }

static int has_vibrato(const voice *v) { return sample_of(v)->vibrato_depth || g_gravis_channel[v->channel].depth; }

/* 0x7648's steps, `by` a whole number and `part` of `whole` of the next */
static int32_t bend_of(unsigned by, unsigned part, unsigned whole)
{
    const int32_t a = semitone[by % 12] << by / 12, b = semitone[(by + 1) % 12] << (by + 1) / 12;
    return a + (int32_t)((uint32_t)(b - a) * part / whole);
}

/* 0x5b70: to silence as fast as it goes */
static void voice_hush(int i)
{
    voice *v = &g_gravis_voice[i];
    if (!(v->status & PLAYING)) return;
    v->status = (v->status & 0xf1) | LET_GO | ENDING;
    gf1_voice((unsigned)i);
    gf1_byte(0x0d, STOPPED);
    if (gf1_volume() >> 8 <= LEVEL_LEAST) return;
    v->ramp = BACKWARDS;
    gf1_byte(0x07, LEVEL_LEAST);
    gf1_byte(0x06, 0x3f);
    ramp_write(v);
}

/* 0x5c80: once it is silent, free */
static void voice_free(int i)
{
    voice *v = &g_gravis_voice[i];
    if (!(v->status & PLAYING)) return;
    gf1_voice((unsigned)i);
    for (int n = 0; n < AHEAD && !gf1_ramp_stopped(); n++) chip_goes_on();
    gf1_byte(0x00, STOPPED);
    v->status = v->resume = 0;
    v->taken = v->pedalled = v->note = 0;
    if (has_vibrato(v)) g_gravis_vibrating--;
}

/* 0x735c */
static int voice_take(void)
{
    int best = -1;
    for (int i = 2; i < GF1_VOICES; i++) {
        const voice *v = &g_gravis_voice[i], *b = &g_gravis_voice[best < 0 ? i : best];
        if (!v->taken) { best = i; break; }
        if (best < 0 || v->let_go > b->let_go || (v->let_go == b->let_go && v->age < b->age)) best = i;
    }
    voice *v = &g_gravis_voice[best];
    if (v->taken) { voice_hush(best); voice_free(best); }
    v->taken = 1;
    v->let_go = 0;
    v->age = g_gravis_clock++;
    return best;
}

/* 0x581c: the vibrato's depth and pace, modulation's or else the sample's own */
static void vibrato_set(voice *v, int begins)
{
    const channel *c = &g_gravis_channel[v->channel];
    const gravis_sample *s = sample_of(v);
    const unsigned depth = (unsigned)(c->depth ? c->depth : s->vibrato_depth);
    const unsigned rate = (unsigned)(c->depth ? c->rate : s->vibrato_rate), sweep = (unsigned)(c->depth ? c->sweep : s->vibrato_sweep);
    const unsigned pace = (rate * 0x91e + 5000) / 100;
    v->period = (uint8_t)(120000 / (pace * 4) + (12000 % (pace * 4) > pace * 2));
    if (!v->period) v->period = 1;
    v->vibrato = (int16_t)((((uint32_t)(v->bent * bend_of(depth / 21, depth % 21, 21)) >> 10) - (uint32_t)v->bent) >> 1);
    if (begins) { v->count = v->quarter = 0; v->sweep = (uint8_t)sweep; }
}

/* 0x597c: where a tremolo goes between, and how fast */
static void tremolo_set(voice *v)
{
    const gravis_sample *s = sample_of(v);
    const unsigned depth = s->tremolo_depth + 1u, half = depth >> 4, odd = depth >> 3 & 1;
    unsigned middle = (unsigned)level_at(v, s->level[2]);
    if (middle - half < LEVEL_LEAST) middle = half + LEVEL_LEAST;       /* (unsigned: below zero is far above) */
    if (middle + half + odd > LEVEL_MOST) middle = LEVEL_MOST - half - odd;
    v->tremolo_low = (uint8_t)(middle - half);
    v->tremolo_high = (uint8_t)(middle + half + odd);
    const uint32_t each = 5000000u / (s->tremolo_rate * 0x91eu + 5000) * 100000u;
    uint32_t way = GF1_VOICES * 16u * ((uint32_t)(v->tremolo_high - v->tremolo_low) << 4), slower = 0;
    while (slower <= 3 && way <= each) { way <<= 3; slower++; }
    if (slower > 3) slower = 3;
    uint8_t step = (uint8_t)((each / 2 + way) / each);
    if (step > 0x3f) step = 0x3f;
    v->tremolo_step = (uint8_t)(step | slower << 6);
}

/* 0x5aa4: a note's pitch to the chip's, on a sample */
static int32_t chip_pitch(const gravis_sample *s, uint32_t pitch)
{
    return (uint16_t)(((s->rate >> 1) + (((pitch << 9) + (s->root >> 1)) / s->root << 9)) / s->rate);
}

/* 0x5af8: a note on a sample whose notes are not a semitone apart */
static int32_t scaled_pitch(const gravis_sample *s, int note)
{
    const int32_t way = (note - s->scale_note) * s->scale, part = way & 0x3ff;
    int32_t n = (way >> 10) + s->scale_note;
    if (n < 0) n = 0;
    if (n >= 0x80) return 0;
    const int32_t a = note_pitch[n], b = note_pitch[n + 1];
    if (n >= 0x5f) return ((a >> 5) + ((b - (a >> 5)) * part >> 10)) << 5;         /* (one of the two is not made smaller: the driver's slip) */
    return a + ((b - a) * part >> 10);
}

static void note_off(int chan, int note);

/* 0x5df4 */
static void note_on(int chan, int program, int note, int velocity)
{
    const channel *c = &g_gravis_channel[chan];
    const gravis_sample *s = NULL;
    int32_t pitch = 0;
    int n = program < 0 ? 0 : gravis_patch(program, &s);
    if (!n) return;
    pitch = s->scale == 0x400 ? note_pitch[note] : scaled_pitch(s, note);
    for (;; s++, n--) {
        if (!n) return;
        const int has = (uint32_t)pitch >= s->low && (uint32_t)pitch <= s->high;
        if (has && (n == 1 || (uint32_t)pitch < s[1].low || (uint32_t)pitch > s[1].high)) break;
    }
    const int i = voice_take();
    voice *v = &g_gravis_voice[i];
    v->note = (uint8_t)note;
    v->pedalled = 0;
    v->channel = (uint8_t)chan;
    v->velocity = (uint8_t)(velocity < 1 ? 1 : velocity);
    v->volume = loudness[v->velocity] * (MASTER + 0x40) * loudness[c->volume] / 0xbe41;
    v->sample = gravis_sample_number(s);
    v->pitch = chip_pitch(s, (uint32_t)pitch);
    v->bent = c->bend == 0x400 ? v->pitch : (uint16_t)((uint32_t)(v->pitch * c->bend) >> 10);
    gf1_voice((unsigned)i);
    gf1_word(0x01, (unsigned)v->bent * 2);
    gf1_byte(0x0c, (unsigned)(c->pan == NO_PAN ? s->pan : c->pan));
    v->control = (uint8_t)((s->modes & GRAVIS_LOOP ? LOOP : 0) | (s->modes & GRAVIS_BOTH_WAYS ? BOTH_WAYS : 0) | (s->modes & GRAVIS_BACKWARDS ? BACKWARDS : 0));
    place_write(0x0b, 0x0a, s->modes & GRAVIS_BACKWARDS ? s->end : s->start);
    place_write(0x03, 0x02, s->loop_start);
    place_write(0x05, 0x04, s->loop_end);
    v->stage = 0;
    gf1_byte(0x06, s->step[0]);
    gf1_byte(0x07, LEVEL_LEAST);
    v->held = v->from = 0;
    v->to = (uint8_t)at_least(level_at(v, s->level[0]));
    gf1_byte(0x08, v->to);
    v->ramp = ASK;
    if (has_vibrato(v)) { vibrato_set(v, 1); g_gravis_vibrating++; }
    if (s->tremolo_depth) tremolo_set(v);
    v->status = PLAYING;
    v->resume = 0;
    ramp_write(v);
    gf1_byte(0x00, v->control);
}

/* 0x6384 */
static void note_off(int chan, int note)
{
    int i = 0;
    if (g_gravis_channel[chan].pedal) {
        for (i = 0; i < GF1_VOICES; i++)
            if (g_gravis_voice[i].note == note && g_gravis_voice[i].channel == chan) g_gravis_voice[i].pedalled = 1;
        return;
    }
    while (i < GF1_VOICES && (g_gravis_voice[i].note != note || g_gravis_voice[i].channel != chan)) i++;
    if (i == GF1_VOICES) return;
    voice *v = &g_gravis_voice[i];
    v->let_go = 1;
    if (!(v->status & PLAYING) || v->status & LET_GO) return;
    v->note = v->pedalled = 0;
    v->status = (v->status & ~(SUSTAINED | LET_GO)) | LET_GO;
    const gravis_sample *s = sample_of(v);
    if (!(s->modes & GRAVIS_SUSTAIN)) return;
    gf1_voice((unsigned)i);
    gf1_byte(0x0d, STOPPED);
    if (v->stage < 3) v->stage = 3;
    v->ramp = (v->ramp | ASK) & ~(LOOP | BOTH_WAYS);
    gf1_byte(0x06, s->step[3]);
    const unsigned now = gf1_volume() >> 8;
    if (!v->held && v->volume) v->held = (uint8_t)(now * 0xff / (unsigned)v->volume);
    v->from = (uint8_t)now;
    v->to = (uint8_t)at_least(level_at(v, s->level[3]));
    if (s->level[3] <= now) {
        v->ramp |= BACKWARDS;
        gf1_byte(0x07, v->to);
        gf1_byte(0x08, now);
    } else {
        v->ramp &= ~BACKWARDS;
        gf1_byte(0x07, now);
        gf1_byte(0x08, v->to);
    }
    ramp_write(v);
}

/* ------------------------------------------------------------- what the chip asks (0x4dc8) */

/* 0x68a0: a voice has come to the end of its samples */
static void wave_ended(int i)
{
    voice *v = &g_gravis_voice[i];
    if (!(v->status & PLAYING)) return;
    v->control &= 0x5f;
    gf1_voice((unsigned)i);
    gf1_byte(0x00, v->control);
    if (v->status & ENDING && v->stage) { voice_hush(i); voice_free(i); }
}

/* 0x6920: its volume is where it was to go */
static void level_reached(int i)
{
    voice *v = &g_gravis_voice[i];
    if (!(v->status & PLAYING)) return;
    const gravis_sample *s = sample_of(v);
    v->ramp &= 0x5f;
    gf1_voice((unsigned)i);
    gf1_byte(0x0d, STOPPED);
    const unsigned now = gf1_volume();
    const int next = !v->resume;
    if (next) v->stage++;
    else { v->stage = v->resume - 1; v->resume = 0; }
    if (next) v->from = v->to;
    if (v->stage >= 6) {                                /* the last: the loop ends, and the rest of the sample is played */
        v->status = (v->status & 0xf1) | LET_GO | ENDING;
        v->control = (v->control & 0xd7) | ASK;
        if (s->modes & GRAVIS_BACKWARDS) place_write(0x03, 0x02, s->start);
        else place_write(0x05, 0x04, s->end);
        gf1_byte(0x00, v->control);
    } else if (v->stage == 3 && s->modes & GRAVIS_SUSTAIN && !(v->status & LET_GO)) {
        v->status |= SUSTAINED;
        v->held = s->level[2];
        if (s->tremolo_depth) {
            if (v->tremolo_low < now >> 4) v->ramp |= BACKWARDS;
            else v->ramp &= ~BACKWARDS;
            gf1_byte(0x06, v->tremolo_step);
            gf1_byte(0x07, v->tremolo_low);
            gf1_byte(0x08, v->tremolo_high);
            v->ramp |= LOOP | BOTH_WAYS;
        }
    } else {
        v->ramp |= ASK;
        gf1_byte(0x06, s->step[v->stage]);
        if (next) v->to = (uint8_t)at_least(level_at(v, s->level[v->stage]));
        if (now >> 8 < v->to) { v->ramp &= ~BACKWARDS; gf1_byte(0x08, v->to); }
        else { v->ramp |= BACKWARDS; gf1_byte(0x07, v->to); }
    }
    ramp_write(v);
}

/* 0x56b8 */
static void vibrato_step(void)
{
    for (int i = 0; i < GF1_VOICES; i++) {
        voice *v = &g_gravis_voice[i];
        if (!(v->status & PLAYING) || !has_vibrato(v)) continue;
        int32_t by = v->count * v->vibrato / v->period;             /* up, back, down, and back */
        if (v->quarter == 1) by = v->vibrato - by;
        else if (v->quarter == 2) by = -by;
        else if (v->quarter == 3) by = by - v->vibrato;
        const int whole = sample_of(v)->vibrato_sweep;
        if (v->sweep && whole) { by = by * (whole - v->sweep) / whole; v->sweep--; }
        gf1_voice((unsigned)i);
        gf1_word(0x01, (unsigned)(v->bent + by) * 2);
        if (++v->count >= v->period) { v->count = 0; v->quarter = (v->quarter + 1) % 4; }
    }
}

/* 0x4390 */
void gravis_tick(void)
{
    unsigned i;
    int wave, ramp;
    uint32_t waves = 0, ramps = 0;                      /* a voice that asks twice in one look is heard every other time */
    while (gf1_attention(&i, &wave, &ramp)) {
        const uint32_t bit = 1u << i;
        const int playing = g_gravis_voice[i].status & PLAYING;
        if (wave) {
            if (waves & bit) waves &= ~bit;
            else if (playing) { wave_ended((int)i); waves |= bit; }
        }
        if (ramp) {
            if (ramps & bit) ramps &= ~bit;
            else if (playing) { level_reached((int)i); ramps |= bit; }
        }
    }
    if (g_gravis_vibrating) vibrato_step();
}

/* ------------------------------------------------------------- a channel's changes */

/* 0x4f94: a voice's volume is worked out again, and it goes to where its envelope would be */
static void voice_volume(int i, int volume)
{
    voice *v = &g_gravis_voice[i];
    const gravis_sample *s = sample_of(v);
    v->volume = loudness[volume] * (MASTER + 0x40) * loudness[v->velocity] / 0xbe41;
    if (s->tremolo_depth) tremolo_set(v);
    gf1_voice((unsigned)i);
    v->ramp &= 0x47;
    gf1_byte(0x0d, STOPPED);
    const int now = (int)gf1_volume();
    const int waits = v->stage == 3 && s->modes & GRAVIS_SUSTAIN;
    if (!v->resume) {
        if (v->to == v->from || (waits && v->status & SUSTAINED)) v->part = 0x400;
        else {
            v->part = ((now >> 4) - v->from * 16) * 0x400 / ((v->to - v->from) * 16);
            if (v->part < 0) v->part = -v->part;
            else if (!v->part) v->part = 0x400;
        }
        if (v->part > 0x400) v->part = 0x400;
    }
    int from, to;
    if (!v->stage) { to = level_at(v, s->level[0]); from = 0; }
    else if (v->stage >= 6) from = to = level_at(v, s->level[5]);
    else if (waits) {
        from = level_at(v, v->held);
        to = v->status & SUSTAINED ? from : level_at(v, s->level[3]);
    } else { from = level_at(v, s->level[v->stage - 1]); to = level_at(v, s->level[v->stage]); }
    from = at_least(from);
    to = at_least(to);
    int here = from + ((to - from) * v->part + 0x200) / 0x400;
    if (here > LEVEL_MOST) here = LEVEL_MOST;
    if (here < LEVEL_LEAST) here = LEVEL_LEAST;
    if (here < now >> 8) {
        v->ramp |= BACKWARDS;
        gf1_byte(0x07, (unsigned)here);
        gf1_byte(0x08, (unsigned)now >> 8);
    } else if (here > now >> 8) {
        if (v->stage > 3) here = now >> 8;              /* a voice that is let go is not made louder */
        else {
            v->ramp &= ~BACKWARDS;
            gf1_byte(0x07, (unsigned)now >> 8);
            gf1_byte(0x08, (unsigned)here);
        }
    }
    if (here != now >> 8) {
        v->from = (uint8_t)from;
        v->to = (uint8_t)to;
        gf1_byte(0x06, 0x43);
    }
    v->resume = v->stage + 1;
    v->ramp |= ASK;
    ramp_write(v);
}

static int plays(int i, int chan) { return g_gravis_voice[i].status & PLAYING && g_gravis_voice[i].channel == chan; }

/* 0x535c */
static void volume_set(int chan)
{
    channel *c = &g_gravis_channel[chan];
    c->volume = c->asked_volume * c->expression / 0x7f;
    if (c->volume < 1) c->volume = 1;
    for (int i = 0; i < GF1_VOICES; i++) if (plays(i, chan)) voice_volume(i, c->volume);
}

/* 0x53e4 */
static void bend_set(int chan, int32_t bend)
{
    for (int i = 0; i < GF1_VOICES; i++) {
        voice *v = &g_gravis_voice[i];
        if (!plays(i, chan)) continue;
        v->bent = (uint16_t)((uint32_t)(v->pitch * bend) >> 10);
        if (has_vibrato(v)) vibrato_set(v, 1);
        gf1_voice((unsigned)i);
        gf1_word(0x01, (unsigned)v->bent * 2);
    }
    g_gravis_channel[chan].bend = bend;
}

/* 0x5544 */
static void modulation_set(int chan, int value)
{
    channel *c = &g_gravis_channel[chan];
    const int before = c->depth;
    c->depth = value ? value * 30 / 128 + 2 : 0;
    c->rate = 200;
    c->sweep = 0;
    for (int i = 0; i < GF1_VOICES; i++) {
        voice *v = &g_gravis_voice[i];
        if (!plays(i, chan)) continue;
        const int own = sample_of(v)->vibrato_depth != 0;
        g_gravis_vibrating += (own || c->depth) - (own || before);
        if (own || c->depth) vibrato_set(v, !c->depth);
    }
}

/* 0x680c */
static void pedal_set(int chan, int down)
{
    g_gravis_channel[chan].pedal = down;
    if (down) return;
    for (int i = 0; i < GF1_VOICES; i++) {
        const voice *v = &g_gravis_voice[i];
        if (v->channel == chan && v->pedalled && v->note) note_off(chan, v->note);
    }
}

/* 0x6de4 */
static void pan_set(int chan, int value)
{
    g_gravis_channel[chan].pan = value >> 3;
    for (int i = 0; i < GF1_VOICES; i++) {
        if (!plays(i, chan)) continue;
        gf1_voice((unsigned)i);
        gf1_byte(0x0c, (unsigned)value >> 3);
    }
}

/* 0x6f10: 14 bits, 0x2000 the middle */
static void bend_message(int chan, int value)
{
    int32_t by = (value - 0x2000) * g_gravis_channel[chan].range, bend = 0x400;
    const int down = by < 0;
    if (down) by = -by;
    if (g_gravis_channel[chan].range) bend = bend_of((unsigned)by >> 13, (unsigned)by & 0x1fff, 0x2000);
    bend_set(chan, down ? 0x100000 / bend : bend);
}

/* 0x6ff8 */
static void controller(int chan, int which, int value)
{
    channel *c = &g_gravis_channel[chan];
    switch (which) {
    case 1: modulation_set(chan, value); break;
    case 6: if (!c->rpn_high && !c->rpn_low) c->range = value > 0x18 ? 0x18 : value; break;
    case 7: c->asked_volume = value; volume_set(chan); break;
    case 10: pan_set(chan, value); break;
    case 11: c->expression = value; volume_set(chan); break;
    case 64: pedal_set(chan, value >= 0x18); break;
    case 100: c->rpn_low = value; break;
    case 101: c->rpn_high = value; break;
    case 121:
        pedal_set(chan, 0);
        modulation_set(chan, 0);
        bend_set(chan, 0x400);
        c->asked_volume = 100;
        c->expression = 0x7f;
        volume_set(chan);                               /* (the pan stays: the driver means to give it back to the samples, with two numbers the wrong way round) */
        break;
    case 120: case 123: case 124: case 125: case 126: case 127:             /* 0x6e84 */
        for (int i = 0; i < GF1_VOICES; i++) if (plays(i, chan)) voice_hush(i);
        for (int i = 0; i < GF1_VOICES; i++) if (plays(i, chan)) voice_free(i);
        break;
    default: break;
    }
}

/* 0x4256 */
void gravis_message(int status, int a, int b)
{
    const int chan = status & 15;
    a &= 127; b &= 127;
    switch (status & 0xf0) {
    case 0x90:
        if (b) { note_on(chan, chan == 9 ? 128 + a : g_gravis_channel[chan].program, a, b); break; }
        /* fall through */
    case 0x80: note_off(chan, a); break;
    case 0xb0: controller(chan, a, b); break;
    case 0xc0: g_gravis_channel[chan].program = a; break;
    case 0xe0: bend_message(chan, a | b << 7); break;
    default: break;
    }
}

/* ------------------------------------------------------------- the rest */

int gravis_ready(void) { return gravis_patches_load(); }

/* 0x46f4, 0x4ed0 */
void gravis_init(void)
{
    memset(g_gravis_voice, 0, sizeof g_gravis_voice);
    memset(g_gravis_channel, 0, sizeof g_gravis_channel);
    for (int i = 0; i < GF1_VOICES; i++) g_gravis_voice[i].sample = -1;
    for (int i = 0; i < 16; i++) {
        channel *c = &g_gravis_channel[i];
        c->program = -1;
        c->volume = c->asked_volume = 100;
        c->expression = 0x7f;
        c->bend = 0x400;
        c->range = 2;
        c->pan = NO_PAN;
    }
    g_gravis_clock = 0;
    g_gravis_vibrating = 0;
    g_gravis_ahead_from = g_gravis_ahead_count = 0;
    gf1_reset();
}

/*
 * THE SOUND.  25725 frames a second to the mixer's 22050: seven of the chip's for six of ours, so each
 * of ours lies at one of six places between two of the chip's, and is worked out from the 32 frames around it
 * (a sinc in a raised-cosine window), without what is above the 11025 Hz the mixer can hold.  The
 * card itself gives the frames as they come to a filter of its own.
 */
enum { AROUND = 32, PLACES = 6, STEP = 7 };
static float    g_gravis_filter[PLACES][AROUND];
static float    g_gravis_heard[AROUND][2];              /* the chip's last frames, in a ring */
static uint32_t g_gravis_heard_at, g_gravis_place;

static void filter_make(void)
{
    if (g_gravis_filter[0][AROUND / 2] != 0.0f) return;
    const double pi = 3.14159265358979323846, cut = 10000.0 / GF1_RATE * 2.0;
    for (int p = 0; p < PLACES; p++) {
        double sum = 0.0, c[AROUND];
        for (int i = 0; i < AROUND; i++) {
            const double x = i - (AROUND / 2 - 1) - (double)p / PLACES, a = pi * x * cut;
            c[i] = (x == 0.0 ? 1.0 : sin(a) / a) * (0.5 + 0.5 * cos(pi * x / (AROUND / 2)));
            sum += c[i];
        }
        for (int i = 0; i < AROUND; i++) g_gravis_filter[p][i] = (float)(c[i] / sum);
    }
}

/* The port's own: the songs as loud as on the FM chips (their mean over a minute of four songs).  The card has an
   output of its own and a knob on what is there; what 86Box's chip gives is a sixth. */
#define LOUDER 6.0f

void gravis_frame(float *left, float *right)
{
    float l = 0.0f, r = 0.0f;
    filter_make();
    for (g_gravis_place += STEP; g_gravis_place >= PLACES; g_gravis_place -= PLACES) {
        int32_t a, b;
        chip_next(&a, &b);
        g_gravis_heard[g_gravis_heard_at][0] = (float)a;
        g_gravis_heard[g_gravis_heard_at][1] = (float)b;
        g_gravis_heard_at = (g_gravis_heard_at + 1) % AROUND;
    }
    for (int i = 0; i < AROUND; i++) {
        const float *at = g_gravis_heard[(g_gravis_heard_at + (uint32_t)i) % AROUND], f = g_gravis_filter[g_gravis_place][i];
        l += at[0] * f;
        r += at[1] * f;
    }
    *left = l * LOUDER;
    *right = r * LOUDER;
}

void gravis_state_list(os_state *io)
{
    os_state_var(io, g_gravis_channel);
    os_state_var(io, g_gravis_voice);
    os_state_var(io, g_gravis_clock);
    os_state_var(io, g_gravis_vibrating);
    os_state_var(io, g_gravis_ahead);
    os_state_var(io, g_gravis_ahead_from);
    os_state_var(io, g_gravis_ahead_count);
    os_state_var(io, g_gravis_heard);
    os_state_var(io, g_gravis_heard_at);
    os_state_var(io, g_gravis_place);
    gf1_state_list(io);
}
