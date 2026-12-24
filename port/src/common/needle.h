/* needle.h - the needles of the dials: see needle.c */
#ifndef OPENSCREAMER_NEEDLE_H
#define OPENSCREAMER_NEEDLE_H

#include "engine/render_format.h"

void dash_line(int x0, int y0, int x1, int y1, os_pixel col);
void dash_needle(int px, int py, int len, float angle, int colour);

#endif
