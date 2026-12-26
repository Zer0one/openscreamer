#ifndef OPENSCREAMER_SR_RACE_H
#define OPENSCREAMER_SR_RACE_H

#include <stdint.h>

typedef struct {
 uint8_t *pixels;
 unsigned width,height;
 uint16_t palette[256];
} sr_bkk;

int sr_bkk_load(sr_bkk *asset,const char *file);
void sr_bkk_draw(const sr_bkk *asset);
int sr_viewer(int argc,char **argv);

/* the state (engine/state.h) */
struct os_state;
void sr_race_state_list(struct os_state *io);

#endif
