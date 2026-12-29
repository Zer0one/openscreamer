/*
 * sound.c - the game's sound effects, mixed here for the host's device (host/sound.h).
 *
 * The original goes through the HMI Sound Operating System; all of that is
 * replaced here.  What is kept is what the game asks of it (0x1f708 start a
 * sample, 0x1f870 stop it, 0x1f7d4 set its pitch, 0x1f754 swap the sample a
 * voice is playing, 0x1f79c start it unless it is already playing):
 *
 *   - the samples are the .RAW files of SOUND.DAT: 8-bit unsigned, mono,
 *     11025 Hz (0x1f1eb sets the driver up with 0x2b11);
 *   - SFXSBASE.DTR in GEN.DAT lists the effects, and a sample's NUMBER in the
 *     game is its row there: 0 skidfx, 1 crash, 2 oppmotor, 3 automoto,
 *     4 wallh1, 5 hit_0, 6 click, 7 autogall, 8 dentone, 9 door, 10 taz3,
 *     11 taz4.  Each row: name, volume (low 16 bits, 0x7fff = full), loop
 *     (-1 = for ever, 0 = once, n = n times round the loop), loop start and
 *     length in samples, pitch, pan;
 *   - a pitch is 16.16: 0x10000 plays the sample at its own rate.
 */
#include "common/sound.h"
#include "common/sound_sb16.h"

#include <ctype.h>
#include "common/maths.h"
#include <stdint.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host/port.h"
#include "host/sound.h"
#include "engine/state.h"

#define RATE_SAMPLE 11025
#define RATE_OUT    22050
#define VOICES      32

/* music.c */
void music_frame(float *left, float *right);   /* one output frame at RATE_OUT */
int  music_play(const char *dir, int number);
void music_stop(void);
void music_volume(float v);                    /* the chip in the mix: the port's own */
void music_master(float m);                    /* the game's music volume, 1 = as it starts */

typedef struct {
    char     name[16];
    uint8_t *data;
    int      len;
    float    volume;
    int      loop, loop_start, loop_len;
} sample;

typedef struct {
    const sample *s;
    double pos, step;
    int    loops_left;      /* -1 = for ever */
    float  gain;            /* set by the game per voice: distance */
    float  pan;             /* -1 left .. 0 middle .. +1 right */
    rally_sb16_levels sb16;
    int    stop_pending;    /* Rally SB16 releases the slot when the mixer runs. */
    int    serial;          /* identifies this start, so a stale handle does nothing */
} voice;

static sample g_sample[SND_MAX];
static int    g_nsample;
static voice  g_voice[VOICES];
static int    g_serial = 1;
static int    g_open;
static FILE  *g_wav;
static long   g_wav_frames;
static char   g_dir[512];

static uint8_t *load_raw(const char *name, int *len)
{
    char file[700], up[32];
    int i = 0;
    for (; name[i] && i < 31; i++) up[i] = (char)toupper((unsigned char)name[i]);
    up[i] = 0;
    snprintf(file, sizeof file, "%s/%s.RAW", g_dir, up);
    FILE *f = fopen(file, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)(n > 0 ? n : 1));
    if (n <= 0 || fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); fclose(f); return NULL; }
    fclose(f);
    *len = (int)n;
    return d;
}

int snd_add(const char *name, float volume, int loop, int loop_start, int loop_len)
{
    if (g_nsample >= SND_MAX) return -1;
    sample *s = &g_sample[g_nsample];
    memset(s, 0, sizeof *s);
    snprintf(s->name, sizeof s->name, "%s", name);
    s->data = load_raw(name, &s->len);
    s->volume = volume;
    s->loop = loop;
    s->loop_start = loop_start;
    s->loop_len = loop_len;
    if (!s->data) fprintf(stderr, "sound: no sample %s\n", name);
    return g_nsample++;
}

int snd_find(const char *name)
{
    for (int i = 0; i < g_nsample; i++)
        if (!strcasecmp(g_sample[i].name, name)) return i;
    return -1;
}

