/*
 * window.c - the window, its texture and the events every screen reads.  Showing a picture,
 * F5's frame rate, and going on to the program's next part (os_go).
 */

#include <SDL.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/port.h"
#include "host/sdl/keys.h"
#include "common/glide/gpu_backend.h"
#include "common/picture.h"
#include "common/raster.h"

player_input g_player[OS_PLAYERS];       /* what each player's controls keep from step to step */

/*
 * The backdrop, as the game draws it (0x83a68; 0x83b44 is the same thing
 * drawn leaning).  MAPn.BCK is a 512 x 256 picture and it is simply COPIED to
 * the screen, not wrapped round a cylinder:
 *
 *   across   the picture's column under the screen's left edge is
 *            ((2047 - heading) / 2) mod 512, heading in the engine's 2048
 *            units a turn -- ONE PIXEL PER TWO UNITS, so the picture goes
 *            round exactly TWICE in a full turn and never jumps;
 *   down     its top row is at  eye line + 22 - 256 + 128 * sin(pitch):
 *            the picture's bottom edge is 22 rows below the eye line;
 *   below it the screen is filled with one colour: palette index `color`
 *            of TRACK_DATA in MAPnA.DTR (0x1337d puts it in the view at +0x10).
 *
 * The game's heading is the port's yaw + a quarter turn (forward is
 * (sin a, -cos a) there, (cos yaw, sin yaw) here).
 *
 * The port's first backdrop (2026-10-07) wrapped the picture round a cylinder
 * at the lens's own scale -- 1.9 times round a turn, so it jumped wherever the
 * heading wrapped -- and drew it mirrored.
 */

/*
 * THE PORT'S SETTINGS FILE, openscreamer.cfg -- what the game keeps in
 * CHOICE.DAT beside the records: the options, here with the resolution in the
 * place of the game's unused detail line.
 *
 * HIGH THAT WILL NOT START FALLS BACK TO LOW.  Three ways: the hi-res files
 * are not there (checked before anything is loaded); something fails while
 * starting (res_fail); or the program died starting in high last time -- a
 * mark is written to the file before a start in high and taken out again when
 * the first picture is up or the program ends in an orderly way, so a mark
 * still there means it never got that far.  In each case the setting is put
 * back to low and the program started again.
 */
/*
 * THE WINDOW is made once and outlives the parts of the program (os_slot 0 /
 * 1 / 2: window, renderer, the picture's texture -- the last one made again
 * when the picture's size changes).
 */
jmp_buf *g_next_part;           /* where os_go() jumps back to: the loop in main() */


int host_memory_mb(void)
{
    const int megabytes = SDL_GetSystemRAM();
    return megabytes > 0 ? megabytes : 0;
}

/* SDL's "dummy" screen */
int host_no_screen_asked(void)
{
    const char *driver = getenv("SDL_VIDEODRIVER");
    return driver && !strcmp(driver, "dummy");
}

int host_no_screen(void)
{
    const char *driver = SDL_GetCurrentVideoDriver();
    return driver && !strcmp(driver, "dummy");
}

int host_window(void)
{
    SDL_Window *win = os_slot(0);
    if (!win) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 0; }
        /* 4:3, as 320x200 was always meant to be shown; resizable, letterboxed */
        win = SDL_CreateWindow("OpenScreamer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               HOST_SCREEN_W, HOST_SCREEN_H, SDL_WINDOW_RESIZABLE);
        int driver=-1;
        if(os_gpu_backend_available(os_backend())) {
            const char *name=os_backend()==OS_BACKEND_OPENGL?"opengl":"metal";
            driver=-2;
            for(int i=0;i<SDL_GetNumRenderDrivers();i++) {
                SDL_RendererInfo candidate;
                if(!SDL_GetRenderDriverInfo(i,&candidate)&&!strcmp(candidate.name,name)){driver=i;break;}
            }
        }
        if(driver==-2)SDL_SetError("%s display backend unavailable",os_gpu_backend_name(os_backend()));
        SDL_Renderer *r = win && driver!=-2 ? SDL_CreateRenderer(win,driver,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC) : NULL;
        if (!r) fprintf(stderr, "no %s: %s\n", win ? "renderer" : "window", SDL_GetError());
        SDL_RendererInfo info;
        if (r && SDL_GetRendererInfo(r, &info) == 0)
            printf("display: %s, vsync %s\n", info.name,
                   (info.flags & SDL_RENDERER_PRESENTVSYNC) ? "on" : "NOT given by the driver");
        if (r) SDL_RenderSetLogicalSize(r, HOST_SCREEN_W, HOST_SCREEN_H);
        os_slot_set(0, win); os_slot_set(1, r);
    }
    return win != NULL;
}

