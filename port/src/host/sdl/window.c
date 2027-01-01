/*
 * window.c - the window, its texture and the events every screen reads, and showing a picture.
 */

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/detail.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/log.h"
#include "host/port.h"
#include "host/sdl/keys.h"
#include "engine/state.h"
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

int host_memory_mb(void)
{
    const int megabytes = SDL_GetSystemRAM();
    return megabytes > 0 ? megabytes : 0;
}

/* what the program prints: on the terminal, or wherever its two streams go (host/port.c, Windows) */
void host_message(int error, const char *format, va_list values)
{
    (vfprintf)(error ? stderr : stdout, format, values);
}

/* On the terminal; on Windows, where a program started from its icon has none, in a box too. */
void host_error(const char *text, const char *window)
{
    fputs(text, stderr);
#ifdef _WIN32
    if (!os_console() && !(getenv)("SDL_VIDEODRIVER"))       /* (SDL's own variable, not an option of the program: a test's screen) */
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenScreamer", window ? window : text, NULL);
#else
    (void)window;
#endif
}

/* DETAIL is the program's own, in launcher.cfg (common/detail.h) */
int host_detail_menu(void) { return 1; }
int host_detail_chosen(int level) { (void)level; return 0; }
int host_detail_told(void) { return detail_level(); }

/*
 * A NOTICE OVER THE PICTURE (host_notice): the text at the foot for six seconds from the first
 * picture shown after it was told, in the port's own letters of 5 x 7 -- capitals, as no game's
 * font is sure to be loaded.  It is put on the 32 bits that go to the window, never on fb.  A game
 * goes through several of its parts in that time, so the notice outlives them (os_slot 13).
 */
typedef struct { char text[200]; uint32_t since; /* 0: not shown yet */ } notice;

void host_notice(os_own_text which)
{
    (fprintf)(stderr, "%s\n", os_own_text_english(which));
    notice *n = os_slot_kept(13, sizeof *n);
    if (!n) return;
    snprintf(n->text, sizeof n->text, "%s", os_own_text_of(which));
    n->since = 0;
}

/* the letters' seven rows, five bits each, from 'A' on; the figures; and the few signs a notice has */
static const uint8_t *notice_letter(int c)
{
    static const uint8_t letter[26][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31},
        {31,16,16,30,16,16,16}, {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14}, {7,2,2,2,2,18,12},
        {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4}, {17,17,17,21,21,27,17}, {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31} };
    static const uint8_t figure[10][7] = {
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {31,2,4,2,1,17,14}, {2,6,10,18,31,2,2},
        {31,16,30,1,1,17,14}, {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12} };
    static const uint8_t dot[7] = {0,0,0,0,0,12,12}, comma[7] = {0,0,0,0,12,4,8}, colon[7] = {0,12,12,0,12,12,0},
                         open[7] = {2,4,8,8,8,4,2}, closed[7] = {8,4,2,2,2,4,8}, none[7] = {0};
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (c >= 'A' && c <= 'Z') return letter[c - 'A'];
    if (c >= '0' && c <= '9') return figure[c - '0'];
    return c == '.' ? dot : c == ',' ? comma : c == ':' ? colon : c == '(' ? open : c == ')' ? closed : none;
}

static void notice_draw(uint32_t *rgb, int width, int rows)
{
    notice *const told = os_slot(13);
    if (!told || !told->text[0]) return;
    const uint32_t now = SDL_GetTicks();
    if (!told->since) told->since = now ? now : 1;
    if (now - told->since > 6000) { told->text[0] = 0; return; }
    const int k = width / 320 > 0 ? width / 320 : 1, wide = (width / k - 16) / 6;       /* (a letter and its gap: six across) */
    /* its lines, cut between words */
    int from[6], many[6], lines = 0;
    for (int at = 0, n = (int)strlen(told->text); at < n && lines < 6; lines++) {
        int take = n - at <= wide ? n - at : wide;
        if (at + take < n) { while (take > 1 && told->text[at + take] != ' ') take--; }
        from[lines] = at; many[lines] = take;
        for (at += take; told->text[at] == ' ';) at++;
    }
    const int top = rows - (lines * 10 + 8) * k;
    for (int y = top > 0 ? top : 0; y < rows; y++)                                      /* (the picture under it a quarter as bright) */
        for (int x = 0; x < width; x++) rgb[y * width + x] = 0xff000000u | (rgb[y * width + x] >> 2 & 0x3f3f3fu);
    for (int l = 0; l < lines; l++)
        for (int i = 0; i < many[l]; i++) {
            const uint8_t *shape = notice_letter((unsigned char)told->text[from[l] + i]);
            for (int y = 0; y < 7 * k; y++)
                for (int x = 0; x < 5 * k; x++) {
                    const int px = (8 + i * 6) * k + x, py = top + (5 + l * 10) * k + y;
                    if (shape[y / k] & 16 >> x / k && px < width && py >= 0 && py < rows) rgb[py * width + px] = 0xffffffffu;
                }
        }
}

