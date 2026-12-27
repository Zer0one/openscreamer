/*
 * launcher_engine.c - the launcher as a host knows it: the entries of the contract
 * (engine/engine.h), and behind them its one part, the pages that choose the game and set its
 * options and controls.  The port's own.
 *
 * THE ENTRIES are the flow's (engine/flow.h), as the games' are.  The launcher has one part,
 * which goes by steps, and no part of a game: a game chosen on its first page is another
 * engine's, so the flow ends there and `frame` tells the host which.
 *
 *   start   nothing runs yet; the first frame begins the pages
 *   frame   to the next picture of the page in hand
 *   sound   the mixer's frames: the menu's sounds and song
 *   save    nothing to take
 *   stop    the flow's
 *
 * THE ROOM IS SCREAMER'S.  The pages stand in the room of letters of Screamer's menu, before
 * its picture, with its song and its sounds, read from Screamer's files: the launcher asks
 * Screamer's menu for them as services (screamer/s1_menu_scene.h, s1_sound.h) and is offered
 * only where Screamer is there.  What the pages say, where their lines stand and what a choice
 * on them does is launcher_pages.c; this file is their step.  Nothing of Screamer's game is
 * touched from here: a word typed on these pages is no longer taken as one of Screamer's.
 *
 * The song plays unless Screamer's own options page has it off (the menu's memory, or the
 * settings file before the menu was ever shown), as when these were pages of that menu.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/engine.h"
#include "engine/flow.h"
#include "engine/keys.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_scene.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_sound.h"
#include "launcher/launcher_engine.h"
#include "launcher/launcher_pages.h"
#include "launcher/launcher_settings.h"

/*
 * Is the next part the launcher's?  More than one game found, none asked for and none chosen
 * yet, and nothing that begins a race.  The test switches of Screamer's menu stay Screamer's
 * (OS_MENU_SHOT, OS_MENU_PAGE), but a page number of the launcher's own shows that page, also
 * with one game alone.
 */
int launcher_due(void)
{
    if (os_game() != OS_GAME_SCREAMER || os_argc() >= 2) return 0;
    const char *page = getenv("OS_MENU_PAGE");
    if (page) return atoi(page) >= PAGE_GAME;
    return os_both_games() && !getenv("OS_GAME_CHOSEN") && !getenv("OS_MENU_SHOT");
}

/* the pages as they stand from one picture to the next */
typedef struct {
    int      page, sel[12];             /* the page shown (PAGE_GAME ...) and each page's line */
    int      result;                    /* -1 while the pages are shown; 0: left, the program is to end */
    int      music, music_on;           /* the song is wanted; it plays */
    int      entered;                   /* the room has its camera */
    float    fade, dt;
    int      steps;
    uint32_t last_t;
    char     spelt[512];                /* what the cubes spell */
    char     shotfile[256];             /* OS_MENU_SHOT: one picture into a file, no window */
    const s1_menu_item *items;          /* the page as it was drawn: its keys are read after it is shown */
    int      n;
    int      drawn;                     /* a page was shown, and its keys are still to be read */
    int      shown;                     /* a picture was handed over to the host */
} launcher;

static uint8_t  g_room[FB_MAXW * FB_MAXH];           /* the room's still picture */
static uint32_t g_room_pal[256];
static os_pixel g_frozen[FB_MAXW * (FB_MAXH + 40)];  /* the picture last shown, before its fade */

static void show(launcher *l)
{
    memcpy(g_frozen, fb, FB_BYTES);
    if (l->fade < 1.0f) g_show_fade = l->fade;
    fps_draw();
    show_picture();
}

