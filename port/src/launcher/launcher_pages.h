/* launcher_pages.h - the launcher's pages: see launcher_pages.c */
#ifndef OPENSCREAMER_LAUNCHER_PAGES_H
#define OPENSCREAMER_LAUNCHER_PAGES_H

#include "common/view.h"
#include "engine/keys.h"
#include "screamer/s1_menu.h"

void launcher_texts(void);
int  launcher_open(int *page, int sel[]);
int  launcher_is_page(int page);
const s1_menu_item *launcher_items(int page, int *n);
int  launcher_values_turn(int page);
int  launcher_line_part(int page, int row, int at);
void launcher_step(int page, int row);
void launcher_words(int page, int row);
int  launcher_event(int *page, int *row, const os_event *ev);
int  launcher_first_row(const s1_menu_item *items, int n);
int  launcher_line_y(const s1_menu_item *items, int n, int i, int y);
void launcher_camera(int page, camera *c);
void launcher_shown(int page, int row, int n);
int  launcher_mouse_row(int page, float mx, float my, int *at);
int  launcher_click(int *page, int row, int at);
int  launcher_enter(int page, int row, const s1_menu_item *it);
int  launcher_back(int *page);

#endif