/* SDL's "dummy" screen */
int host_no_screen_asked(void)
{
    const char *driver = (getenv)("SDL_VIDEODRIVER");     /* (SDL's own variable, not an option of the program) */
    return driver && !strcmp(driver, "dummy");
}

int host_no_screen(void)
{
    const char *driver = SDL_GetCurrentVideoDriver();
    return driver && !strcmp(driver, "dummy");
}

/* there is no window to play in: why, and what else can be tried */
static void no_window(const char *what)
{
    const int backend = os_backend(), other = backend == OS_BACKEND_OPENGL ? OS_BACKEND_METAL : OS_BACKEND_OPENGL;
    char text[700], more[200] = "";
    if (os_gpu_backend_available(backend) && os_gpu_backend_available(other))
        snprintf(more, sizeof more, "This run asked for %s; -backend %s asks for the other one.\n",
                 os_gpu_backend_name(backend), other == OS_BACKEND_OPENGL ? "opengl" : "metal");
    snprintf(text, sizeof text, "openscreamer: no picture can be shown (%s): %s\n%s", what, SDL_GetError(), more);
    host_error(text, NULL);
}

const char *host_system_dir(void) { return os_home_dir(); }

int host_window(void)
{
    SDL_Window *win = os_slot(0);
    if (!win) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) { no_window("SDL_Init"); return 0; }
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
        if (!r && host_no_screen_asked()) fprintf(stderr, "no %s: %s\n", win ? "renderer" : "window", SDL_GetError());
        else if (!r) {                          /* nothing would ever be seen */
            no_window(win ? "renderer" : "window");
            if (win) SDL_DestroyWindow(win);
            return 0;
        }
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
    if (os_slot(2)) SDL_DestroyTexture(os_slot(2));
    if (os_slot(1)) SDL_DestroyRenderer(os_slot(1));
    if (os_slot(0)) SDL_DestroyWindow(os_slot(0));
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
    notice_draw(rgb, width, rows);
    SDL_UpdateTexture(os_slot(2), NULL, rgb, width * (int)sizeof(uint32_t));
    host_log_picture(rgb, width, rows);
}

/* FRAME RATE at 30: the picture waits for its place, thirty of which are in a second of the
   clock.  (At 50 a game shows what it shows, Rally a picture every two ticks, the others as many
   as the screen takes.)  At 60 the picture waits until a sixtieth of a second is over since the last one's
   turn, or nearly: a screen of 60 Hz has waited by itself, and must not be made to miss a turn */
static void wait_place(void)
{
    static uint64_t last, due;
    if (host_clock_is_fixed()) return;
    if (host_frame_rate_now() == HOST_RATE_FAST) {
        const uint64_t second = host_fine_rate(), early = second / 600;
        uint64_t now;
        while ((now = host_fine()) + early < due && due - now < second / 10) host_wait(1);
        due = (now > due + early || now + second / 10 < due ? now : due) + second / HOST_RATE_FAST;
        return;
    }
    if (host_frame_rate_now() != HOST_RATE_SLOW) return;
    uint64_t place;
    while ((place = host_fine() / (host_fine_rate() / HOST_RATE_SLOW)) == last) host_wait(1);
    last = place;
}

void host_show(void)
{
    SDL_Renderer *ren = os_slot(1);
    wait_place();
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

int g_window_closed;

static int g_f5_game;
void host_f5_game(int on) { g_f5_game = on; }

/* every screen's events: F5 turns the frames a second on and off wherever it is pressed, and
   no screen sees it -- but a race that has the key for its own (host_f5_game) */
static int poll_event(SDL_Event *e)
{
    for (;;) {
        if (!controls_poll(e)) return 0;
        if (g_f5_game) return 1;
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

void host_mouse_capture(int on)
{
    SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE);
}

/* the program with a window counts nothing a game's going on depends on */
void host_state_list(os_state *io) { (void)io; }
