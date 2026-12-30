/*
 * music_gravis.h - the game's music driver for a Gravis UltraSound (music.c hands it the songs'
 * messages), and the card's chip behind it (gf1.h).
 */
#ifndef OS_MUSIC_GRAVIS_H
#define OS_MUSIC_GRAVIS_H

/* 1: the card's instruments are here, the player's *.PAT files (gravis_patches.h).  Looked for until they are found. */
int  gravis_ready(void);
/* the card as the driver sets it up when the game starts */
void gravis_init(void);
void gravis_message(int status, int a, int b);
/* what the driver does on its own 120 times a second: the next step of the envelopes, the vibrato */
void gravis_tick(void);
/* one output frame at 22050 Hz on a 16-bit scale */
void gravis_frame(float *left, float *right);
struct os_state;
void gravis_state_list(struct os_state *io);

#endif