int host_window_there(void)
{
    return os_slot(1) != NULL;
}

void host_window_close(void)
{
    SDL_DestroyTexture(os_slot(2)); SDL_DestroyRenderer(os_slot(1)); SDL_DestroyWindow(os_slot(0));
    os_slot_set(2, NULL); os_slot_set(1, NULL); os_slot_set(0, NULL);
}

void host_title(const char *text)
{
    SDL_SetWindowTitle(os_slot(0), text);
}

void host_full_screen(void)
{
    SDL_Window *win = os_slot(0);
    if (!win) return;
    const Uint32 full = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_SetWindowFullscreen(win, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

int host_picture(int w, int h)
{
    SDL_Texture *tex = os_slot(2);
    int tw = 0, th = 0;
    if (tex) SDL_QueryTexture(tex, NULL, NULL, &tw, &th);
    if (tex && (tw != w || th != h)) { SDL_DestroyTexture(tex); tex = NULL; }
    if (!tex && os_slot(1)) {
        tex = SDL_CreateTexture(os_slot(1), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
#if SDL_VERSION_ATLEAST(2, 0, 12)
        if (tex && os_renderer()) {
            if (SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest))
                fprintf(stderr, "display: nearest presentation unavailable: %s\n", SDL_GetError());
            else printf("display: 3Dfx framebuffer %dx%d, presentation nearest\n", w, h);
        }
#endif
    }
    os_slot_set(2, tex);
    return tex != NULL;
}

/* through 32 bits into the texture */
void host_picture_put(const os_pixel *pixels, int width, int rows, const uint32_t *palette)
{
    static uint32_t rgb[FB_MAXW * (FB_MAXH + 40)];
    for (int i = 0; i < width * rows; i++) rgb[i] = show_pixel(pixels[i], palette);
    SDL_UpdateTexture(os_slot(2), NULL, rgb, width * (int)sizeof(uint32_t));
    host_log_picture(rgb, width, rows);
}

void host_present(void)
{
    SDL_Renderer *ren = os_slot(1);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, os_slot(2), NULL, NULL);
    SDL_RenderPresent(ren);
    host_log_shown();
    host_clock_shown();
    if (host_clock_ended()) {                    /* OS_CLOCK_END: as if the window were closed */
        SDL_Event quit;
        memset(&quit, 0, sizeof quit);
        quit.type = SDL_QUIT;
        SDL_PushEvent(&quit);
    }
}

int host_picture_place(int window[2], int picture[4])
{
#if SDL_VERSION_ATLEAST(2, 0, 18)
    SDL_Window *win = os_slot(0);
    SDL_Renderer *ren = os_slot(1);
    if (win && ren) {
        int x1, y1, lw, lh;
        SDL_GetWindowSize(win, &window[0], &window[1]);
        SDL_RenderGetLogicalSize(ren, &lw, &lh);
        SDL_RenderLogicalToWindow(ren, 0, 0, &picture[0], &picture[1]);
        SDL_RenderLogicalToWindow(ren, (float)lw, (float)lh, &x1, &y1);
        picture[2] = x1 - picture[0]; picture[3] = y1 - picture[1];
        return 1;
    }
#endif
    return 0;
}

/* run another part of the program next (a1 / a2: its arguments), from a clean
   slate; does not come back */
void os_go(int argc, const char *a1, const char *a2)
{
    glide_close();
    os_next(argc, a1, a2);
    longjmp(*g_next_part, 1);
}

int g_window_closed;

/*
 * THE FPS COUNTER (F5; the port's own, not the game's): a
 * number at the top left, counted over the last half second, in a tiny
 * 3 x 5 figure of its own so that it works on every screen whatever font is
 * loaded.  Remembered for the session through OS_FPS.
 */

static int g_fps_on = -1, g_fps_shown;

void fps_toggle(void)
{
    g_fps_on = !g_fps_on;
    if (g_fps_on) setenv("OS_FPS", "1", 1); else unsetenv("OS_FPS");
}

/* every screen's events: F5 turns the frames a second on and off wherever it is pressed, and
   no screen sees it */
static int poll_event(SDL_Event *e)
{
    for (;;) {
        if (!controls_poll(e)) return 0;
        if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_F5) { if (!e->key.repeat) fps_toggle(); continue; }
        if (e->type == SDL_KEYUP && e->key.keysym.sym == SDLK_F5) continue;
        return 1;
    }
}

