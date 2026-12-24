#ifndef OPENSCREAMER_SR_PAUSE_HOST_H
#define OPENSCREAMER_SR_PAUSE_HOST_H

#include <stdint.h>

#include "screamerrally/sr_pause.h"

/* 0x3d838, 0x3d37c and 0x3d2c0. The frontend supplies key edges, a
 * hundredths clock, the CD transport and framebuffer drawing primitives. */
typedef struct {
    rally_pause_menu menu;
    int active, player, button, channel, first_track, last_track, track, tray_open;
    uint32_t opened, last_tick, pressed_at;
    int pressed;
} rally_pause_screen;

void rally_pause_begin(rally_pause_screen *screen, int championship, uint32_t ticks);
int rally_pause_input(rally_pause_screen *s, int key, uint32_t ticks, int volumes[2]);
void rally_pause_paint(rally_pause_screen *s, const int volumes[2], uint32_t ticks);

#endif
