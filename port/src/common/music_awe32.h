/*
 * music_awe32.h - the game's music driver for a Sound Blaster AWE32 (music.c hands it the songs'
 * messages), and the card's wavetable chip behind it (emu8000.h).
 */
#ifndef OS_MUSIC_AWE32_H
#define OS_MUSIC_AWE32_H

#include <stddef.h>
#include <stdint.h>

/* The driver's instruments and tables are the game's, in its HMIMDRV.386: a copy of them is taken.
   0: this is not the file the game came with. */
int  awe32_tables(const uint8_t *hmimdrv, size_t size);
/* 1: both are here, the chip's sound memory, awe32.raw of the folder for such files (host_system_dir), and
   the tables, HMIMDRV.386 beside the game's DATA folder.  Looked for until they are found. */
int  awe32_ready(void);
/* the card as the driver sets it up when the game starts */
void awe32_init(void);
void awe32_message(int status, int a, int b);
/* one output frame at 22050 Hz on a 16-bit scale */
void awe32_frame(float *left, float *right);
struct os_state;
void awe32_state_list(struct os_state *io);

#endif