/*
 * Two channels.  The game gives HMI a pan of 0..0xffff per voice (0x8000 =
 * middle; 0xc6670); how HMI turns that into two volumes is inside the driver
 * that is not kept, so the law here is the port's own: the middle is full on
 * both sides and a voice fades out of the far side linearly.
 */
/*
 * THE EFFECTS ARE MIXED AS THE GAME'S DRIVER MIXED THEM (2026-10-09, after
 * Danik found the engines quiet and muffled beside the original's).
 *
 *  - The game opens its digital driver at 11025 Hz (0x1f1eb: 0x2b11) and the
 *    samples are 8-bit.  A voice played off its own pitch is stepped through
 *    by whole samples, nothing smoothed between them -- that roughness is the
 *    brightness of the original's engines.  The port used to mix at 22050 Hz
 *    and slide from each sample to the next, which is a low-pass filter: the
 *    muffling.  Now an effects sample is worked out 11025 times a second
 *    from the nearest stored sample and held for two output frames.
 *  - Loudness: a sample at full volume fills the driver's 8-bit range, and
 *    the game's master volume for effects starts at 0x6000 of 0x7fff (the
 *    same number as the music's and the speech's: 0x1bc2f).  So one sample
 *    step is 256 x 0.75 = 192 of the 16-bit output; the port had 80 "for
 *    headroom".  Several loud voices together saturate, as 8 bits did.
 *  OS_SFXVOL=x scales it (1 = as above).
 */
/*
 * THE CARD'S OUTPUT FILTER (2026-10-11, after Danik found every effect brighter
 * and thinner than the original's -- the aeroplane "like a phone speaker").
 * Holding each 11025 Hz value for two output frames, as the port did for two
 * days, is a converter with nothing after it: every sound comes with a copy
 * of itself mirrored above 5.5 kHz, almost as loud.  No PC sound card let
 * that out.  A Sound Blaster Pro has a low-pass filter at 3.2 kHz on its
 * output, on by default; later cards and the emulators cut at or under half
 * the playing rate as well.  So the effects (not the music: that was the
 * card's FM chip, another path) go through a two-pole low-pass at 3.2 kHz
 * here.  The roughness of a voice stepped through by whole samples is still
 * made at 11025 Hz, before the filter, as in the driver.
 * OS_SFXLP=<Hz> moves the cut (0 = no filter, the port of 2026-10-09).
 */
static float g_sfx_gain = 192.0f, g_sfx_base = 192.0f, g_music_base = 0.6f;
/* a CD song's loudness in the mix (its samples are the disc's 16 bits): the port's own, set
   against the game's effects at their full volume (OS_CDVOL=<k>, 1 = as here) */
static int g_rally_sb16, g_rally_master;
static void update_sb16_voice(voice *vo)
{
    if (!g_rally_sb16) return;
    int volume = (int)lroundf(vo->gain * 32767.f);
    int pan = (int)lroundf(vo->pan * 32768.f) + 32768;
    vo->sb16 = rally_sb16_voice(volume, g_rally_master, pan > 65535 ? 65535 : pan);
}

static float g_cd_gain = 0.5f;

/*
 * THE PORT'S MIXER (host/settings.h, mixer_apply): what a sound card's own mixer did beside the
 * game's volumes -- the disc's tracks, the effects, the FM songs, each 0 .. 2, 1 = as it comes.
 * Over the game's own volumes and fades, at once, and no part of a state.  With one of them
 * over 1 the mix is bent under the output's limit instead of cut at it: as it is up to three
 * quarters of the range, then ever less.  With none over 1 every sample is what it was.
 */
static struct { float cd, effects, fm; } g_mixer = { 1.0f, 1.0f, 1.0f };

static float held(float x, int bent)
{
    const float knee = 24576.0f, room = 32767.0f - knee, over = fabsf(x) - knee;
    if (bent && over > 0.0f) return copysignf(knee + room * over / (over + room), x);
    return x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x;
}
static float g_lp_b0 = 1.0f, g_lp_b1, g_lp_b2, g_lp_a1, g_lp_a2;      /* the filter: one stage, as it comes */

