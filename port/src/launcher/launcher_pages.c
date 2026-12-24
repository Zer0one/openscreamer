/*
 * launcher_pages.c - the launcher's pages: the choice of the game, its options, and the controls
 * (launcher_controls.c).  The port's own.  They are shown by Screamer's menu (screamer/s1_menu.c)
 * as more pages of its own, in its room of letters and with its keys: the menu asks here what they say, where they
 * stand and what a choice on them does.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/glide/gpu_backend.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_scene.h"
#include "launcher/launcher_controls.h"
#include "launcher/launcher_pages.h"
#include "launcher/launcher_profile.h"
#include "launcher/launcher_settings.h"

/* the pages' lines, among the menu's texts */
void launcher_texts(void)
{
    for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)snprintf(g_menu_text[os_launch_profiles[i].label],sizeof g_menu_text[0],"%s",os_launch_profiles[i].title);
    snprintf(g_menu_text[70],sizeof g_menu_text[70],"BACKEND: %s",os_backend()==OS_BACKEND_OPENGL?"OPENGL":"METAL");
    strcpy(g_menu_text[79],"OPTIONS");
    strcpy(g_menu_text[83],"CONTROLS");
    launcher_settings_load();launcher_options_text();
}

/* 1: the menu opens on the launcher -- more than one game found and none chosen yet -- with
   its page in *page and the lines lit in sel[] */
int launcher_open(int *page, int sel[])
{
    if (!(os_both_games() && !getenv("OS_GAME_CHOSEN"))) return 0;
    *page=getenv("OS_BACKEND_FOCUS")?PAGE_LAUNCH_OPTIONS:PAGE_GAME;sel[PAGE_GAME]=launcher_selection(g_cfg.game);sel[PAGE_LAUNCH_OPTIONS]=getenv("OS_BACKEND_FOCUS")?LAUNCH_ROW_BACKEND:0;
    unsetenv("OS_BACKEND_FOCUS");
    return 1;
}

int launcher_is_page(int page)
{
    return page == PAGE_GAME || page == PAGE_LAUNCH_OPTIONS || page == PAGE_LAUNCH_CONTROLS;
}

/* a page's lines, and how many */
const s1_menu_item *launcher_items(int page, int *n)
{
    if (page == PAGE_GAME) { *n = launcher_entries(); return g_page_game; }
    if (page == PAGE_LAUNCH_CONTROLS) { *n = LAUNCH_CONTROLS_LINES; return g_page_launch_controls; }
    *n = LAUNCH_OPTIONS_LINES;
    return g_page_launch_options;
}

/* the options' values change where they stand: only their letters turn, the page is not built again */
int launcher_values_turn(int page)
{
    return page == PAGE_LAUNCH_OPTIONS || page == PAGE_LAUNCH_CONTROLS;
}

/* the parts of a line whose letters turn by themselves when what they say changes: 0 the words at
   the left, 1 the value (or the key), 2 the controller's */
int launcher_line_part(int page, int row, int at)
{
    (void)row;
    if (page == PAGE_LAUNCH_CONTROLS) return at < LAUNCH_KEY_AT ? 0 : at < LAUNCH_PAD_AT ? 1 : 2;
    return page == PAGE_LAUNCH_OPTIONS && at >= LAUNCH_VALUE_AT;
}

/* once a picture, before the page is drawn: which part of the line is lit */
void launcher_step(int page, int row)
{
    if (page == PAGE_LAUNCH_CONTROLS) launcher_controls_step();
    g_ms_part = page == PAGE_LAUNCH_CONTROLS ? launcher_controls_column(row) : 0;
}

/* and over it, the words at the foot of the picture */
void launcher_words(int page, int row)
{
    if (page == PAGE_LAUNCH_CONTROLS) hud_text_centred(0xbe, launcher_controls_hint(row), 0, 2);
}

/* a page that takes its keys itself; 1: this one was its own */
int launcher_event(int *page, int *row, const os_event *ev)
{
    if (*page != PAGE_LAUNCH_CONTROLS) return 0;
    const int what = launcher_controls_event(ev, row);
    if (what == 2) *page = PAGE_GAME;
    return what != 0;
}

/* the room's row the first line of the games' page is on; -1 for any other page */
int launcher_first_row(const s1_menu_item *items, int n)
{
    return items == g_page_game ? (n==6?3:4) : -1;
}

/* how high line i of a page is, y where the menu would have it: the launcher's pages have their
   own places when there are more lines than the game's pages have (six at most, rows 2..12).
   The options' seven: the first where a page of five has its first (row 3, clear of the title),
   the last where the menu would put a seventh (row 13), the lines one cube's width apart --
   the letters keep their size */
int launcher_line_y(const s1_menu_item *items, int n, int i, int y)
{
    if (items==g_page_launch_controls) return 1330 - i*0x2a8;
    if (items==g_page_launch_options && n>6) return 3*-0x180+0x820 - i*0x280;
    return items==g_page_game && n>6 ? 600-i*520 : y;
}

