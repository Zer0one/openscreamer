/*
 * s1_race_loading.c - the loading screen before a race.
 */

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "host/sdl/window.h"
#include "common/art.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_race_loading.h"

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
 * would be a flicker.  OS_LOAD_SHOT=<file> saves it.  Returns 0 when the
 * window was closed meanwhile.
 */
int loading_show(int track)
{
    static uint8_t pic[FB_MAXW * FB_MAXH];
    uint32_t pal[256];
    char file[64];
    SDL_Renderer *ren = os_slot(1);
    SDL_Texture *tex = ren ? sys_texture(FB_W, FB_H) : NULL;
    if (!fb || !g_nfont) return 1;
    snprintf(file, sizeof file, "build/dec/GRAF/LOAD%dL.PCX", track);
    if (!pcx_load(file, pic, pal)) return 1;
    memcpy(g_pal, pal, sizeof g_pal);
    pic_put(pic, 0);
    int cheat = getenv("OS_CHEAT") ? atoi(getenv("OS_CHEAT")) : 0;
    if (cheat & 0x10)
        for (int y = 0; y < FB_H; y++)
            for (int x = 0; x < FB_W / 2; x++) {
                os_pixel t = fb[y * FB_W + x];
                fb[y * FB_W + x] = fb[y * FB_W + FB_W - 1 - x]; fb[y * FB_W + FB_W - 1 - x] = t;
            }
    if (cheat & 0x20)
        for (int y = 0; y < FB_H / 2; y++)
            for (int x = 0; x < FB_W; x++) {
                os_pixel t = fb[y * FB_W + x];
                fb[y * FB_W + x] = fb[(FB_H - 1 - y) * FB_W + x]; fb[(FB_H - 1 - y) * FB_W + x] = t;
            }
    hud_text_centred(0x50, g_menu_text[47], 3, 0);
    if (getenv("OS_LOAD_SHOT")) { write_ppm(getenv("OS_LOAD_SHOT")); printf("saved %s\n", getenv("OS_LOAD_SHOT")); }
    if (!ren || !tex) return 1;
    float hold = getenv("OS_LOADHOLD") ? (float)atof(getenv("OS_LOADHOLD")) : 1.0f;
    Uint32 t0 = SDL_GetTicks();
    do {
        fps_draw();
        show_picture(tex);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) if (ev.type == SDL_QUIT) return 0;
        SDL_Delay(5);
    } while ((float)(SDL_GetTicks() - t0) < hold * 1000.0f);
    return 1;
}
