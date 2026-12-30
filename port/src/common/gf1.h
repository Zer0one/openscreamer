/*
 * gf1.h - the GF1, the wavetable chip of a Gravis UltraSound, as its driver sees it
 * (music_gravis.c): a voice is chosen, then its registers are written and read by number.
 */
#ifndef OS_GF1_H
#define OS_GF1_H

#include <stddef.h>
#include <stdint.h>

/* The card's memory for sounds, 1 MB of signed 8-bit samples: whoever loads them says where it is
   (gravis_patches.c).  NULL: none yet, and the voices are silent.  It is not in a state. */
enum { GF1_MEMORY = 1 << 20 };
extern const int8_t *gf1_memory;

/* with 24 voices at work, as the driver has it, the chip gives 25725 frames a second */
enum { GF1_VOICES = 24, GF1_RATE = 25725 };

/* as after the driver's reset: every voice stopped */
void gf1_reset(void);
void gf1_voice(unsigned voice);                         /* whose registers the next calls mean */
void gf1_byte(unsigned reg, unsigned value);            /* a register of 8 bits (port base + 0x105) */
void gf1_word(unsigned reg, unsigned value);            /* one of 16 (base + 0x104) */
unsigned gf1_volume(void);                              /* register 0x89: the volume as it stands, 12 bits and four of zero */
int  gf1_ramp_stopped(void);                            /* register 0x8d, bits 0 and 1 */
/* Register 0x8f: the next voice that asks for attention, which is thereby answered.  0: none.  *wave
   it has come to the end of its samples, *ramp its volume to the end of its way. */
int  gf1_attention(unsigned *voice, int *wave, int *ramp);
void gf1_frame(int32_t *left, int32_t *right);
struct os_state;
void gf1_state_list(struct os_state *io);

#endif