static void lowpass_set(float hz)
{
    if (hz <= 0.0f || hz >= RATE_OUT * 0.45f) { g_lp_b0 = 1.0f; g_lp_b1 = g_lp_b2 = g_lp_a1 = g_lp_a2 = 0.0f; return; }
    const float w = 2.0f * 3.14159265f * hz / (float)RATE_OUT, cs = cosf(w), al = sinf(w) / 1.41421356f;
    const float a0 = 1.0f + al;
    g_lp_b0 = (1.0f - cs) * 0.5f / a0; g_lp_b1 = (1.0f - cs) / a0; g_lp_b2 = g_lp_b0;
    g_lp_a1 = -2.0f * cs / a0; g_lp_a2 = (1.0f - al) / a0;
}

/* the mix at RATE_OUT; with `cd` the CD's song too (the test's WAV file: the device's path adds
   it at twice the rate, snd_frames) */
static float g_mix_holdl, g_mix_holdr;          /* the effects' value, held for two output frames */
static int   g_mix_phase;
static float g_mix_zl[2], g_mix_zr[2];          /* the output filter's memory, per side */
static int16_t g_out_last[2];                   /* the device's stream: the frame before, and whether */
static int   g_out_kept;                        /* the second frame of a pair is waiting */

static void mix(int16_t *out, int frames, int cd)
{
#define holdl g_mix_holdl
#define holdr g_mix_holdr
#define phase g_mix_phase
#define zl g_mix_zl
#define zr g_mix_zr
    for (int i = 0; i < frames; i++) {
        if (!(phase++ & 1)) {
            float accl = 0.0f, accr = 0.0f;
            int dma_left = 0, dma_right = 0;
            for (int v = 0; v < VOICES; v++) {
                voice *vo = &g_voice[v];
                const sample *s = vo->s;
                if (!s) continue;
                if (vo->stop_pending) {
                    vo->s = NULL;
                    vo->stop_pending = 0;
                    continue;
                }
                int end = (s->loop && s->loop_len > 0) ? s->loop_start + s->loop_len : s->len;
                if (end > s->len) end = s->len;
                if (vo->pos >= (double)end) {
                    if (vo->loops_left == 0) { vo->s = NULL; continue; }
                    if (vo->loops_left > 0) vo->loops_left--;
                    double start = (s->loop_len > 0) ? (double)s->loop_start : 0.0;
                    vo->pos = start + (vo->pos - (double)end);
                    if (vo->pos >= (double)end) vo->pos = start;
                }
                int source = (int)s->data[(int)vo->pos] - 128;
                if (g_rally_sb16) {
                    dma_left += rally_sb16_product(source * 256, vo->sb16.left);
                    dma_right += rally_sb16_product(source * 256, vo->sb16.right);
                } else {
                    float x = source * s->volume * vo->gain;
                    accl += x * (vo->pan > 0.0f ? 1.0f - vo->pan : 1.0f);
                    accr += x * (vo->pan < 0.0f ? 1.0f + vo->pan : 1.0f);
                }
                vo->pos += vo->step * 2.0;       /* step is per output frame; this runs every second one */
            }
            holdl = (g_rally_sb16 ? rally_sb16_output(dma_left) : accl) * g_sfx_gain;
            holdr = (g_rally_sb16 ? rally_sb16_output(dma_right) : accr) * g_sfx_gain;
        }
        float accl = g_lp_b0 * holdl + zl[0], accr = g_lp_b0 * holdr + zr[0];
        zl[0] = g_lp_b1 * holdl - g_lp_a1 * accl + zl[1]; zl[1] = g_lp_b2 * holdl - g_lp_a2 * accl;
        zr[0] = g_lp_b1 * holdr - g_lp_a1 * accr + zr[1]; zr[1] = g_lp_b2 * holdr - g_lp_a2 * accr;
        float ml = 0.0f, mr = 0.0f;
        music_frame(&ml, &mr);
        ml *= g_mixer.fm; mr *= g_mixer.fm;
        if (cd) cd_audio_frame(&ml, &mr, g_cd_gain * g_mixer.cd);
        const int bent = g_mixer.effects > 1.0f || g_mixer.fm > 1.0f || (cd && g_mixer.cd > 1.0f);
        out[2 * i] = (int16_t)held(accl * g_mixer.effects + ml, bent);
        out[2 * i + 1] = (int16_t)held(accr * g_mixer.effects + mr, bent);
    }
#undef holdl
#undef holdr
#undef phase
#undef zl
#undef zr
}

