/* launcher_pages.h - the launcher's two pages: see launcher_pages.c */
#ifndef OPENSCREAMER_LAUNCHER_PAGES_H
#define OPENSCREAMER_LAUNCHER_PAGES_H

#include "common/view.h"
#include "screamer/s1_menu.h"

void launcher_texts(void);
int  launcher_open(int *page, int sel[]);
int  launcher_is_page(int page);
const s1_menu_item *launcher_items(int page, int *n);
int  launcher_values_turn(int page);
int  launcher_first_row(const s1_menu_item *items, int n);
int  launcher_line_y(const s1_menu_item *items, int n, int i, int y);
void launcher_camera(int page, camera *c);
void launcher_shown(int page, int row, int n);
int  launcher_mouse_row(int page, float my);
int  launcher_enter(int page, int row, const s1_menu_item *it);
int  launcher_back(int *page);

#endif
