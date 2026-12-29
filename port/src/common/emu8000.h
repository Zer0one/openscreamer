/*
 * emu8000.h - the EMU8000, the wavetable chip of a Sound Blaster AWE32, as its driver sees it
 * (music_awe32.c): four ports of 16 bits and a pointer that says which register they are.
 */
#ifndef OS_EMU8000_H
#define OS_EMU8000_H

#include <stddef.h>
#include <stdint.h>

/* the ports, counted from the chip's base (0x620 on the card) */
enum { EMU8000_DATA0 = 0x000, EMU8000_DATA1 = 0x400, EMU8000_DATA2 = 0x402, EMU8000_DATA3 = 0x800, EMU8000_POINTER = 0x802 };

/* The chip's sound memory as it was read out of a card: 1 MB.  1: taken (a copy is made);
   0: it is no such file. */
enum { EMU8000_ROM_BYTES = 1048576 };
int  emu8000_rom(const uint8_t *bytes, size_t size);
/* as after power-on: silent */
void emu8000_reset(void);
void emu8000_out(unsigned port, unsigned value);
unsigned emu8000_in(unsigned port);
/* one frame at the chip's 44100 Hz, not cut to 16 bits */
void emu8000_frame(int32_t *left, int32_t *right);
/* the chip as it stands, in a game's state (engine/state.h) */
struct os_state;
void emu8000_state_list(struct os_state *io);

#endif