/* The device plays 44100 Hz.  SDL's own way of making that out of 22050 took
   an eighth of a small ARM's processor, and Screamer 2's CD songs are the disc's
   44100 (at 22050 their top octave was gone).  So each frame mixed here at 22050 goes out twice,
   half-way to the next one the second time, and the CD's song is added at the full rate.

   THE MIX FOR THE DEVICE: the next `frames` frames at 44100, whoever asks and however many at
   a time (host/sound.h) -- the host's device on its own thread, or the host once a picture for
   that picture's time.  The stream is the same either way: asked for an odd number, the second
   frame of the last pair waits for the next asking. */
static void device_frame(int16_t *out, float l, float r)
{
    cd_audio_frame(&l, &r, g_cd_gain * g_mixer.cd);
    const int bent = cd_audio_track() && (g_mixer.cd > 1.0f || g_mixer.effects > 1.0f || g_mixer.fm > 1.0f);      /* (without the disc's the mix has been) */
    out[0] = (int16_t)held(l, bent);
    out[1] = (int16_t)held(r, bent);
}

void snd_frames(int16_t *out, int frames)
{
    static int16_t half[4096 * 2];
#define last g_out_last
#define kept g_out_kept
    while (frames > 0) {
        if (kept) {
            device_frame(out, (float)last[0], (float)last[1]);
            kept = 0; out += 2; frames--;
            continue;
        }
        int pairs = frames > 1 ? frames / 2 : 1;
        if (pairs > 4096) pairs = 4096;
        mix(half, pairs, 0);
        for (int i = 0; i < pairs; i++) {
            const int l = half[2 * i], r = half[2 * i + 1];
            device_frame(out, (float)((last[0] + l) / 2), (float)((last[1] + r) / 2));
            last[0] = (int16_t)l; last[1] = (int16_t)r;
            out += 2; frames--;
            if (!frames) { kept = 1; break; }
            device_frame(out, (float)l, (float)r);
            out += 2; frames--;
        }
    }
#undef last
#undef kept
}

/*
 * THE MIXER'S STATE (engine/state.h): the voices -- each one's sample as its number in the list
 * the part loaded --, the handles' count, the loudness the game set, and what the mix and the
 * device's stream carry from one frame to the next.  The samples are the game's files, loaded
 * again by the part; the CD's song has its own list (snd_cd_state_list, cdaudio.c).
 */
void snd_state_list(os_state *io)
{
    int32_t open = g_open;
    for (int v = 0; v < VOICES; v++) {
        voice *vo = &g_voice[v];
        os_state_row(io, &vo->s, g_sample, sizeof g_sample[0], SND_MAX);
        os_state_var(io, vo->pos);
        os_state_var(io, vo->step);
        os_state_var(io, vo->loops_left);
        os_state_var(io, vo->gain);
        os_state_var(io, vo->pan);
        os_state_var(io, vo->sb16);
        os_state_var(io, vo->stop_pending);
        os_state_var(io, vo->serial);
        if (os_state_reading(io) && vo->s && (vo->s >= g_sample + g_nsample || !vo->s->data)) vo->s = NULL;
    }
    os_state_var(io, g_serial);
    os_state_var(io, g_sfx_gain);
    os_state_var(io, g_rally_master);
    os_state_var(io, g_mix_holdl);
    os_state_var(io, g_mix_holdr);
    os_state_var(io, g_mix_phase);
    os_state_var(io, g_mix_zl);
    os_state_var(io, g_mix_zr);
    os_state_var(io, g_out_last);
    os_state_var(io, g_out_kept);
    os_state_number(io, &open);                 /* the device, begun or ended as the state has it */
    if (os_state_reading(io) && !g_wav && !!open != !!g_open) {
        if (open) g_open = host_sound_begin();
        else { host_sound_end(); g_open = 0; }
    }
}

