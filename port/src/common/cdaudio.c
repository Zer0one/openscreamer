/*
 * THE CD'S SONGS.  Screamer 2 plays its music from the disc's audio tracks (the CD driver's
 * "play track n", 0x4d5b4; the menu song 2, a race the song MISC.DTR's CD_TRACKS has for its
 * track, both round and round).
 *
 * A game read from an image of its disc (host/source.h) plays the image's own tracks, as they
 * are on the disc.  Else the port has no disc, and track n is a file
 *
 *     track_NN.ogg / track_NN.mp3 / track_NN.wav     (NN = 02 .. 99, two digits)
 *
 * looked for in the game's directory's "music" folder, then in the game's directory, then in
 * the port's home's "music" folder (the first found, in that order of folders, then of kinds).
 * The home's folder is a game's own: "music" is Screamer 2's, "openscreamer.rally.music"
 * Screamer Rally's, "openscreamer.screamer.music" Screamer's (whose disc has tracks 2 to 8 and
 * plays them where its SETUP has no music card: screamer/s1_sound.c).
 * The player makes them from the disc's own image once (they are the game's: never published).
 *
 * ANOTHER DISC may lie in the drive for the music alone (host/music_disc.h), the player's own: then
 * its tracks are played and no others.  The games ask for their songs by the number of the track on
 * their own disc, 2 and on (track 1 is the game itself); cd_audio_song says which track of the disc
 * in the drive that is: the first of the songs its first track of sound, and past its last one from
 * the first again.
 *
 * The song is read as it plays, in the mixer's thread (sound.c, under its lock): decoded a few
 * thousand frames at a time, each output frame the average of the song's frames it spans (the
 * mixer runs at 22050 a second, a CD at 44100), mono doubled to both sides.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include "host/port.h"
#include "host/source.h"
#include "host/music_disc.h"
#include "engine/state.h"
#include "common/sound.h"

#define STB_VORBIS_HEADER_ONLY
#include "common/third_party/stb_vorbis.c"
#include "common/third_party/dr_mp3.h"
#include "common/third_party/dr_wav.h"

enum { CD_NONE, CD_OGG, CD_MP3, CD_WAV, CD_DISC };
static struct {
    int kind, loop, track;
    int channels, rate;
    float frac, step;               /* how far into the next frame; song frames an output frame */
    float gain;
    int paused;                     /* (the race's CD player: PLAY again goes on from here) */
    int out_rate;                   /* the frames a second it is played into */
    int64_t played;                 /* song frames taken since the song's start: where a state finds it again */
    uint32_t from;                  /* the disc it is played from (os_drive_id) */
} g_cd;
/* the song's file, open, and its decoder; or the disc's image, open for the music alone (the
   game's own way into it is host/port.c's: the two never share one) */
static struct { stb_vorbis *ogg; drmp3 mp3; drwav wav; os_source *disc;
                unsigned char *bytes; } g_cd_file;      /* (a file of a zipped folder, whole) */
/* The song decoded round the place played, as two sides.  What was played in the last second
   and a half is kept, so that a state from a moment ago (running ahead, rewind) finds its place
   without the file: going back in an MP3 file is decoding it from its start. */
enum { CD_BLOCK = 4096, CD_BLOCKS = 16, CD_BACK = 12 * CD_BLOCK };
static struct {
    int16_t buf[CD_BLOCKS * CD_BLOCK * 2];
    int have, at;                   /* frames in buf, the next one */
    int64_t from;                   /* which of the song's frames buf begins with */
} g_cd_ahead;
/* what the game itself asked for last -- its own number for the song, 0 none -- whatever is played for it; and
   the disc it did so with, as far as it knows (cd_audio_changed) */
static struct { int song, loop; uint32_t disc; } g_cd_asked;
static float g_cd_volume = 1.0f;    /* the CD's own volume (0x4d7c0: 0..255 of each side, here 0..1) */