static int begin(launcher *l)
{
    memset(l, 0, sizeof *l);
    l->result = -1;
    launcher_texts();
    g_fnt_file = "build/dec/GRAF/MENUL.FNT";
    g_spr_file = "build/dec/GRAF/MENUL.SPR";
    hud_load();
    mlb_load("build/dec/MENU/MENU.MLB");
    if (!pcx_load("build/dec/GRAF/MENU1L.PCX", g_room, g_room_pal) || !g_nfont) {
        host_error("launcher: the files of Screamer's menu are missing under build/dec (GRAF, MENU)\n", NULL);
        return 0;
    }
    lens_set(1, GAME_FOCAL); g_focal_y = GAME_FOCAL * (float)SY;
    fb  = malloc(sizeof *fb       * FB_MAXW * (FB_MAXH + TALL_ROWS));
    zb  = malloc(sizeof(float)    * FB_MAXW * (FB_MAXH + TALL_ROWS));
    idb = malloc(sizeof(int16_t)  * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (g_s == 2 && (!fb || !zb || !idb)) res_fail("no memory for the bigger picture");
    static scene empty;                      /* draw_object looks at the scene's count */
    g_scene = &empty;
    s1_ms_load_letters();

    launcher_open(&l->page, l->sel);
    if (getenv("OS_MENU_PAGE")) l->page = PAGE_GAME;
    const s1_kept *kept = s1_kept_get();
    l->music = kept->menu.there ? kept->menu.music : getenv("OS_NOMUSIC") ? 0 : g_cfg.music;

    const char *shot = getenv("OS_MENU_SHOT");          /* "screen,pick,file": the two numbers are Screamer's menu's */
    int screen, pick;
    if (!shot || sscanf(shot, "%d,%d,%255s", &screen, &pick, l->shotfile) != 3) l->shotfile[0] = 0;
    if (!l->shotfile[0]) {
        if (!host_window()) os_fail(NULL);
        host_title("OpenScreamer");
        if (!host_picture(FB_W, FB_H) && g_s == 2) res_fail("the window for it could not be made");
        snd_init("build/dec/SOUND", "build/dec/GEN/MENU.DTR");       /* the menu's nine samples */
        snd_masters((float)g_cfg.vol_fx / 24576.0f, (float)g_cfg.vol_cd / 24576.0f * (float)g_cfg.vol_mu / 24576.0f);
    }
    return 1;
}

/* the keys and clicks that came while the page was shown */
static void keys(launcher *l)
{
    const s1_menu_item *items = l->items;
    const int n = l->n;
    os_event ev;
    launcher_shown(l->page, l->sel[l->page], n);
    while (host_poll(&ev)) {
        int *page = &l->page;
        if (ev.type == OS_EVENT_QUIT) l->result = 0;
        if (ev.type == OS_EVENT_MOUSE_DOWN && ev.button == 1) {
            int at, row = launcher_mouse_row(*page, (float)ev.x, (float)ev.y, &at);
            if (row < 0 || row >= n) continue;
            l->sel[*page] = row;
            if (launcher_click(page, row, at)) break;
            ev.type = OS_EVENT_KEY_DOWN; ev.key = OS_KEY_RETURN;
        }
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        if (launcher_event(page, &l->sel[*page], &ev)) break;
        const s1_menu_item *it = &items[l->sel[*page]];
        switch (ev.key) {
        /* the menu's sounds: 1 from line to line, 3 for a choice, 0 for ESC */
        case OS_KEY_UP:   if (l->sel[*page] > 0) { l->sel[*page]--; snd_play(1); } break;
        case OS_KEY_DOWN: if (l->sel[*page] < n - 1) { l->sel[*page]++; snd_play(1); } break;
        case OS_KEY_RIGHT: case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE:
            if (!it->works) break;
            snd_play(3);
            *page = launcher_enter(*page, l->sel[*page], it);       /* (a game chosen: it does not come back) */
            break;
        case OS_KEY_ESCAPE:
            snd_play(0);
            if (!launcher_back(page)) l->result = 0;
            break;
        case OS_KEY_F11: host_full_screen(); break;
        case OS_KEY_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
        default: break;
        }
    }
}

/*
 * On by one picture.  1: a picture was handed over (show_picture) and waits to be shown;
 * 0: the pages are left.  What follows a picture -- its keys -- is done at the next call.
 */
static int picture(launcher *l)
{
    const int shot = l->shotfile[0] != 0;
    if (l->drawn) { l->drawn = 0; keys(l); }
    if (l->result >= 0) return 0;                /* left by a key, or by the window's closing: at once */
    if (!shot && l->music_on != l->music) {      /* the menu's song (screamer/s1_menu.c) */
        l->music_on = l->music;
        snd_music("build/dec/MUSIC", l->music_on ? s1_song_for(1) : 0);
    }
    if (s1_menu_script(g_frozen)) l->result = 0;
    l->dt = 0.04f; l->steps = 1;
    if (shot) l->steps = getenv("OS_MENU_STEPS") ? atoi(getenv("OS_MENU_STEPS")) : 100;
    else {
        uint32_t now_t = (uint32_t)host_ms();
        l->dt = l->last_t ? (float)(now_t - l->last_t) / 1000.0f : 0.02f;
        l->last_t = now_t;
        if (l->dt < 0.005f) l->dt = 0.005f;
        if (l->dt > 0.1f) l->dt = 0.1f;
    }
    const float dt = l->dt;
    if (l->result >= 0) {
        /* A test's script has ended.  One more picture, as Screamer's menu shows when it leaves
           a screen: the camera begins to pull away, rolling, and the picture to go dark */
        if (shot || !l->entered) return 0;
        memcpy(g_mc.p0, g_mc.now, sizeof g_mc.p0);
        g_mc.p1[2] = 20000.0f; g_mc.f = 1.0f; g_mc.speed = 0.6f; g_mc.roll = -(float)M_PI;
        l->fade -= dt * 2.0f;
        if (l->fade <= 0.0f) return 0;
        s1_ms_cam_step(dt);
        g_mc.roll += dt * (float)M_PI;
        memcpy(g_pal, g_room_pal, sizeof g_pal);
        s1_ms_begin(g_room);
        camera c = s1_ms_cam_port();
        view_setup(&c);
        s1_ms_letters_draw(&c);
        s1_ms_logos(0.0f);
        const float keep = l->fade;
        show(l);
        l->fade = keep;
        l->items = NULL;                         /* (no page's keys after it: only the window's closing is looked for) */
        return 1;
    }
    if (!l->entered) {
        l->entered = 1;
        l->fade = shot ? 1.0f : 0.0f;
        s1_ms_enter(0, 0, 0, 0);
        l->spelt[0] = 0;
    }
    if (l->fade < 1.0f) { l->fade += dt * 0.6f; if (l->fade > 1.0f) l->fade = 1.0f; }

    const int page = l->page, row = l->sel[page];
    int n;
    const s1_menu_item *items = launcher_items(page, &n);
    launcher_step(page, row);
    memcpy(g_pal, g_room_pal, sizeof g_pal);
    /* a page, or a line of it, that is not what the cubes spell: they turn away and the new ones
       take their place; on the pages of values only the letters that changed turn */
    char spelt[512] = "";
    for (int i = 0; i < n; i++) {
        strncat(spelt, g_menu_text[items[i].line + (items[i].value ? *items[i].value : 0)], 40);
        strcat(spelt, "|");
    }
    if (launcher_values_turn(page) && g_ms_shown == page && strcmp(spelt, l->spelt)) {
        s1_ms_values_update(page, items, n);
        strcpy(l->spelt, spelt);
    }
    if (strcmp(spelt, l->spelt)) {
        if (g_ms_shown == -1 || shot) {
            s1_ms_page_build(items, n, row, 1);
            g_ms_shown = page; g_ms_leaving = 0; strcpy(l->spelt, spelt);
        } else g_ms_leaving = 1;
    }
    for (int k = 0; k < l->steps; k++) {
        if (s1_ms_page_step(dt, row) && g_ms_leaving) {
            s1_ms_page_build(items, n, row, 0);
            g_ms_shown = page; g_ms_leaving = 0; strcpy(l->spelt, spelt);
        }
        s1_ms_cam_step(dt);
    }
    s1_ms_begin(g_room);
    camera c = s1_ms_cam_port();
    launcher_camera(page, &c);
    view_setup(&c);
    s1_ms_letters_draw(&c);
    for (int k = 0; k < l->steps; k++) s1_ms_logos(dt);
    launcher_words(page, row);
    if (shot) { write_ppm(l->shotfile); l->result = 0; return 0; }
    show(l);
    l->items = items; l->n = n;
    return 1;
}

/* the window's closing while the pages go dark */
static void closing(launcher *l)
{
    os_event ev;
    while (host_poll(&ev)) if (ev.type == OS_EVENT_QUIT) { l->result = 0; l->fade = 0.0f; }
}

/* THE STEP of the pages (engine/flow.h), until they are left: the program is to end then.  A
   game chosen does not come back here (launcher_enter: os_go). */
static os_step_next pages(void *state, int *code)
{
    launcher *l = state;
    *code = 0;
    if (l->shown) {                              /* after the picture that was shown */
        l->shown = 0;
        res_started();
        if (l->items) l->drawn = 1; else closing(l);
    }
    if (picture(l)) { l->shown = 1; return OS_STEP_PICTURE; }
    /* the settings file is written when the pages are left, as when they were pages of Screamer's menu */
    if (!l->shotfile[0] && !getenv("OS_MENU_KEYS")) cfg_save();
    snd_close();
    return OS_STEP_OVER;
}

static int part(int argc, char **argv)
{
    static launcher l;
    part_begin(argc, argv);
    if (begin(&l)) os_flow_steps(pages, &l);
    return 0;
}

static os_instance *start(const os_start *how)
{
    return (os_instance *)os_flow_start(part, 1u << OS_ENGINE_LAUNCHER, how);
}

static void frame(os_instance *game, const os_frame_in *in, os_frame_out *out)
{
    (void)in;                               /* (the pages ask the clock themselves and always draw: engine.h) */
    os_flow_frame((os_flow *)game, out);
}

static void sound(os_instance *game, int16_t *frames, int count)
{
    (void)game;
    snd_frames(frames, count);
}

static void stop(os_instance *game)
{
    os_flow_stop((os_flow *)game);
}

const os_engine launcher_engine = {
    OS_ENGINE_LAUNCHER, "The launcher",
    NULL,                                   /* no files of its own: the room is Screamer's */
    start, frame, sound,
    NULL, NULL, NULL,
    stop,
    0
};