static void lock(void)   { host_sound_lock(); }
static void unlock(void) { host_sound_unlock(); }

static int sound_init(const char *sound_dir, const char *list_file, int rally_sb16)
{
    snprintf(g_dir, sizeof g_dir, "%s", sound_dir);
    g_nsample = 0;
    g_rally_sb16 = rally_sb16;
    g_rally_master = 32767;
    g_sfx_base = rally_sb16 ? 1.0f : 192.0f;
    if (getenv("OS_SFXVOL")) g_sfx_base *= (float)atof(getenv("OS_SFXVOL"));
    if (getenv("OS_MUSICVOL")) g_music_base = (float)atof(getenv("OS_MUSICVOL"));
    g_sfx_gain = g_sfx_base;
    music_volume(g_music_base);
    memset(g_voice, 0, sizeof g_voice);
    lowpass_set(getenv("OS_SFXLP") ? (float)atof(getenv("OS_SFXLP")) : (rally_sb16 ? 0.f : 3200.f));

    FILE *f = list_file ? fopen(list_file, "r") : NULL;
    if (f) {
        char line[256];
        int in = 0;
        while (fgets(line, sizeof line, f)) {
            char *p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (!in) { if (!strncmp(p, "SOUND_FX", 8)) in = 1; continue; }
            if (!strncmp(p, "END_LIST", 8)) break;
            char name[32];
            unsigned vol = 0;
            int loop = 0, ls = 0, ll = 0;
            if (sscanf(p, "s%31s x%x d%d d%d d%d", name, &vol, &loop, &ls, &ll) == 5)
                snd_add(name, (float)(vol & 0xffff) / 32767.0f, loop, ls, ll);
        }
        fclose(f);
    }

    if (getenv("OS_NOSOUND")) return g_nsample;
    if (getenv("OS_SNDWAV")) {               /* no device: the mix goes to a file, for testing */
        g_wav = fopen(getenv("OS_SNDWAV"), "wb");
        if (g_wav) {
            uint8_t hdr[44] = { 0 };
            g_wav_frames = 0;
            fwrite(hdr, 1, sizeof hdr, g_wav);
        }
        return g_nsample;
    }
    g_open = host_sound_begin();             /* (the host's device asks the engine's sound entry, which is snd_frames) */
    return g_nsample;
}

int snd_init(const char *sound_dir, const char *list_file)
{
    return sound_init(sound_dir, list_file, 0);
}

int snd_init_rally(const char *sound_dir)
{
    return sound_init(sound_dir, NULL, 1);
}

/* testing: advance the mix by `seconds` into the WAV file */
void snd_render(float seconds)
{
    if (!g_wav) return;
    static int16_t buf[8192];
    int frames = (int)(seconds * RATE_OUT + 0.5f);
    while (frames > 0) {
        int n = frames > 4096 ? 4096 : frames;
        mix(buf, n, 1);
        fwrite(buf, 4, (size_t)n, g_wav);
        g_wav_frames += n;
        frames -= n;
    }
}

void snd_close(void)
{
    if (g_wav) {
        uint32_t bytes = (uint32_t)g_wav_frames * 4, v;
        uint16_t w;
        fseek(g_wav, 0, SEEK_SET);
        fwrite("RIFF", 1, 4, g_wav); v = 36 + bytes; fwrite(&v, 4, 1, g_wav);
        fwrite("WAVEfmt ", 1, 8, g_wav); v = 16; fwrite(&v, 4, 1, g_wav);
        w = 1; fwrite(&w, 2, 1, g_wav); w = 2; fwrite(&w, 2, 1, g_wav);
        v = RATE_OUT; fwrite(&v, 4, 1, g_wav); v = RATE_OUT * 4; fwrite(&v, 4, 1, g_wav);
        w = 4; fwrite(&w, 2, 1, g_wav); w = 16; fwrite(&w, 2, 1, g_wav);
        fwrite("data", 1, 4, g_wav); fwrite(&bytes, 4, 1, g_wav);
        fclose(g_wav);
        g_wav = NULL;
    }
    if (g_open) { host_sound_end(); g_open = 0; }
    cd_audio_stop();
}

