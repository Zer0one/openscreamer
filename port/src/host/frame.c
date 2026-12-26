/*
 * frame.c - a picture's turn in a race of Screamer or Screamer 2: the time it gets from the
 * fine clock, showing it and waiting for the screen, the half second in which picture and
 * sound come up and go down, and the test switches that hold the time still or keep pictures.
 * The port's own, the same for both games; what each game does with the time is in its race.
 * And the frames a second, counted on the same clock.  Nothing here knows the host's own
 * machinery: the clock is host/clock.h's, the picture is shown through host/host.h.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/clock.h"
#include "host/frame.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/picture.h"
#include "engine/state.h"

static uint64_t g_frame_last, g_frame_began;
static double g_frame_tick;

/* before the first picture */
void frame_clock(void)
{
    g_frame_last = host_fine();
    g_frame_tick = 1.0 / (double)host_fine_rate();
}

/* the seconds since the picture before, a tenth at most */
float frame_time(void)
{
    /* (the frame's time from the fine clock: in whole milliseconds a 180 Hz screen's
       frames are 5 and 6 by turns) */
    g_frame_began = host_fine();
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
    if (bench && ++pictures >= bench) { dt = 0.0f; if (fade) *fade = 1.0f; }      /* (OS_BENCH=n: from the n-th picture on, */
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
static int g_title_tick;

int frame_title_turn(void)
{
    return (g_title_tick++ % 6) == 0;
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

/* the picture is ready for the screen: the race's step hands it to the host here, and calls
   frame_shown when it is asked for the next */
static double g_frame_worked;

void frame_picture(void)
{
    show_picture();
    g_frame_worked = (double)(host_fine() - g_frame_began) * g_frame_tick;
}

/* after the picture was shown: the wait for the screen */
void frame_shown(void)
{
    const double worked = g_frame_worked;
    res_started();
    /* no vsync (software renderer, some drivers)?  do not spin flat out.  (This was "under
       4 ms: wait 8", made with 60 Hz screens in mind: on a 180 Hz one a frame is 5.6 ms
       and any that came back a little early was made to miss the next one or two -- the
       rate swung between 180 and 90 with nothing going on.) */
    const double whole = (double)(host_fine() - g_frame_began) * g_frame_tick;
    if (whole < 0.002) host_wait(2);
    {   /* OS_FRAMELOG=1: once a second, how many frames, and how long the port's own work
           on one took (mean and longest), without the wait for the screen */
        static int on = -1, n, slow; static double sum, worst, since;
        if (on < 0) on = getenv("OS_FRAMELOG") != NULL;
        if (on) {
            n++; sum += worked; if (worked > worst) worst = worked;
            if (whole < 0.002) slow++;
            since += (double)(host_fine() - g_frame_began) * g_frame_tick;
            if (since >= 1.0) {
                printf("frames %d in %.2f s; the port's work on one: mean %.2f ms, longest %.2f ms; %d came back in under 2 ms\n", n, since, sum / n * 1000.0, worst * 1000.0, slow);
                fflush(stdout);
                n = slow = 0; sum = worst = since = 0.0;
            }
        }
    }
}

/* a race is left: picture and sound down in half a second, the picture standing as it is
   (Screamer's 0x21d8c).  frame_fade_out_begin, then a picture for every frame_fade_out_turn
   that answers 1, and host_idle after each was shown */
static uint32_t g_fade_out_from;

void frame_fade_out_begin(void)
{
    g_fade_out_from = (uint32_t)host_ms();
}

int frame_fade_out_turn(void)
{
    float f = 1.0f - (float)((uint32_t)host_ms() - g_fade_out_from) / 500.0f;
    if (f <= 0.0f) return 0;
    g_show_fade = f;                             /* (the palette's: the picture stands as it is) */
    volumes_apply(f);
    show_picture();
    return 1;
}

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

static uint32_t g_fps_since;
static int g_fps_frames;

void fps_draw(void)
{
#define since g_fps_since
#define frames g_fps_frames
    if (g_fps_on < 0) g_fps_on = getenv("OS_FPS") != NULL;
    uint32_t now = (uint32_t)host_ms();
    frames++;
    if (now - since >= 500) { g_fps_shown = (int)((float)frames * 1000.0f / (float)(now - since) * (float)host_clock_pace() / HOST_RATE + 0.5f); frames = 0; since = now; }
    if (g_fps_on) tiny_number(g_fps_shown, 0);
#undef since
#undef frames
}

/* THE TURN'S STATE (engine/state.h): the clock's readings a picture's time is taken from, the
   fade a race is left with, and the count of pictures a second. */
void frame_state_list(os_state *io)
{
    os_state_var(io, g_frame_last); os_state_var(io, g_frame_began); os_state_var(io, g_frame_worked);
    os_state_var(io, g_title_tick); os_state_var(io, g_fade_out_from);
    os_state_var(io, g_fps_on); os_state_var(io, g_fps_shown); os_state_var(io, g_fps_since); os_state_var(io, g_fps_frames);
}