static int cd_open_file(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return 0;
    long size = 0;
    const int zipped = os_data_zipped(path, &g_cd_file.bytes, &size);
    const unsigned char *b = g_cd_file.bytes;
    if (!strcmp(dot, ".ogg")) {
        int err = 0;
        g_cd_file.ogg = zipped ? stb_vorbis_open_memory(b, (int)size, &err, NULL) : stb_vorbis_open_filename(path, &err, NULL);
        if (!g_cd_file.ogg) { cd_audio_stop(); return 0; }
        const stb_vorbis_info in = stb_vorbis_get_info(g_cd_file.ogg);
        g_cd.kind = CD_OGG; g_cd.channels = in.channels; g_cd.rate = (int)in.sample_rate;
    } else if (!strcmp(dot, ".mp3")) {
        if (!(zipped ? drmp3_init_memory(&g_cd_file.mp3, b, (size_t)size, NULL) : drmp3_init_file(&g_cd_file.mp3, path, NULL))) { cd_audio_stop(); return 0; }
        g_cd.kind = CD_MP3; g_cd.channels = (int)g_cd_file.mp3.channels; g_cd.rate = (int)g_cd_file.mp3.sampleRate;
    } else if (!strcmp(dot, ".wav")) {
        if (!(zipped ? drwav_init_memory(&g_cd_file.wav, b, (size_t)size, NULL) : drwav_init_file(&g_cd_file.wav, path, NULL))) { cd_audio_stop(); return 0; }
        g_cd.kind = CD_WAV; g_cd.channels = (int)g_cd_file.wav.channels; g_cd.rate = (int)g_cd_file.wav.sampleRate;
    } else { cd_audio_stop(); return 0; }
    if (g_cd.channels < 1 || g_cd.channels > 8 || g_cd.rate < 1000) { cd_audio_stop(); return 0; }
    return 1;
}

void cd_audio_stop(void)
{
    if (g_cd.kind == CD_OGG && g_cd_file.ogg) stb_vorbis_close(g_cd_file.ogg);
    if (g_cd.kind == CD_MP3) drmp3_uninit(&g_cd_file.mp3);
    if (g_cd.kind == CD_WAV) drwav_uninit(&g_cd_file.wav);
    if (g_cd_file.disc) os_source_close(g_cd_file.disc);
    (free)(g_cd_file.bytes);            /* (host/port.c's, not a part's of the game) */
    memset(&g_cd, 0, sizeof g_cd);
    memset(&g_cd_file, 0, sizeof g_cd_file);
    g_cd_ahead.have = g_cd_ahead.at = 0; g_cd_ahead.from = 0;
}

static void cd_directories(char dirs[3][512])
{
    snprintf(dirs[0], 512, "%s/music", os_data_dir());
    snprintf(dirs[1], 512, "%s", os_data_dir());
    snprintf(dirs[2], 512, "%s/%s", os_home_dir(), os_game() == OS_GAME_RALLY ? "openscreamer.rally.music"
                                                 : os_game() == OS_GAME_SCREAMER ? "openscreamer.screamer.music" : "music");
}

/* the file of track n, or 0 */
static int cd_find_track(int track, char *out, size_t n, int *read_error)
{
    static const char *const kinds[] = { "ogg", "mp3", "wav" };
    char dirs[3][512];
    if (os_drive_disc() != OS_DRIVE_OWN) return 0;      /* (the files are the game's own disc: another one lies in the drive, or none) */
    cd_directories(dirs);
    for (int d = 0; d < 3; d++)
        for (int k = 0; k < 3; k++) {
            snprintf(out, n, "%s/track_%02d.%s", dirs[d], track, kinds[k]);
            FILE *f = fopen(os_path(out), "rb");
            if (f) { char real[600]; fclose(f); snprintf(real, sizeof real, "%s", os_path(out)); snprintf(out, n, "%s", real); return 1; }
            if (os_data_zipped(out, NULL, NULL)) return 1;
            if (read_error && errno!=ENOENT && errno!=ENOTDIR) *read_error=1;
        }
    return 0;
}

/* the disc's image, when the game is read from one that has music; and whether it has track n */
static const char *cd_disc(int track)
{
    int first = 0, last = 0;
    const char *image = os_music_disc(&first, &last);
    return image && (!track || (track >= first && track <= last)) ? image : NULL;
}

int cd_audio_find(int track, char *out, size_t n)
{
    if (cd_disc(0)) {                           /* (a disc's music is its own tracks, and no file's) */
        if (!cd_disc(track)) return 0;
        snprintf(out, n, "track %d of the disc", track);
        return 1;
    }
    return cd_find_track(track,out,n,NULL);
}

/* The disc's tracks of sound that are here, the first and the last: the image's own, or the
   files found for tracks 2 to 20 (the most a game of the three looks at).  0: none. */
