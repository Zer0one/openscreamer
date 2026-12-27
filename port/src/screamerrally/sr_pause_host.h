#ifndef OPENSCREAMER_SR_PAUSE_HOST_H
#define OPENSCREAMER_SR_PAUSE_HOST_H

#include <stdint.h>

#include "common/held_key.h"
#include "screamerrally/sr_pause.h"

/* 0x3d838, 0x3d37c and 0x3d2c0. The frontend supplies key edges, a
 * hundredths clock, the CD transport and framebuffer drawing primitives. */
typedef struct {
    sr_pause_menu menu;
    int active, player, button, channel, first_track, last_track, track, tray_open;
    uint32_t opened, last_tick, pressed_at;
    int pressed;
    held_key held;
} sr_pause_screen;

void sr_pause_begin(sr_pause_screen *screen, int championship, uint32_t ticks);
int sr_pause_input(sr_pause_screen *s, int key, uint32_t ticks, int volumes[2]);
void sr_pause_held(sr_pause_screen *s, uint32_t ticks, int volumes[2]);      /* a key held in the CD player, a picture on */
void sr_pause_paint(sr_pause_screen *s, const int volumes[2], uint32_t ticks);

#endif