int snd_open(void) { return g_open || g_wav; }

void snd_forget(void)
{
    lock();
    memset(g_voice, 0, sizeof g_voice);
    g_nsample = 0;
    unlock();
}

int snd_cd(int track, int loop)
{
    if (getenv("OS_CDVOL")) g_cd_gain = 0.5f * (float)atof(getenv("OS_CDVOL"));
    lock();
    int ok = 0;
    if (track > 0) ok = cd_audio_play(track, loop, g_wav ? RATE_OUT : RATE_OUT * 2);
    else cd_audio_stop();
    unlock();
    return ok;
}
void snd_cd_ask(int song, int loop) { lock(); cd_audio_ask(song, loop); unlock(); }
int snd_cd_song(int song, int loop)
{
    snd_cd_ask(song, loop);
    return snd_cd(cd_audio_song(song), loop) || song <= 0;
}
int snd_cd_asked(void) { return cd_audio_asked(NULL); }
int snd_cd_changed(void) { lock(); const int c = cd_audio_changed(); unlock(); return c; }
int snd_cd_track(void) { lock(); const int t = cd_audio_track(); unlock(); return t; }
void snd_cd_volume(float v) { lock(); cd_audio_volume(v); unlock(); }
void snd_cd_pause(int on) { lock(); cd_audio_pause(on); unlock(); }
int snd_cd_paused(void) { lock(); const int p = cd_audio_paused(); unlock(); return p; }
/* the CD's part of a game's state (cdaudio.c) */
void snd_cd_state_list(os_state *io) { lock(); cd_audio_state_list(io); unlock(); }

static voice *voice_of(int handle)
{
    if (handle <= 0) return NULL;
    voice *vo = &g_voice[handle % VOICES];
    return (vo->s && vo->serial == handle) ? vo : NULL;
}

/* 0x1f708 */
int snd_play(int id)
{
    if (id < 0 || id >= g_nsample || !g_sample[id].data) return -1;
    lock();
    int slot = -1;
    for (int v = 0; v < VOICES; v++)
        if (!g_voice[v].s) { slot = v; break; }
    int handle = -1;
    if (slot >= 0) {
        voice *vo = &g_voice[slot];
        /* a handle is a serial number whose remainder is the slot */
        g_serial += VOICES;
        handle = g_serial - (g_serial % VOICES) + slot;
        vo->s = &g_sample[id];
        vo->pos = 0.0;
        vo->step = (double)RATE_SAMPLE / RATE_OUT;
        vo->loops_left = g_sample[id].loop;
        vo->gain = 1.0f;
        vo->pan = 0.0f;
        update_sb16_voice(vo);
        vo->serial = handle;
    }
    unlock();
    return handle;
}

/* 0x1f870: returns -1, the "no voice" handle, like the game's */
int snd_stop(int handle)
{
    lock();
    voice *vo = voice_of(handle);
    if (vo) {
        if (g_rally_sb16) vo->stop_pending = 1;
        else vo->s = NULL;
    }
    unlock();
    return -1;
}

int snd_playing(int handle)
{
    lock();
    int on = voice_of(handle) != NULL;
    unlock();
    return on;
}

/*
 * 0x1f7d4: pitch is 16.16, 0x10000 = the sample as recorded.  READ OUT OF THE
 * DRIVER (2026-10-11): the game stores the number in the driver's voice
 * (+0x44) and the mixers in HMIDRV.386 (its tr8m / tr8st / tr16m / tr16st
 * modules, picked by the sound card's driver) step through the sample with
 *     sample = data[index];  fraction += low word;  index += high word + carry
 * -- the nearest stored sample, nothing smoothed, as here.  The same code
 * shows the rest of the mix is as here too: 8-bit data, times the volume,
 * added into the card's buffer and held at its limits; pan = one side full,
 * the other fading in a straight line.
 */