int host_poll(os_event *e)
{
    SDL_Event ev;
    if (!poll_event(&ev)) return 0;
    os_event_of(&ev, e);
    return 1;
}

int host_poll_all(os_event *e)
{
    SDL_Event ev;
    if (!controls_poll(&ev)) return 0;
    os_event_of(&ev, e);
    return 1;
}

void host_idle(void)
{
    SDL_PumpEvents();
}

int host_closing(void)
{
    SDL_PumpEvents();
    return SDL_HasEvent(SDL_QUIT);
}

void host_post_key(int key)
{
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_KEYDOWN;
    ev.key.keysym.sym = sdl_key_of(key);
    SDL_PushEvent(&ev);
}

void host_post_click(int x, int y)
{
    SDL_Event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SDL_MOUSEBUTTONDOWN;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.x = x; ev.button.y = y;
    SDL_PushEvent(&ev);
}

int host_gui_held(void)
{
    return (SDL_GetModState() & KMOD_GUI) != 0;
}

int host_key_held(int place)
{
    return SDL_GetKeyboardState(NULL)[sdl_place_of(place)] != 0;
}

void host_mouse_capture(int on)
{
    SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE);
}

/* a number in the port's own 3 x 5 figures, at the top left, on line `line` */
static void tiny_number(int value, int line)
{
    static const char *digit[10] = {
        "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
        "111100111001111", "111100111101111", "111001010010010", "111101111101111", "111101111001111" };
    char text[16];
    snprintf(text, sizeof text, "%d", value > 999999 ? 999999 : value < 0 ? 0 : value);
    int k = g_s * 2, x0 = 2 * g_s, y0 = 2 * g_s + line * 7 * k;
    for (int pass = 0; pass < 2; pass++)             /* a dark edge first, then the figure */
        for (int c = 0; text[c]; c++)
            for (int r = 0; r < 5; r++)
                for (int q = 0; q < 3; q++) {
                    if (digit[text[c] - '0'][r * 3 + q] != '1') continue;
                    for (int yy = -1 + pass; yy < k + 1 - pass; yy++)
                        for (int xx = -1 + pass; xx < k + 1 - pass; xx++) {
                            int x = x0 + (c * 4 + q) * k + xx, y = y0 + r * k + yy;
                            if (x >= 0 && y >= 0 && x < FB_W && y < FB_H)
                                fb[y * FB_W + x] = pass ? pal_near(0xffff00) : pal_near(0);
                        }
                }
}

void fps_draw(void)
{
    static uint32_t since;
    static int frames;
    if (g_fps_on < 0) g_fps_on = getenv("OS_FPS") != NULL;
    uint32_t now = (uint32_t)host_ms();
    frames++;
    if (now - since >= 500) { g_fps_shown = (int)((float)frames * 1000.0f / (float)(now - since) + 0.5f); frames = 0; since = now; }
    if (g_fps_on) tiny_number(g_fps_shown, 0);
}
