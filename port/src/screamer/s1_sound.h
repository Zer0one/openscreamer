/* s1_sound.h - Screamer's sounds: see s1_sound.c */
#ifndef OPENSCREAMER_S1_SOUND_H
#define OPENSCREAMER_S1_SOUND_H

extern int g_snd_engine, g_snd_skid, g_snd_wall;
extern float g_ear[2], g_ear_yaw;

void s1_comment(int ev, int mode, float delay);
void s1_comment_rearm(int ev);
int s1_song_for(int slot);
void s1_sound_load(const char *data, int track);
void s1_sound_restart(void);
void s1_sound_step(void);
void s1_sound_world(float lx, float ly, int over);

struct os_state;
void s1_sound_state_list(struct os_state *io);   /* the race sounds' part of Screamer's state (engine/state.h) */

#endif