void snd_pitch(int handle, int pitch)
{
    if (pitch < 1) pitch = 1;
    lock();
    voice *vo = voice_of(handle);
    if (vo) vo->step = (double)pitch / 65536.0 * RATE_SAMPLE / RATE_OUT;
    unlock();
}

/* the voice's own loudness, 0..1 (the game sets 0..32767 through HMI) */
void snd_volume(int handle, float gain)
{
    lock();
    voice *vo = voice_of(handle);
    if (vo) {
        vo->gain = gain < 0.0f ? 0.0f : gain > 1.0f ? 1.0f : gain;
        update_sb16_voice(vo);
    }
    unlock();
}

/* the music: MUSIC<number>.HMP from `dir`, round and round; 0 stops it */
int snd_music(const char *dir, int number)
{
    if (!g_open && !g_wav) return 0;
    lock();
    int ok = 0;
    if (number > 0) {

            ok = music_play(dir, number);
    } else {
        music_stop();
    }
    unlock();
    return ok;
}

/* 0xc6670: where the voice sits between the speakers, -1 left .. +1 right */
void snd_pan(int handle, float pan)
{
    lock();
    voice *vo = voice_of(handle);
    if (vo) {
        vo->pan = pan < -1.0f ? -1.0f : pan > 1.0f ? 1.0f : pan;
        update_sb16_voice(vo);
    }
    unlock();
}

/* load every row of a SOUND_FX list; returns the number of its first sample */
int snd_add_list(const char *list_file)
{
    int first = g_nsample;
    FILE *f = fopen(list_file, "r");
    if (!f) return first;
    char line[256];
    int in = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, "SOUND_FX", 8)) in = 1; continue; }
        if (!strncmp(p, "END_LIST", 8)) break;
        char name[32];
        unsigned vol = 0;
        int loop = 0, ls = 0, ll = 0;
        if (sscanf(p, "s%31s x%x d%d d%d d%d", name, &vol, &loop, &ls, &ll) == 5)
            snd_add(name, (float)(vol & 0xffff) / 32767.0f, loop, ls, ll);
    }
    fclose(f);
    return first;
}

/* 0x1f754: the same voice carries on with another sample */
void snd_swap(int handle, int id)
{
    if (id < 0 || id >= g_nsample || !g_sample[id].data) return;
    lock();
    voice *vo = voice_of(handle);
    if (vo && vo->s != &g_sample[id]) {
        vo->s = &g_sample[id];
        vo->pos = 0.0;
        vo->loops_left = g_sample[id].loop;
    }
    unlock();
}

/* 0x1f79c: start it, unless this handle is already playing it */
int snd_play_once(int id, int handle)
{
    lock();
    voice *vo = voice_of(handle);
    int same = vo && id >= 0 && id < g_nsample && vo->s == &g_sample[id];
    unlock();
    return same ? handle : snd_play(id);
}

/* the port's mixer: the three in percent (g_mixer) */
void snd_mixer(int cd, int effects, int fm)
{
    lock();
    g_mixer.cd = (float)cd / 100.0f; g_mixer.effects = (float)effects / 100.0f; g_mixer.fm = (float)fm / 100.0f;
    unlock();
}

/* the game's master volumes (0x1f93c): 1 = where the game starts them, 0x6000 of 0x7fff */
void snd_masters(float effects, float music)
{
    lock();
    if (g_rally_sb16) {
        g_rally_master = (int)lroundf(effects * 32767.f);
        for (int i = 0; i < VOICES; i++)
            if (g_voice[i].s) update_sb16_voice(&g_voice[i]);
    } else {
        g_sfx_gain = g_sfx_base * effects;
    }
    music_volume(g_music_base);
    music_master(music);
    unlock();
}
