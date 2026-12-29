/* s1_sound.h - Screamer's sounds: see s1_sound.c */
#ifndef OPENSCREAMER_S1_SOUND_H
#define OPENSCREAMER_S1_SOUND_H

extern int g_snd_engine, g_snd_skid, g_snd_wall;
extern float g_ear[2], g_ear_yaw;

void s1_comment(int ev, int mode, float delay);
void s1_comment_rearm(int ev);
int s1_song_for(int slot);
int s1_music_tracks(int *first, int *last);   /* the disc's tracks of sound that came with the game's files; 0: none */
int s1_music_disc(void);                     /* the music is the disc's tracks (1) or the sound card's songs (0) */
void s1_music(int number);                   /* song `number` of the table, by whichever of the two; 0: silence */
void s1_music_menu(int number);              /* ... the menu's */
void s1_music_track(int track);              /* a track of the disc in the drive, as the CD player chose it */
void s1_music_changed(void);                 /* another disc in the drive, or none (engine/engine.h, disc) */
int  s1_music_shown(int number);             /* song `number` as the CD player counts: the disc's track less one */
int  s1_music_wished(void);                  /* the song the game asked for last */
void s1_sound_load(const char *data, int track);
void s1_sound_restart(void);
void s1_sound_step(void);
void s1_sound_world(float lx, float ly, int over);

struct os_state;
void s1_sound_state_list(struct os_state *io);   /* the race sounds' part of Screamer's state (engine/state.h) */

#endif
