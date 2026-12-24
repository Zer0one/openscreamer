/*
 * frame.c - a picture's turn in a race of Screamer or Screamer 2: the time it gets from the
 * fine clock, showing it and waiting for the screen, the half second in which picture and
 * sound come up and go down, and the test switches that hold the time still or keep pictures.
 * The port's own, the same for both games; what each game does with the time is in its race.
 */

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/sdl/frame.h"
#include "host/sdl/window.h"
#include "host/settings.h"
#include "common/picture.h"

static Uint64 g_frame_last, g_frame_began;
static double g_frame_tick;

/* before the first picture */
void frame_clock(void)
{
    g_frame_last = SDL_GetPerformanceCounter();
    g_frame_tick = 1.0 / (double)SDL_GetPerformanceFrequency();
}

/* the seconds since the picture before, a tenth at most */
float frame_time(void)
{
    /* (the frame's time from the fine clock: in whole milliseconds a 180 Hz screen's
       frames are 5 and 6 by turns) */
    g_frame_began = SDL_GetPerformanceCounter();
    float dt = (float)((double)(g_frame_began - g_frame_last) * g_frame_tick);
    g_frame_last = g_frame_began;
    if (dt > 0.1f) dt = 0.1f;
    return dt;
}

/* OS_BENCH=1: time stands still -- the same picture (the grid) over and
   over, for measuring how long a picture takes */
float frame_bench(float dt, float *fade)
{
    static int bench = -1, pictures;
    if (bench < 0) bench = getenv("OS_BENCH") ? atoi(getenv("OS_BENCH")) : 0;
    if (bench && ++pictures >= bench) { dt = 0.0f; *fade = 1.0f; }      /* (OS_BENCH=n: from the n-th picture on, */
    else if (bench) dt = 1.0f / 60.0f;                                    /*  each before it 1/60 s: the same place every time) */
    return dt;
}

/* picture and sound up from nothing in half a second: `fade` is the race's own, 0 at its start */
void frame_fade_in(float *fade, float dt)
{
    if (*fade < 1.0f) {
        *fade += dt * 2.0f;
        if (*fade > 1.0f) *fade = 1.0f;
        g_show_fade = *fade;                         /* (the palette's, as the picture is shown) */
        volumes_apply(*fade);
    }
}

/* the window's title is written again every sixth picture */
int frame_title_turn(void)
{
    static int tick = 0;
    return (tick++ % 6) == 0;
}

void frame_full_screen(SDL_Window *win)
{
    Uint32 fs = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_SetWindowFullscreen(win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

/* the tests that keep pictures as they are shown; 1: the run ends with this one */
int frame_shots(void)
{
    int end = 0;
    if (getenv("OS_SHOTAT")) {           /* a test: OS_SHOTAT=<picture>,<file>: that picture as shown, HUD and all, and the end */
        static int n_;
        int at_ = 0; char f_[256] = "shot.ppm";
        sscanf(getenv("OS_SHOTAT"), "%d,%255s", &at_, f_);
        if (++n_ >= at_) { write_ppm(f_); g_window_closed = 1; end = 1; }
    }
    if (getenv("OS_SHOTEVERY")) {        /* a test: OS_SHOTEVERY=<n>,<prefix>: every n-th picture as <prefix>_NNNNN.ppm, going on */
        static int n_;
        int every_ = 0; char p_[200] = "shot", f_[256];
        sscanf(getenv("OS_SHOTEVERY"), "%d,%199s", &every_, p_);
        if (every_ > 0 && ++n_ % every_ == 0) { snprintf(f_, sizeof f_, "%s_%05d.ppm", p_, n_); write_ppm(f_); }
    }
    return end;
}

/* the picture to the screen, and the wait for it */
void frame_show(SDL_Texture *tex, SDL_Renderer *ren)
{
    show_picture(tex);
    const double worked = (double)(SDL_GetPerformanceCounter() - g_frame_began) * g_frame_tick;
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren); res_started();
    /* no vsync (software renderer, some drivers)?  do not spin flat out.  (This was "under
       4 ms: wait 8", made with 60 Hz screens in mind: on a 180 Hz one a frame is 5.6 ms
       and any that came back a little early was made to miss the next one or two -- the
       rate swung between 180 and 90 with nothing going on.) */
    const double whole = (double)(SDL_GetPerformanceCounter() - g_frame_began) * g_frame_tick;
    if (whole < 0.002) SDL_Delay(2);
    {   /* OS_FRAMELOG=1: once a second, how many frames, and how long the port's own work
           on one took (mean and longest), without the wait for the screen */
        static int on = -1, n, slow; static double sum, worst, since;
        if (on < 0) on = getenv("OS_FRAMELOG") != NULL;
        if (on) {
            n++; sum += worked; if (worked > worst) worst = worked;
            if (whole < 0.002) slow++;
            since += (double)(SDL_GetPerformanceCounter() - g_frame_began) * g_frame_tick;
            if (since >= 1.0) {
                printf("frames %d in %.2f s; the port's work on one: mean %.2f ms, longest %.2f ms; %d came back in under 2 ms\n", n, since, sum / n * 1000.0, worst * 1000.0, slow);
                fflush(stdout);
                n = slow = 0; sum = worst = since = 0.0;
            }
        }
    }
}

/* a race is left: picture and sound down in half a second, the picture standing as it is
   (Screamer's 0x21d8c) */
void frame_fade_out(SDL_Texture *tex, SDL_Renderer *ren)
{
    Uint32 t0 = SDL_GetTicks();
    for (;;) {
        float f = 1.0f - (float)(SDL_GetTicks() - t0) / 500.0f;
        if (f <= 0.0f) break;
        g_show_fade = f;                         /* (the palette's: the picture stands as it is) */
        volumes_apply(f);
        show_picture(tex);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_PumpEvents();
    }
}
