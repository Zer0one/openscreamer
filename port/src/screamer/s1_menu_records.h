/* s1_menu_records.h - the pages with lists: see s1_menu_records.c */
#ifndef OPENSCREAMER_S1_MENU_RECORDS_H
#define OPENSCREAMER_S1_MENU_RECORDS_H

#include <stdint.h>

void records_draw(const uint8_t *bg, int track, int sel);
void name_draw(const uint8_t *bg, int pos);
void champ_darken(int x0, int y0, int w, int h);
void champ_draw(const uint8_t *bg, int tick);

#endif