int cd_audio_tracks(int *first, int *last)
{
    int from = 0, to = 0;
    if (cd_disc(0)) os_music_disc(&from, &to);
    else {
        char path[600];
        for (int track = 2; track <= 20; track++)
            if (cd_find_track(track, path, sizeof path, NULL)) { if (!from) from = track; to = track; }
    }
    if (first) *first = from;
    if (last) *last = to > 20 ? 20 : to;
    return from > 0;
}

/* Which track of the disc in the drive the game's song `asked` is, by the number the track has on
   the game's own disc; 0: there is none to play.  The game's own disc has it where it says. */
int cd_audio_song(int asked)
{
    int first = 0, last = 0;
    if (asked < 2 || !cd_audio_tracks(&first, &last)) return 0;
    if (os_drive_disc() == OS_DRIVE_OWN && asked >= first && asked <= last) return asked;
    return first + (asked - 2) % (last - first + 1);
}

static rally_cd_toc cd_rally_scan(void)
{
    rally_cd_toc toc={.status=RALLY_CD_ABSENT};
    char path[600];
    int not_ready=0;
    if (cd_disc(0)) {                           /* the disc itself: its own first and last track of sound */
        int first = 0, last = 0;
        os_music_disc(&first, &last);
        return (rally_cd_toc){.enabled=1,.first=first,.last=last>20?20:last,.status=RALLY_CD_READY};
    }
    /* (no disc, or one without a track of sound: a drive with its tray open, for Rally) */
    if (os_drive_disc() != OS_DRIVE_OWN) return (rally_cd_toc){.enabled=1,.first=1,.last=1,.status=RALLY_CD_DATA_ONLY};
    /* 0x40824 caps the last track at twenty and skips leading data tracks. */
    for (int track=2;track<=20;track++) {
        int error=0;
        if (cd_find_track(track,path,sizeof path,&error)) {
            if (!toc.first) toc.first=track;
            toc.last=track;
        } else if (error) not_ready=1;
    }
    if (not_ready) {
        toc.enabled=1;
        toc.status=RALLY_CD_NOT_READY;
    } else if (toc.first) {
        toc.enabled=1;
        toc.status=RALLY_CD_READY;
    } else {                                    /* a drive all the same: a disc of the player's can go in */
        toc=(rally_cd_toc){.enabled=1,.first=1,.last=1,.status=RALLY_CD_DATA_ONLY};
    }
    return toc;
}

rally_cd_toc cd_audio_rally_toc(rally_cd_toc previous)
{
    rally_cd_toc toc;
    /* STARTL 0x4025a retries status 2 up to three times. Exhaustion keeps
     * the previous track range and clears the tray flag. */
    for (int attempt=0;attempt<3;attempt++) {
        toc=cd_rally_scan();
        if (toc.status!=RALLY_CD_NOT_READY) return toc;
    }
    toc.first=previous.first;
    toc.last=previous.last;
    return toc;
}

/* track n from its start, round and round if `loop`; 0 if there is no file for it */
int cd_audio_play(int track, int loop, int out_rate)
{
    char path[600];
    cd_audio_stop();
    if (!cd_audio_find(track, path, sizeof path)) {
        if (getenv("OS_MUSICLOG")) printf("cd: no %s track %d\n", cd_disc(0) ? "such track on the disc:" : "file for", track);
        return 0;
    }
    if (cd_disc(track)) {
        char why[300] = "";
        g_cd_file.disc = os_source_open_music(cd_disc(track), why, sizeof why);
        if (g_cd_file.disc && os_music_version() && !os_source_version_take(g_cd_file.disc, os_music_version())) {      /* (an archive: the version in hand) */
            os_source_close(g_cd_file.disc);
            g_cd_file.disc = NULL;
        }
        if (!g_cd_file.disc || !os_source_track_frames(g_cd_file.disc, track)) {
            fprintf(stderr, "cd: track %d of the disc cannot be read (%s)\n", track, why);
            cd_audio_stop();
            return 0;
        }
        g_cd.kind = CD_DISC; g_cd.channels = 2; g_cd.rate = 44100;
    } else if (!cd_open_file(path)) { fprintf(stderr, "cd: %s cannot be read\n", path); return 0; }
    g_cd.loop = loop; g_cd.track = track; g_cd.out_rate = out_rate; g_cd.from = os_drive_id();
    g_cd.step = (float)g_cd.rate / (float)out_rate;
    if (getenv("OS_MUSICLOG")) printf("cd: track %d from %s (%d a second, %d side(s))%s\n", track, path, g_cd.rate, g_cd.channels, loop ? ", round and round" : "");
    return 1;
}

