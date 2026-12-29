/*
 * fmchip.c - the FM chip in software: Nuked OPL3 (nuked/, by Nuke.YKT,
 * LGPL 2.1 or later), a chip-exact OPL3 that is an OPL2 until it is told
 * otherwise (register 0x105), which music.c does for the OPL3 driver.
 *
 * The chip makes 49716 samples a second.  They are taken at 44100 and two
 * are averaged for one frame of the mixer's 22050.  A register write is
 * queued two chip samples (40 microseconds) behind the one before, about the
 * time the driver's own write routine took on the card: it wrote the
 * register's number, read the status port six times, wrote the value and
 * read the port 28 times more.
 */
#include <stddef.h>
#include <stdint.h>
#include "common/fmchip.h"
#include "common/nuked/opl3.h"
#include "engine/state.h"

static opl3_chip g_chip;
static int       g_ready;

void fmchip_reset(void)
{
    OPL3_Reset(&g_chip, 44100);
    g_ready = 1;
}

void fmchip_write(int reg, int value)
{
    if (!g_ready) fmchip_reset();
    OPL3_WriteRegBuffered(&g_chip, (uint16_t)(reg & 0x1ff), (uint8_t)value);
}

void fmchip_frame(float *left, float *right)
{
    int16_t a[2], b[2];
    *left = *right = 0.0f;
    if (!g_ready) return;
    OPL3_GenerateResampled(&g_chip, a);
    OPL3_GenerateResampled(&g_chip, b);
    *left  = (float)(a[0] + b[0]) * 0.5f;
    *right = g_chip.newm ? (float)(a[1] + b[1]) * 0.5f : *left;      /* an OPL2 has the one output */
}

/*
 * THE CHIP'S STATE (engine/state.h).  The model's record names its own channels, operators and
 * two of its fields by their addresses: those go into a state as distances inside the record.
 */
void fmchip_state_list(os_state *io)
{
    size_t at[18 * 8 + 36 * 4];
    size_t n = 0;
    for (int c = 0; c < 18; c++) {
        const size_t o = offsetof(opl3_chip, channel) + (size_t)c * sizeof (opl3_channel);
        at[n++] = o + offsetof(opl3_channel, slotz[0]); at[n++] = o + offsetof(opl3_channel, slotz[1]);
        at[n++] = o + offsetof(opl3_channel, pair);     at[n++] = o + offsetof(opl3_channel, chip);
        for (int k = 0; k < 4; k++) at[n++] = o + offsetof(opl3_channel, out[k]);
    }
    for (int s = 0; s < 36; s++) {
        const size_t o = offsetof(opl3_chip, slot) + (size_t)s * sizeof (opl3_slot);
        at[n++] = o + offsetof(opl3_slot, channel); at[n++] = o + offsetof(opl3_slot, chip);
        at[n++] = o + offsetof(opl3_slot, mod);     at[n++] = o + offsetof(opl3_slot, trem);
    }
    os_state_var(io, g_ready);
    os_state_self(io, &g_chip, sizeof g_chip, at, n);
}
