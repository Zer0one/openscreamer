/* art.h - flat pictures from the games' files: see art.c */
#ifndef OPENSCREAMER_ART_H
#define OPENSCREAMER_ART_H

#include <stdint.h>

extern int g_pkc_loads;

int pkc_load(const char *file, int32_t *out);
void pkc_draw(const int32_t *pic);
int pcx_load(const char *file, uint8_t *pix, uint32_t pal[256]);

#endif
