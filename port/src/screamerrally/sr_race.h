#ifndef OPENSCREAMER_SR_RACE_H
#define OPENSCREAMER_SR_RACE_H

#include <stdint.h>

typedef struct {
 uint8_t *pixels;
 unsigned width,height;
 uint16_t palette[256];
} rally_bkk;

int rally_bkk_load(rally_bkk *asset,const char *file);
void rally_bkk_draw(const rally_bkk *asset);
int rally_viewer(int argc,char **argv);

#endif
