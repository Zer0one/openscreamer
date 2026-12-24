/* s1_menu_records.h - the pages with lists: see s1_menu_records.c */
#ifndef OPENSCREAMER_S1_MENU_RECORDS_H
#define OPENSCREAMER_S1_MENU_RECORDS_H

#include <stdint.h>

void s1_records_draw(const uint8_t *bg, int track, int sel);
void s1_name_draw(const uint8_t *bg, int pos);
void s1_champ_darken(int x0, int y0, int w, int h);
void s1_champ_draw(const uint8_t *bg, int tick);

#endif
