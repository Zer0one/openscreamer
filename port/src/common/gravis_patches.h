/*
 * gravis_patches.h - the instruments of a Gravis UltraSound: the player's *.PAT files, found in the
 * folder for such files and put into the card's memory as the program LOADPATS puts them.
 */
#ifndef OS_GRAVIS_PATCHES_H
#define OS_GRAVIS_PATCHES_H

#include <stdint.h>

/* one sample of an instrument as the driver has it; addresses are in the card's memory, 20.9 */
typedef struct {
    uint32_t low, high, root;                           /* the notes it is for and the one it is, in thousandths of a hertz */
    uint32_t start, loop_start, loop_end, end;
    uint16_t scale_note, scale;                         /* how far apart its notes are: 1024 a semitone, and the note that stays */
    uint16_t rate;                                      /* the chip's rate over the sample's own, in 512ths */
    uint8_t  pan;
    uint8_t  step[6], level[6];                         /* the envelope: how fast to each level, and the level */
    uint8_t  tremolo_sweep, tremolo_rate, tremolo_depth;
    uint8_t  vibrato_sweep, vibrato_rate, vibrato_depth;
    uint8_t  modes;
} gravis_sample;

enum { GRAVIS_LOOP = 4, GRAVIS_BOTH_WAYS = 8, GRAVIS_BACKWARDS = 0x10, GRAVIS_SUSTAIN = 0x20 };    /* modes */

/* Look for the files and load what the songs use into the card's memory.  1: all of it is there. */
int gravis_patches_load(void);
/* the samples of a program (0..127) or of a drum (128 + its note), and how many; 0: it is not loaded */
int gravis_patch(int program, const gravis_sample **samples);
/* A sample by its place among all that are loaded, and back, for a state: the same files are loaded
   in the same order.  -1, NULL: there is none. */
int gravis_sample_number(const gravis_sample *s);
const gravis_sample *gravis_sample_at(int number);

#endif
