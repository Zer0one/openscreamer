/* s1_sound.h - Screamer's sounds: see s1_sound.c */
#ifndef OPENSCREAMER_S1_SOUND_H
#define OPENSCREAMER_S1_SOUND_H

extern int g_snd_engine, g_snd_skid, g_snd_wall;
extern float g_ear[2], g_ear_yaw;

void comment(int ev, int mode, float delay);
void comment_rearm(int ev);
int song_for(int slot);
void sound_load(const char *data, int track);
void sound_restart(void);
void sound_step(void);
void sound_world(float lx, float ly, int over);

#endif