void launcher_camera(int page, camera *c)
{
    /* Centre the launcher below the original logos without shrinking its rows. */
    if(page==PAGE_GAME)c->z=0.0f;
    if(page==PAGE_LAUNCH_OPTIONS){c->y=LAUNCH_OPTIONS_DEPTH;c->z=0.0f;}
    if(page==PAGE_LAUNCH_CONTROLS){c->y=LAUNCH_CONTROLS_DEPTH;c->z=0.0f;}
}

/* OS_MENU_TRACE: said once, when the games' page has been shown */
void launcher_shown(int page, int row, int n)
{
    static int traced;
    if (page == PAGE_GAME && !traced && getenv("OS_MENU_TRACE")) {
        fprintf(stderr, "launcher displayed: selected=%d rows=%d\n", row, n);
        traced = 1;
    }
}

/* a click at mx, my: the line under it, -1 for none, and which of its letters is the nearest */
int launcher_mouse_row(int page, float mx, float my, int *at)
{
    float best=32.0f,across=1e9f;int row=-1;
    *at=0;
    for(int k=0;k<S1_MS_LETTERS;k++)if(g_ml[k].used) {
        const s1_ms_letter *letter=&g_ml[k];
        float depth=(page==PAGE_LAUNCH_OPTIONS?LAUNCH_OPTIONS_DEPTH:page==PAGE_LAUNCH_CONTROLS?LAUNCH_CONTROLS_DEPTH:4100.0f)-letter->pos[2];
        if(depth<=0)continue;
        float y=(0.5f-letter->pos[1]*GAME_FOCAL/(200.0f*depth))*(float)HOST_SCREEN_H;
        float distance=fabsf(my-y);
        if(distance<best){best=distance;row=g_ml[k].line;}
    }
    for(int k=0,n=0,line=-1;k<S1_MS_LETTERS && row>=0;k++)if(g_ml[k].used) {
        n=g_ml[k].line==line?n+1:0;line=g_ml[k].line;
        float depth=(page==PAGE_LAUNCH_CONTROLS?LAUNCH_CONTROLS_DEPTH:LAUNCH_OPTIONS_DEPTH)-g_ml[k].pos[2];
        float distance=fabsf(mx-(0.5f-g_ml[k].pos[0]*GAME_FOCAL/(320.0f*depth))*(float)HOST_SCREEN_W);
        if(line==row && distance<across){across=distance;*at=n;}
    }
    return row;
}

/* a click on letter `at` of a line, on a page that takes it itself */
int launcher_click(int *page, int row, int at)
{
    if (*page != PAGE_LAUNCH_CONTROLS) return 0;
    if (launcher_controls_click(row, at) == 2) *page = PAGE_GAME;
    return 1;
}

/* ENTER on line `row` (the item `it`); returns the page that is shown next */
int launcher_enter(int page, int row, const s1_menu_item *it)
{
    if(page==PAGE_LAUNCH_CONTROLS)return page;          /* (launcher_event and the click take them all) */
    if(page==PAGE_LAUNCH_OPTIONS) {
        if(row==LAUNCH_OPTIONS_LINES-1)return PAGE_GAME;
        if(row==0)g_launch.res=!g_launch.res;
        if(row==1)g_launch.colors=!g_launch.colors;
        if(row==2 && os_3dfx_available())g_launch.renderer=!g_launch.renderer;
        if(row==3)g_launch.mirror=!g_launch.mirror;
        if(row==4)g_launch.updown=!g_launch.updown;
        if(row==LAUNCH_ROW_BACKEND) {
            int next=g_launch.backend==OS_BACKEND_OPENGL?OS_BACKEND_METAL:OS_BACKEND_OPENGL;
            if(!os_gpu_backend_available(next))return page;
            g_launch.backend=next;
        }
        launcher_settings_save();launcher_options_text();
        return page;
    }
    if(it->line==79)return PAGE_LAUNCH_OPTIONS;
    if(it->line==83){launcher_controls_open();return PAGE_LAUNCH_CONTROLS;}
    /* the port's: the game chosen, kept, and begun */
    const os_launch_profile*profile=NULL;
    for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)if(os_launch_profiles[i].label==it->line){profile=os_launch_profiles+i;break;}
    if(!profile)return page;
    g_cfg.game = profile->saved_id;
    cfg_save();
    setenv("OS_GAME_CHOSEN", "1", 1);
    unsetenv("OS_INTRO_DONE");
    launcher_settings_save();
    setenv("OS_RES",g_launch.res?"high":"low",1);
    launcher_picture_options();
    os_select_renderer(profile->game==OS_GAME_SCREAMER?0:g_launch.renderer,
                       profile->game==OS_GAME_SCREAMER?0:g_launch.colors);
    if(g_launch.backend!=os_backend())host_window_close();
    os_select_backend(g_launch.backend);
    os_select_backend(os_backend()); /* launcher selection survives each game's defaults */
    if (!os_select_game(profile->game)) os_fail(NULL);
    res_started();
    os_go(1, NULL, NULL);
    return page;
}

/* ESC: 1 with the page before in *page; 0 when it leaves the launcher, and the program */
int launcher_back(int *page)
{
    if (*page == PAGE_LAUNCH_OPTIONS || *page == PAGE_LAUNCH_CONTROLS) { *page = PAGE_GAME; return 1; }
    return 0;
}
