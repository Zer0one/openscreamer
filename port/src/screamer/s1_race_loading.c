/*
 * s1_race_loading.c - the loading screen before a race.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/keys.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
#include "common/art.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_race_loading.h"
#include "engine/state.h"

/*
 * THE LOADING SCREEN (0x2a264, the one routine every race is started through:
 * a game from the menu, a championship race, a record's replay).  The screen
 * is cleared, load<track><L|H>.pcx put up with its own palette, turned over
 * when the picture cheats are on (0x1075f, 0x107a1), LOADING -- MENU.TXT line
 * 47 -- written across the middle at row 0x50 in the menu's font 3, colour 0,
 * and it stays while the race is set up.  No fade either way: the race fades
 * in from it (0x21e50).  A reversed track shows the ordinary track's picture.
 *
 * Port: setting a race up takes a tenth of a second here, so the picture is
 * held for a second first (OS_LOADHOLD=<seconds>) -- the port's own, or it
 * would be a flicker.  OS_LOAD_SHOT=<file> saves it.
 *
 * By steps: s1_loading_begin draws it (0: there is nothing to show, the race
 * follows at once), then s1_loading_step for every picture until it answers
 * OS_STEP_OVER -- with 0 when the window was closed meanwhile.
 */
static struct {
    int shown;                  /* a picture was handed over: the window's events come first */
    float hold;
    uint32_t from;
} load;

int s1_loading_begin(int track, int cheat)
{
    static uint8_t pic[FB_MAXW * FB_MAXH];
    uint32_t pal[256];
    char file[64];
    const int shown = host_window_there() && host_picture(FB_W, FB_H);
    if (!fb || !g_nfont) return 0;
    snprintf(file, sizeof file, "build/dec/GRAF/LOAD%dL.PCX", track);
    if (!pcx_load(file, pic, pal)) return 0;
    memcpy(g_pal, pal, sizeof g_pal);
    pic_put(pic, 0);
    picture_turn(cheat & 0x10, cheat & 0x20);
    hud_text_centred(0x50, g_menu_text[47], 3, 0);
    if (getenv("OS_LOAD_SHOT")) { write_ppm(getenv("OS_LOAD_SHOT")); printf("saved %s\n", getenv("OS_LOAD_SHOT")); }
    if (!shown) return 0;
    picture_stands();           /* (drawn once, shown for as long as it holds) */
    load.hold = getenv("OS_LOADHOLD") ? (float)atof(getenv("OS_LOADHOLD")) : 1.0f;
    load.from = (uint32_t)host_ms();
    load.shown = 0;
    return 1;
}

/* THE LOADING PICTURE'S STATE (engine/state.h): how long it has stood */
void s1_loading_state_list(os_state *io)
{
    os_state_var(io, load);
}

os_step_next s1_loading_step(int *goes_on)
{
    if (load.shown) {
        os_event ev;
        while (host_poll(&ev)) if (ev.type == OS_EVENT_QUIT) { *goes_on = 0; return OS_STEP_OVER; }
        host_wait(5);
        if (!((float)((uint32_t)host_ms() - load.from) < load.hold * 1000.0f)) { *goes_on = 1; return OS_STEP_OVER; }
    }
    fps_draw();
    show_picture();
    load.shown = 1;
    return OS_STEP_PICTURE;
}
