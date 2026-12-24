/* backdrop.h - the backdrop behind the track: see backdrop.c */
#ifndef OPENSCREAMER_BACKDROP_H
#define OPENSCREAMER_BACKDROP_H

#include <stdint.h>

typedef struct { int w, h; uint8_t *pix; int highcolor; } sky;   /* palette numbers, w*h (the track's palette: see sky_load) */

extern int g_ground_colour;

int sky_load(sky *s, const char *path);
void sky_ready(const sky *s);
void sky_paint(const float yaw, const float pitch, const float roll, const sky *s, float focal_x, float focal_y);

#endif
