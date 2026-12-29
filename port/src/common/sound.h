#ifndef SCREAMER_SOUND_H
#define SCREAMER_SOUND_H

#include <stddef.h>
#include <stdint.h>

#define SND_MAX 96

/* the game's own numbers for the effects of SFXSBASE.DTR */
enum {
    SND_SKID = 0, SND_CRASH = 1, SND_OPP_ENGINE = 2, SND_ENGINE = 3, SND_WALL = 4,
    SND_HIT = 5, SND_CLICK = 6, SND_ENGINE_TUNNEL = 7, SND_DENT = 8, SND_DOOR = 9,
    SND_BULLET = 10, SND_BULLET_TUNNEL = 11      /* the car of the row S1_BULLET (screamer/s1_sound.c) */
};

/* `sound_dir` holds the .RAW samples, `list_file` is SFXSBASE.DTR.  Returns
   the number of samples loaded. */
int  snd_init(const char *sound_dir, const char *list_file);
int  snd_init_rally(const char *sound_dir);
void snd_close(void);
int  snd_add(const char *name, float volume, int loop, int loop_start, int loop_len);
int  snd_find(const char *name);

int  snd_play(int id);                 /* returns a handle, -1 = none */
int  snd_stop(int handle);             /* returns -1 */
int  snd_playing(int handle);
void snd_pitch(int handle, int pitch); /* 16.16: 0x10000 = as recorded */
void snd_swap(int handle, int id);
void snd_volume(int handle, float gain);
void snd_pan(int handle, float pan);   /* -1 left .. +1 right */
int  snd_music(const char *dir, int number);   /* MUSICn.HMP, looping; 0 = stop */
int  snd_add_list(const char *list_file);
int  snd_play_once(int id, int handle);

/* testing without a sound card: with OS_SNDWAV=<file> the mix is written to
   a WAV file, advanced by this much each call */
void snd_render(float seconds);
/* the mix as the device plays it: the next `frames` frames, 44100 Hz, two channels (host/sound.h) */
void snd_frames(int16_t *out, int frames);
void snd_masters(float effects, float music);   /* 1 = the game's starting level */
void snd_mixer(int cd, int effects, int fm);    /* the port's mixer over the game's volumes: percent, 100 = as they come */
struct os_state;
void snd_state_list(struct os_state *io);   /* the mixer's part of a game's state (engine/state.h) */
void music_state_list(struct os_state *io); /* the music player's and its driver's */
void snd_cd_state_list(struct os_state *io);   /* the CD's song: its track and how far in it is */
void cd_audio_state_list(struct os_state *io);
int  snd_open(void);                   /* the device is open (or the test's WAV file) */
void snd_forget(void);                 /* every sample let go, the device left open (the CD's song plays on) */

/* Screamer 2's CD songs as files (cdaudio.c): track_NN.ogg / .mp3 / .wav */
int  snd_cd(int track, int loop);      /* 0 = no file for it; track 0 stops */
/* the song a game asks for by itself, by the number of its track on the game's own disc; 0: silence.  The
   disc in the drive may be the player's: which track of it that is, cd_audio_song.  snd_cd is for a
   track of the disc in the drive, as the CD players choose it */
int  snd_cd_song(int song, int loop);
void snd_cd_ask(int song, int loop);   /* it is wanted, but not to be played now: the tray is open */
int  snd_cd_asked(void);               /* the last of them */
int  snd_cd_changed(void);             /* another disc lies in the drive, or none: 1, once (host/session.c tells the game) */
int  snd_cd_track(void);               /* what is playing, 0 none */
void snd_cd_volume(float v);           /* the CD's volume, 0..1 (0x4d7c0's 0..255) */
/* File-backed Rally disc. An empty music directory represents a data-only CD. */
typedef enum {
    RALLY_CD_READY, RALLY_CD_DATA_ONLY, RALLY_CD_NOT_READY, RALLY_CD_ABSENT
} rally_cd_status;
typedef struct { int enabled, first, last; rally_cd_status status; } rally_cd_toc;
rally_cd_toc cd_audio_rally_toc(rally_cd_toc previous);
int  cd_audio_find(int track, char *out, size_t n);
int  cd_audio_tracks(int *first, int *last);   /* the first and last track of sound that are here; 0: none */
int  cd_audio_song(int asked);
void cd_audio_ask(int song, int loop);
int  cd_audio_asked(int *loop);
int  cd_audio_changed(void);
int  cd_audio_play(int track, int loop, int out_rate);
void cd_audio_stop(void);
int  cd_audio_track(void);
void cd_audio_volume(float v);
void cd_audio_frame(float *left, float *right, float gain);
void cd_audio_pause(int on);
int  cd_audio_paused(void);
void snd_cd_pause(int on);             /* the song held where it is (1) or going on (0) */
int  snd_cd_paused(void);

#endif