int cd_audio_track(void) { return g_cd.kind ? g_cd.track : 0; }

void cd_audio_ask(int song, int loop) { g_cd_asked.song = song; g_cd_asked.loop = loop; }
int  cd_audio_asked(int *loop) { if (loop) *loop = g_cd_asked.loop; return g_cd_asked.song; }

/* The disc in the drive is not the one the game knows: 1, once.  What played from another disc stops. */
int cd_audio_changed(void)
{
    const uint32_t now = os_drive_id();
    if (g_cd_asked.disc == now) return 0;
    g_cd_asked.disc = now;
    if (g_cd.kind && g_cd.from != now) cd_audio_stop();
    return 1;
}
void cd_audio_pause(int on) { g_cd.paused = on != 0; }
int cd_audio_paused(void) { return g_cd.kind && g_cd.paused; }
void cd_audio_volume(float v) { g_cd_volume = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

/* a block more of the song after what buf has; 0 at its end (when not looping) */
static int cd_decode(void)
{
    static int16_t raw[CD_BLOCK * 8];
    const int want = CD_BLOCK, ch = g_cd.channels;
    if (g_cd_ahead.have > (CD_BLOCKS - 1) * CD_BLOCK) {             /* no room for it: the oldest go */
        const int drop = g_cd_ahead.have - (CD_BLOCKS - 1) * CD_BLOCK;
        memmove(g_cd_ahead.buf, g_cd_ahead.buf + 2 * drop, (size_t)(g_cd_ahead.have - drop) * 2 * sizeof g_cd_ahead.buf[0]);
        g_cd_ahead.have -= drop; g_cd_ahead.at -= drop; g_cd_ahead.from += drop;
    }
    for (int tries = 0; tries < 2; tries++) {
        int16_t *const to = g_cd_ahead.buf + 2 * g_cd_ahead.have;
        long got = 0;
        if (g_cd.kind == CD_DISC) {
            /* (the disc's samples as they are, from the frame after the last one decoded) */
            got = os_source_track_read(g_cd_file.disc, g_cd.track, (long)(g_cd_ahead.from + g_cd_ahead.have), to, want);
        } else if (g_cd.kind == CD_OGG) {
            /* (stb_vorbis gives the sides it is asked for: one, or two) */
            got = stb_vorbis_get_samples_short_interleaved(g_cd_file.ogg, ch >= 2 ? 2 : 1, raw, want * (ch >= 2 ? 2 : 1));
            if (got > 0) {
                for (long i = 0; i < got; i++) {
                    to[2 * i] = raw[ch >= 2 ? 2 * i : i];
                    to[2 * i + 1] = raw[ch >= 2 ? 2 * i + 1 : i];
                }
            }
        } else {
            const long cap = (long)(sizeof raw / sizeof raw[0]) / ch, n = want < cap ? want : cap;
            got = g_cd.kind == CD_MP3 ? (long)drmp3_read_pcm_frames_s16(&g_cd_file.mp3, (drmp3_uint64)n, raw)
                                      : (long)drwav_read_pcm_frames_s16(&g_cd_file.wav, (drwav_uint64)n, raw);
            for (long i = 0; i < got; i++) {
                to[2 * i] = raw[i * ch];
                to[2 * i + 1] = raw[i * ch + (ch >= 2 ? 1 : 0)];
            }
        }
        if (got > 0) { g_cd_ahead.have += (int)got; return 1; }
        if (!g_cd.loop) return 0;
        /* the end: from the start again (0x4d630 plays it again as the drive stops) */
        if (g_cd.kind == CD_OGG) stb_vorbis_seek_start(g_cd_file.ogg);
        if (g_cd.kind == CD_MP3) drmp3_seek_to_pcm_frame(&g_cd_file.mp3, 0);
        if (g_cd.kind == CD_WAV) drwav_seek_to_pcm_frame(&g_cd_file.wav, 0);
        g_cd.played = 0;
        g_cd_ahead.have = g_cd_ahead.at = 0; g_cd_ahead.from = 0;
    }
    return 0;
}

/* one output frame, added to *left / *right at `gain` (the mixer's thread) */
void cd_audio_frame(float *left, float *right, float gain)
{
    if (!g_cd.kind || g_cd.paused) return;
    float need = g_cd.step, l = 0.0f, r = 0.0f;
    while (need > 0.0f) {
        if (g_cd_ahead.at >= g_cd_ahead.have && !cd_decode()) { cd_audio_stop(); return; }
        float part = 1.0f - g_cd.frac;
        if (part > need) part = need;
        l += (float)g_cd_ahead.buf[2 * g_cd_ahead.at] * part;
        r += (float)g_cd_ahead.buf[2 * g_cd_ahead.at + 1] * part;
        need -= part;
        g_cd.frac += part;
        if (g_cd.frac >= 0.9999f) { g_cd.frac = 0.0f; g_cd_ahead.at++; g_cd.played++; }
    }
    /* 2: the disc beside the effects as in the three originals (measured 27 December 2026, a Sound
       Blaster and the drive in DOSBox-X) */
    const float k = gain * 2.0f * g_cd_volume / g_cd.step;
    *left += l * k;
    *right += r * k;
}

/*
 * THE CD'S STATE (engine/state.h).  The song is a file being played: a state holds which track,
 * whether it goes round, how many of its frames have been played, and the volume -- and reading
 * one opens the track's file again and goes to that frame.  A track whose file is no longer
 * there is silence, as it is at any start.
 *
 * The disc in the drive is no part of it (host/music_disc.h).  A state made with another one than lies
 * there now does not go on with that one's track: the game is told of the change at its next picture
 * (cd_audio_changed), and asks for its song again -- unless the drive is playing it already, as when
 * a rewind goes back over the change picture by picture.
 */
void cd_audio_state_list(os_state *io)
{
    int32_t track = g_cd.kind ? g_cd.track : 0, loop = g_cd.loop, paused = g_cd.paused, rate = g_cd.out_rate;
    int64_t played = g_cd.played;
    float frac = g_cd.frac;
    os_state_var(io, track); os_state_var(io, loop); os_state_var(io, paused); os_state_var(io, rate);
    os_state_var(io, played); os_state_var(io, frac);
    os_state_var(io, g_cd_volume);
    os_state_var(io, g_cd_asked);
    os_drive_state_list(io);
    if (!os_state_reading(io)) return;
    if (g_cd_asked.disc != os_drive_id()) {
        if (g_cd.kind && (g_cd.from != os_drive_id() || g_cd.track != cd_audio_song(g_cd_asked.song))) cd_audio_stop();
        return;
    }
    if (track <= 0 || rate <= 0) { cd_audio_stop(); return; }
    /* (the same song open already -- rewind, running ahead: only its place is set, and a place
       within what is decoded needs nothing of the file.  Any other place: the file from a little
       before it, so that the next states of a rewind find theirs decoded) */
    const int open = g_cd.kind && g_cd.track == track && g_cd.out_rate == rate;
    if (!open && !cd_audio_play(track, loop, rate)) { cd_audio_stop(); return; }
    g_cd.loop = loop; g_cd.played = played; g_cd.frac = frac; g_cd.paused = paused;
    if (!(open && g_cd_ahead.have > 0 && played >= g_cd_ahead.from && played <= g_cd_ahead.from + g_cd_ahead.have)) {
        const int64_t from = played > CD_BACK ? played - CD_BACK : 0;
        if (g_cd.kind == CD_OGG) { if (from > 0) stb_vorbis_seek(g_cd_file.ogg, (unsigned)from); else stb_vorbis_seek_start(g_cd_file.ogg); }
        if (g_cd.kind == CD_MP3) drmp3_seek_to_pcm_frame(&g_cd_file.mp3, (drmp3_uint64)from);
        if (g_cd.kind == CD_WAV) drwav_seek_to_pcm_frame(&g_cd_file.wav, (drwav_uint64)from);
        /* (a disc is read from the place asked: there is nothing to move) */
        g_cd_ahead.have = g_cd_ahead.at = 0; g_cd_ahead.from = from;
        for (int i = 0; i < CD_BLOCKS && g_cd_ahead.from + g_cd_ahead.have < played && g_cd.kind; i++) {
            g_cd_ahead.at = g_cd_ahead.have;
            if (!cd_decode() || g_cd.played != played) break;      /* (the song is shorter than the state's place) */
        }
        if (!g_cd.kind) return;
        g_cd.played = played;
    }
    g_cd_ahead.at = played >= g_cd_ahead.from && played <= g_cd_ahead.from + g_cd_ahead.have ? (int)(played - g_cd_ahead.from) : g_cd_ahead.have;
}
