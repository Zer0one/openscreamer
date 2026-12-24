/*
 * s1_menu.c - Screamer's menu, and today the launcher's pages in it.
 */

#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "host/sdl/window.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/glide/gpu_backend.h"
#include "common/glide/render_3dfx.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_records.h"
#include "screamer/s1_menu_scene.h"
#include "screamer/s1_race.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "screamer/s1_save_champ.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sound.h"
#include "launcher/launcher_profile.h"
#include "launcher/launcher_settings.h"

#define MENU_CARS 16
typedef struct { char name[24]; int gearbox, kmh, grip, accel; } menu_car;
static menu_car g_menu_car[MENU_CARS];
static int      g_nmenu_car;
static char     g_menu_track[12][24];             /* 7..12: the same six, driven the other way */
char     g_menu_text[81][40];
/* 0x287a8 / 0x28726: the last track and the last car that can be chosen */
static int      g_track_max = 5, g_car_max = 12, g_menu_tick;

static void menu_frame(int screen, int pick, float turn, const uint8_t *bg, mesh *model, int livery)
{
    if (bg) pic_put(bg, 1);
    g_vh = FB_H; g_cy = (float)FB_H * 0.5f;
    if (model && model->nface) {
        static scene_object o;
        memset(&o, 0, sizeof o);
        o.m = model;
        o.yaw = turn;
        o.radius = 20000.0f;
        o.phase = (livery ? 0x8000 : 0) | 0x6000;
        /* a car is drawn as a car here too: without a pose its wheels got none
           of the depth nudges of draw_object and the body cut into them */
        static car_pose still;
        if (screen == 1) o.pose = &still;
        float reach = 0.0f;
        for (int i = 0; i < model->nvert; i++) {
            float d = sqrtf(model->vert[i].x * model->vert[i].x + model->vert[i].z * model->vert[i].z);
            if (d > reach) reach = d;
        }
        float back = screen == 0 ? 1.45f : 2.2f;       /* the track models are flat and wide */
        if (getenv("OS_MENU_ZOOM")) back /= (float)atof(getenv("OS_MENU_ZOOM"));   /* closer, for checking */
        camera cam = { -reach * back, 0.0f, reach * back * 0.34f, 0.0f, -0.30f, 0.0f };
        view_setup(&cam);
        for (int pass = 0; pass < 2; pass++) draw_object(&o, 0, pass, &cam);
    }
    char buf[64];
    if (screen == 0) {                                                  /* 0x2e384 */
        hud_text_centred(2, g_menu_text[45], 3, 2);
        int h = g_font[2].height;
        hud_text_centred(200 - 2 * h, g_menu_track[pick], 2, 2);
        /* 0x2e424: blinks until the track screen has been left once */
        if (g_save.seen < g_save.level && (g_menu_tick & 0x3f) < 0x20)
            hud_text_centred(0x20, g_menu_text[53], 1, 2);
        if (pick > 0) hud_sprite_draw(8, 100, 0);
        if (pick < g_track_max) hud_sprite_draw(0xee, 100, 1);
    } else {                                                            /* 0x2e08c */
        const menu_car *c = &g_menu_car[pick];
        hud_text_centred(2, g_menu_text[44], 3, 2);
        int h0 = g_font[0].height, h1 = g_font[1].height;
        hud_text_centred(h0 * 3, c->name, 0, 2);
        hud_text_centred(200 - 5 * h0, g_menu_text[37 + (c->gearbox ? 1 : 0)], 0, 2);
        size_t longest = 0;
        for (int k = 0; k < 3; k++) if (strlen(g_menu_text[39 + k]) > longest) longest = strlen(g_menu_text[39 + k]);
        char as[40];
        memset(as, 'A', longest); as[longest] = 0;
        int lw = hud_text(0, 0, as, 1, 2, 0);
        int x = (320 - (lw + 0x40)) / 2, y = 210 - 5 * h1;
        hud_text(x, y, g_menu_text[39], 1, 2, 1);
        snprintf(buf, sizeof buf, "%d KMH", c->kmh);        /* 0x1012dc: the unit is in the program, not in MENU.TXT */
        hud_text(x + lw, y, buf, 1, 2, 1);
        y += h1;
        hud_text(x, y, g_menu_text[40], 1, 2, 1);
        hud_sprite_draw(x + lw, y + 1, c->grip + 4);
        y += h1;
        hud_text(x, y, g_menu_text[41], 1, 2, 1);
        hud_sprite_draw(x + lw, y + 1, c->accel + 9);
        if (pick > 0) hud_sprite_draw(8, 100, 0);
        if (pick < g_car_max) hud_sprite_draw(0xee, 100, 1);
    }
}
static int g_opt_detail = 2, g_opt_diff = 1, g_opt_laps = 0, g_opt_speech = 1, g_opt_music = 1;
static const menu_item g_page_main[] = {
    { 0, 1, NULL, 0 }, { 1, 1, NULL, 0 }, { 2, 1, NULL, 0 }, { 3, 0, NULL, 0 }, { 4, 1, NULL, 0 },
};
static const menu_item g_page_special[] = {      /* the game's page 4 */
    { 28, 1, NULL, 0 }, { 29, 1, NULL, 0 }, { 30, 1, NULL, 0 },
};
static const menu_item g_page_attack[] = {       /* the game's page 3: NEW / RESUME */
    { 24, 1, NULL, 0 }, { 25, 1, NULL, 0 },
};
static menu_item g_page_options[] = {            /* the difficulty's highest value is 0x2081c */
    /* the first line is the game's DETAIL option (how far it draws: see g_far_z); the port adds a
       fourth value, ULTRA (texts 62..65 are the port's: see menu_texts).  The picture's size is
       the launcher's SCREEN */
    { 62, 1, &g_opt_detail, 3 },
#define OPT_DIFF 1
#define OPT_LINES 6
    { 8, 1, &g_opt_diff, 2 }, { 13, 1, &g_opt_laps, 3 },
    { 17, 1, &g_opt_speech, 1 }, { 19, 1, &g_opt_music, 1 }, { 21, 1, NULL, 0 },
};
static const menu_item g_page_records[] = {      /* the game's page 6: a track's records */
    { 31, 1, NULL, 0 }, { 32, 1, NULL, 0 }, { 33, 1, NULL, 0 }, { 34, 1, NULL, 0 }, { 35, 1, NULL, 0 }, { 36, 1, NULL, 0 },
};

/* returns 1 with *track (1..6) and *car (row of CARS_DATA) chosen, 0 to quit */
int menu_run(int *track, int *car)
{
    static char lines[96][40];
    static uint8_t bg[2][FB_MAXW * FB_MAXH];
    static uint32_t bgpal[2][256];
    static mesh model;
    int n = text_lines("build/dec/LOCAL/CARDAT.TXT", lines, 96);
    g_nmenu_car = 0;
    for (int i = 0; i + 5 < n + 1 && g_nmenu_car < MENU_CARS && i + 4 < n; i += 6) {
        menu_car *c = &g_menu_car[g_nmenu_car++];
        snprintf(c->name, sizeof c->name, "%.23s", lines[i]);
        c->gearbox = atoi(lines[i + 1]); c->kmh = atoi(lines[i + 2]);
        c->grip = atoi(lines[i + 3]);    c->accel = atoi(lines[i + 4]);
    }
    n = text_lines("build/dec/LOCAL/TRACKDAT.TXT", lines, 96);
    for (int i = 0; i < 12 && i * 4 < n; i++) snprintf(g_menu_track[i], sizeof g_menu_track[i], "%.23s", lines[i * 4]);
    text_lines("build/dec/LOCAL/MENU.TXT", g_menu_text, 60);
    for (int k = 0; k < 3; k++) strcpy(g_menu_text[62 + k], g_menu_text[5 + k]);     /* LOW / MID / HI DETAIL */
    strcpy(g_menu_text[65], "ULTRA DETAIL");
    for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)snprintf(g_menu_text[os_launch_profiles[i].label],sizeof g_menu_text[0],"%s",os_launch_profiles[i].title);
    snprintf(g_menu_text[70],sizeof g_menu_text[70],"BACKEND: %s",os_backend()==OS_BACKEND_OPENGL?"OPENGL":"METAL");
    strcpy(g_menu_text[79],"OPTIONS");
    launcher_settings_load();launcher_options_text();
    car_spec specs[CAR_SPECS_MAX];
    int nspec = cars_dtr_load(specs, CAR_SPECS_MAX, "build/dec/GEN/CARS.DTR");
    if (g_nmenu_car > nspec) g_nmenu_car = nspec;

    g_fnt_file = "build/dec/GRAF/MENUL.FNT";
    g_spr_file = "build/dec/GRAF/MENUL.SPR";
    hud_load();
    mlb_load("build/dec/MENU/MENU.MLB");
    if (!pcx_load("build/dec/GRAF/MENU3L.PCX", bg[0], bgpal[0]) ||
        !pcx_load("build/dec/GRAF/MENU2L.PCX", bg[1], bgpal[1]) || !g_nfont || !g_nmenu_car) {
        fprintf(stderr, "menu: its files are missing under build/dec (GRAF, MENU, LOCAL)\n");
        return 0;
    }
    lens_set(1, GAME_FOCAL); g_focal_y = GAME_FOCAL * (float)SY;
    fb  = malloc(sizeof *fb       * FB_MAXW * (FB_MAXH + TALL_ROWS));     /* (the biggest: the size can change as it runs) */
    zb  = malloc(sizeof(float)    * FB_MAXW * (FB_MAXH + TALL_ROWS));
    idb = malloc(sizeof(int16_t)  * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (g_s == 2 && (!fb || !zb || !idb)) res_fail("no memory for the bigger picture");
    static scene empty;                      /* draw_object looks at the scene's count */
    g_scene = &empty;

    static uint8_t bg_main[FB_MAXW * FB_MAXH], bg_cars[FB_MAXW * FB_MAXH];
    static uint32_t pal_main[256], pal_cars[256];
    static os_pixel frozen[FB_MAXW * (FB_MAXH + 40)];
    pcx_load("build/dec/GRAF/MENU1L.PCX", bg_main, pal_main);
    pcx_load("build/dec/GRAF/MENU4L.PCX", bg_cars, pal_cars);     /* 0x1110: the cars' picture */
    ms_load(specs, nspec);
    int scr_shown = -1, leaving_set = 0;
    float fade = 0.0f, fade_in = 0.6f;
    char page_sig[512] = "";
    int traced_launcher = 0;
    Uint32 last_t = 0;
    int screen = 0, pick[2] = { 0, 0 }, loaded_screen = -1, loaded_pick = -1;
    /* pages 5 and 6 are the championship: NEW / RESUME, and its stage screens */
    int page = 0, sel[11] = { 0 }, mode = 1, resume = 0, tick = 0;
    if (os_both_games() && !getenv("OS_GAME_CHOSEN")) {
        page=getenv("OS_BACKEND_FOCUS")?PAGE_LAUNCH_OPTIONS:PAGE_GAME;sel[PAGE_GAME]=launcher_selection(g_cfg.game);sel[PAGE_LAUNCH_OPTIONS]=getenv("OS_BACKEND_FOCUS")?3:0;
        unsetenv("OS_BACKEND_FOCUS");
    } else if (getenv("OS_MENU_LINES"))          /* 0x1fb04: each page keeps its line while the game runs */
        sscanf(getenv("OS_MENU_LINES"), "%d,%d,%d,%d,%d,%d,%d,%d", &sel[0], &sel[1], &sel[2], &sel[3], &sel[4], &sel[5], &sel[6], &sel[7]);
    pick[0] = g_cfg.track; pick[1] = g_cfg.car;  /* 0x203c4, 0x203c0: and the last track and car, from one day to the next (CHOICE.DAT) */
    static uint8_t bg_champ[FB_MAXW * FB_MAXH];
    static uint32_t pal_champ[256];
    int champ_pic = -1;
    champ_texts();
    if (getenv("OS_REPLAYFILE")) {               /* back from a record's replay: the options as they were */
        if (getenv("OS_KEEP_DIFF"))  setenv("OS_DIFF", getenv("OS_KEEP_DIFF"), 1);
        if (getenv("OS_KEEP_LAPS"))  setenv("OS_LAPS", getenv("OS_KEEP_LAPS"), 1);
        if (getenv("OS_KEEP_CHEAT")) setenv("OS_CHEAT", getenv("OS_KEEP_CHEAT"), 1);
        unsetenv("OS_REPLAYFILE"); unsetenv("OS_KEEP_CHEAT");
    }
    if (getenv("OS_CHAMP")) {                    /* back from a championship race */
        champ_load();
        const char *res = getenv("OS_CHAMP_RESULT");
        int pos = 0, over = 0; float time = 0.0f;
        if (res && sscanf(res, "%d,%f,%d", &pos, &time, &over) == 3) champ_result(pos, time, over);
        if (getenv("OS_KEEP_DIFF")) setenv("OS_DIFF", getenv("OS_KEEP_DIFF"), 1);
        if (getenv("OS_KEEP_LAPS")) setenv("OS_LAPS", getenv("OS_KEEP_LAPS"), 1);
        unsetenv("OS_CHAMP"); unsetenv("OS_CHAMP_RESULT");
        mode = 2; page = 6;
    }            /* page 0 main, 1 options, -1 = the selection screens */
    /* coming back from a race: the options as they were left */
    save_load();
    /* OS_UNLOCK=1: everything open, for testing (not saved) */
    int unlock = getenv("OS_UNLOCK") != NULL;
    int name_pos = 0, name_letter = g_save.name[0] - 'A', next_page = -1, next_screen = 0, name_from = 0, rec_track = 0, rec_sel = 0;
    /* the options: as the settings file has them, or as the race just left hands them back */
    g_opt_detail = g_cfg.detail;
    g_opt_diff = g_cfg.diff; g_opt_laps = g_cfg.laps;
    if (getenv("OS_DIFF")) { g_opt_diff = atoi(getenv("OS_DIFF")); if (g_opt_diff > 3) g_opt_diff = 3; }
    if (getenv("OS_LAPS")) {
        int l = atoi(getenv("OS_LAPS"));
        g_opt_laps = l == 5 ? 1 : l == 10 ? 2 : l == 25 ? 3 : 0;
    }
    g_opt_speech = getenv("OS_FROM_RACE_OPTS") ? (getenv("OS_NOSPEECH") ? 0 : 1) : g_cfg.speech;
    g_opt_music = getenv("OS_FROM_RACE_OPTS") ? (getenv("OS_NOMUSIC") ? 0 : 1) : g_cfg.music;
    if (getenv("OS_NOMUSIC") && !getenv("OS_FROM_RACE_OPTS")) g_opt_music = 0;      /* asked for on the command line */
    if (getenv("OS_MENU_PAGE")) { page = atoi(getenv("OS_MENU_PAGE")); if (page > PAGE_GAME) page = PAGE_GAME; }
    if (getenv("OS_REC_TRACK")) rec_track = atoi(getenv("OS_REC_TRACK")) % 6;
    if (getenv("OS_CHAMP_STAGE")) { champ_new(); g_ch.stage = atoi(getenv("OS_CHAMP_STAGE")); g_ch.pos[0] = 2; g_ch.pts[0] = 7; g_ch.time[0] = 151.37f; }
    float turn = 0.0f;
    const char *shot = getenv("OS_MENU_SHOT");          /* "screen,pick,file": one frame, no window */
    char shotfile[256] = "";
    if (shot && sscanf(shot, "%d,%d,%255s", &screen, &pick[1], shotfile) == 3) {
        if (!getenv("OS_MENU_PAGE")) page = -1;
        pick[0] = pick[1];
        if (screen == 0 && pick[0] > 11) pick[0] = 11;
        turn = getenv("OS_MENU_TURN") ? (float)atof(getenv("OS_MENU_TURN")) : 0.9f;
    }

    SDL_Window *win = NULL; SDL_Renderer *ren = NULL; SDL_Texture *tex = NULL;
    if (!shotfile[0]) {
        win = sys_window(&ren);
        if (!win) return 0;
        SDL_SetWindowTitle(win, "OpenScreamer");
        tex = sys_texture(FB_W, FB_H);
        if (g_s == 2 && (!win || !ren || !tex)) res_fail("the window for it could not be made");
        /* the menu has its own nine samples, MENU.DTR's SOUND_FX (smenu1..9); the
           numbers below are the ones the game passes to 0x1f708 */
        snd_init("build/dec/SOUND", "build/dec/GEN/MENU.DTR");
        snd_masters((float)g_cfg.vol_fx / 24576.0f, (float)g_cfg.vol_cd / 24576.0f * (float)g_cfg.vol_mu / 24576.0f);
    }
    /* THE CHEATS (0x288dc, table at 0x2e00, words from MENU.DTR): five letters
       typed anywhere in the menu.  Letters that fit no word start again. */
    static const struct { const char *word; int what, value, flip; } cheat[9] = {
        { "TAZOR", 0, 1, 0 },        /* 0x207ec = 1: the Bullet can be chosen */
        { "VTELO", 1, 3, 0 },        /* 0x20814 = 3: the six tracks */
        { "MONTY", 2, 1, 0 },        /* 0x1d270 = 1: the second set of props */
        { "JOINT", 2, 2, 0 },        /* 0x1d270 = 2: the third set */
        { "CLOCK", 2, 4, 1 },        /* 0x1d270 ^= 4: the countdown stands still */
        { "ABURN", 3, 3, 0 },        /* the difficulty line = 3, AFTERBURNER */
        { "INVER", 1, 9, 0 },        /* 0x20814 = 9: the reversed tracks too */
        { "MIRRO", 2, 0x10, 1 },     /* 0x1d270 ^= 0x10: mirrored */
        { "UPDOW", 2, 0x20, 1 },     /* 0x1d270 ^= 0x20: upside down */
    };
#define CHEAT_KEY(k) do { \
        if ((k) >= SDLK_a && (k) <= SDLK_z) { \
            int fits = 0; \
            if (ntyped < 5) typed[ntyped++] = (char)('A' + ((k) - SDLK_a)); \
            typed[ntyped] = 0; \
            for (int c_ = 0; c_ < 9; c_++) { \
                if (strncmp(cheat[c_].word, typed, (size_t)ntyped)) continue; \
                fits = 1; \
                if (ntyped < 5) continue; \
                if (cheat[c_].what == 0) { g_save.bullet = cheat[c_].value; save_write(); } \
                if (cheat[c_].what == 1) { g_save.level = cheat[c_].value; save_write(); } \
                if (cheat[c_].what == 2) cheat_word = cheat[c_].flip ? cheat_word ^ cheat[c_].value : cheat[c_].value; \
                if (cheat[c_].what == 3) { g_opt_diff = cheat[c_].value; cheat_diff = 1; } \
                snd_play(8); \
                printf("cheat: %s\n", cheat[c_].word); fflush(stdout); \
                ntyped = 0; \
            } \
            if (!fits) ntyped = 0; \
        } } while (0)
    int net_msg = 0;
    char typed[8] = "", rplfile[128] = "";
    replay_head rplhead;
    int ntyped = 0, cheat_word = getenv("OS_CHEAT") ? atoi(getenv("OS_CHEAT")) : 0, cheat_diff = 0;
    int result = -1, music_on = 0;
    while (result < 0) {
        /* 0x29e47: the menu plays "music%d" of 0x1f00 = song_for(1), while MUSIC is on */
        if (!shotfile[0] && music_on != g_opt_music) {
            music_on = g_opt_music;
            snd_music("build/dec/MUSIC", music_on ? song_for(1) : 0);
        }
        tick++;
        g_menu_tick = tick;
        g_track_max = unlock ? 11 : g_save.level + 2 > 11 ? 11 : g_save.level + 2;
        g_car_max = (unlock || g_save.bullet) ? 12 : 11;
        if (g_car_max > g_nmenu_car - 1) g_car_max = g_nmenu_car - 1;
        if (!shotfile[0] && pick[0] > g_track_max) pick[0] = g_track_max;
        if (!shotfile[0] && pick[1] > g_car_max) pick[1] = g_car_max;
        g_page_options[OPT_DIFF].max = (unlock || g_save.bullet || cheat_diff) ? 3 : 2;            /* AFTERBURNER */
        if (g_opt_diff > g_page_options[OPT_DIFF].max) g_opt_diff = g_page_options[OPT_DIFF].max;
        /* OS_MENU_KEYS="DEUS..." presses keys by itself, one every 1.2 s, for
           testing: U D L R, E enter, X escape, S save a picture, a-z typed */
        {
            static const char *script; static Uint32 script_t; static int script_on, script_shots;
            if (!script_on) { script_on = 1; script = getenv("OS_MENU_KEYS"); script_t = SDL_GetTicks(); }
            if (script && SDL_GetTicks() - script_t > 1200) {
                script_t = SDL_GetTicks();
                char k = *script;
                if (!k) { result = 0; script = NULL; }
                else {
                    script++;
                    if (k == 'S') {
                        char name[64];
                        snprintf(name, sizeof name, "menu_script_%d.ppm", script_shots++);
                        memcpy(fb, frozen, FB_BYTES);
                        write_ppm(name);
                    } else {
                        SDL_Event e;
                        memset(&e, 0, sizeof e);
                        e.type = SDL_KEYDOWN;
                        e.key.keysym.sym = k == 'U' ? SDLK_UP : k == 'D' ? SDLK_DOWN : k == 'L' ? SDLK_LEFT
                                         : k == 'R' ? SDLK_RIGHT : k == 'E' ? SDLK_RETURN : k == 'X' ? SDLK_ESCAPE
                                         : (SDL_Keycode)k;
                        if(k=='C' && getenv("OS_MENU_CLICK")) {
                            int x,y;
                            if(sscanf(getenv("OS_MENU_CLICK"),"%d,%d",&x,&y)==2) {
                                e.type=SDL_MOUSEBUTTONDOWN;
                                e.button.button=SDL_BUTTON_LEFT;
                                e.button.x=x;e.button.y=y;
                            }
                        }
                        SDL_PushEvent(&e);
                    }
                }
            }
        }
        float dt = 0.04f;
        int steps = 1;
        static float idle;
        if (shotfile[0]) steps = getenv("OS_MENU_STEPS") ? atoi(getenv("OS_MENU_STEPS")) : 100;
        else {
            Uint32 now_t = SDL_GetTicks();
            dt = last_t ? (float)(now_t - last_t) / 1000.0f : 0.02f;
            last_t = now_t;
            if (dt < 0.005f) dt = 0.005f;
            if (dt > 0.1f) dt = 0.1f;
        }
#define MENU_SHOW() do { \
            memcpy(frozen, fb, FB_BYTES); \
            if (fade < 1.0f) g_show_fade = fade; \
            fps_draw(); \
            show_picture(tex); } while (0)
        /* the game's screens: 0 the pages, 2 cars, 3 tracks, 4 the name, 5 championship, 6 records */
        int want = page == 6 ? 5 : page == 8 ? 6 : page == -2 ? 4 : page == -1 ? (screen == 0 ? 3 : 2) : 0;
        /* 0x27f9c: the pages left alone for 30 s (0xedc) give way to the intro again */
        idle = (want == 0 && page != PAGE_GAME && page != PAGE_LAUNCH_OPTIONS && !shotfile[0]) ? idle + dt : 0.0f;
        if (idle > 30.0f && result < 0 && !getenv("OS_NOINTRO") && !getenv("OS_MENU_KEYS")) { idle = 0.0f; result = 2; }
        if (!shotfile[0] && scr_shown >= 0 && (want != scr_shown || result >= 0)) {
            /* 0x29738: the screen that is left goes dark, standing still.  The
               pages' camera pulls away as it does, rolling (0x293e8, 0x294ab) */
            if (scr_shown == 0 && !leaving_set) {
                leaving_set = 1;
                memcpy(g_mc.p0, g_mc.now, sizeof g_mc.p0);
                g_mc.p1[2] = 20000.0f; g_mc.f = 1.0f; g_mc.speed = 0.6f; g_mc.roll = -(float)M_PI;
            }
            fade -= dt * (scr_shown == 0 ? 2.0f : 1.5f);
            if (fade > 0.0f) {
                if (scr_shown == 0) {
                    ms_cam_step(dt);
                    g_mc.roll += dt * (float)M_PI;
                    memcpy(g_pal, pal_main, sizeof g_pal);
                    ms_begin(bg_main);
                    camera c = ms_cam_port();
                    view_setup(&c);
                    ms_letters_draw(&c);
                    ms_logos(0.0f);
                } else memcpy(fb, frozen, FB_BYTES);
                float keep = fade;
                MENU_SHOW();
                memcpy(frozen, fb, 0);
                fade = keep;
                SDL_RenderClear(ren);
                SDL_RenderCopy(ren, tex, NULL, NULL);
                SDL_RenderPresent(ren); res_started();
                SDL_Event ev;
                while (SDL_PollEvent(&ev)) if (ev.type == SDL_QUIT) { result = 0; fade = 0.0f; }
                if (scr_shown != 0) {            /* the still picture is kept undimmed for the next frame */
                    /* frozen was overwritten by MENU_SHOW with the same undimmed picture: nothing to do */
                }
                continue;
            }
            fade = 0.0f; scr_shown = -1; leaving_set = 0;
            if (result >= 0) break;
        }
        if (result >= 0) break;
        if (scr_shown != want) {
            scr_shown = want;
            fade = shotfile[0] ? 1.0f : 0.0f;
            fade_in = want == 0 ? 0.6f : 1.5f;
            ms_enter(want, pick[1], pick[0], name_letter);
            page_sig[0] = 0;
        }
        if (fade < 1.0f) { fade += dt * fade_in; if (fade > 1.0f) fade = 1.0f; }
        if (page == -2 || page == 8) {           /* the name (screen 4), a track's records (screen 6) */
            if (page == -2) {
                memcpy(g_pal, bgpal[1], sizeof g_pal);
                for (int k = 0; k < steps; k++) { ms_ring_step(dt, name_letter); ms_cam_step(dt); }
                ms_begin(bg[1]);
                camera c = ms_cam_port();
                view_setup(&c);
                ms_letters_draw(&c);
                name_draw(NULL, name_pos);
            }
            else {
                if (champ_pic != 100 + rec_track) {
                    char file[64];
                    snprintf(file, sizeof file, "build/dec/GRAF/LOAD%dL.PCX", rec_track + 1);
                    pcx_load(file, bg_champ, pal_champ);
                    champ_pic = 100 + rec_track;
                }
                memcpy(g_pal, pal_champ, sizeof g_pal);
                records_draw(bg_champ, rec_track, rec_sel);
            }
            loaded_screen = -1;
            if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
            MENU_SHOW();
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren); res_started();
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) result = 0;
                if (ev.type != SDL_KEYDOWN) continue;
                int key = ev.key.keysym.sym;
                if (key == SDLK_F12) { write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); }
                if (page == 8) {                 /* 0x283f0, 0x284e0 */
                    CHEAT_KEY(key);
                    if (key == SDLK_UP && rec_sel > 0)   { rec_sel--; snd_play(4); }
                    if (key == SDLK_DOWN && rec_sel < 4) { rec_sel++; snd_play(4); }
                    if (key == SDLK_ESCAPE) { page = 7; snd_play(0); }
                    /* 0x291f7: ENTER on a total that kept its replay plays it */
                    if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && g_save.t[rec_track].rpl[rec_sel]) {
                        replay_name(rplfile, sizeof rplfile, rec_track + 1, g_save.t[rec_track].rpl[rec_sel]);
                        if (replay_head_read(rplfile, &rplhead)) {
                            pick[0] = rplhead.track - 1 + (rplhead.reverse ? 6 : 0); pick[1] = rplhead.car;
                            mode = 1; result = 1; snd_play(3);
                        } else rplfile[0] = 0;
                    }
                    continue;
                }
                CHEAT_KEY(key);
                /* 0x284c1, 0x283d1: UP / DOWN go from letter to letter; 0x28696,
                   0x2882e: LEFT / RIGHT turn the alphabet.  ONE alphabet position
                   serves all three letters, as in the game */
                if (key == SDLK_UP && name_pos > 0)   { name_pos--; snd_play(5); }
                if (key == SDLK_DOWN && name_pos < 2) { name_pos++; snd_play(5); }
                if ((key == SDLK_LEFT || key == SDLK_RIGHT) && g_mc.f < 0.1f) {      /* 0x28819: one step at a time */
                    name_letter += key == SDLK_RIGHT ? 1 : -1;
                    if (name_letter < 0) name_letter = 25;
                    if (name_letter > 25) name_letter = 0;
                    g_save.name[name_pos] = (char)('A' + name_letter);
                    float a = (float)name_letter * -0.24166098f;       /* the camera walks round to it */
                    ms_cam_go(sinf(a) * 4500.0f, 1800.0f, cosf(a) * 4500.0f, (float)name_letter * 0.24166098f);
                }
                if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {   /* 0x29005 */
                    save_write();
                    page = next_page; screen = next_screen; snd_play(0);
                }
                if (key == SDLK_ESCAPE) { page = name_from; snd_play(0); }         /* 0x282fa: the page it was called from */
            }
            continue;
        }
        if (page == 6) {                         /* a championship stage */
            champ_stage st = champ_stage_at(g_ch.stage);
            if (champ_pic != st.pic) {
                char file[64];
                snprintf(file, sizeof file, "build/dec/GRAF/CHAMP%dL.PCX", st.pic);
                pcx_load(file, bg_champ, pal_champ);
                champ_pic = st.pic;
            }
            memcpy(g_pal, pal_champ, sizeof g_pal);
            champ_draw(bg_champ, shotfile[0] ? 0 : tick * 2);
            loaded_screen = -1;
            if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
            MENU_SHOW();
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren); res_started();
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) result = 0;
                if (ev.type != SDL_KEYDOWN) continue;
                switch (ev.key.keysym.sym) {
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: {
                    int what = champ_enter();
                    if (what == 1) { page = -1; screen = 1; snd_play(0); }          /* 0x291ae: the car, before every race */
                    else if (what == 2) page = 0;
                    break;
                }
                case SDLK_ESCAPE: page = 0; break;
                case SDLK_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
                default: break;
                }
            }
            continue;
        }
        if (page >= 0) {
            const menu_item *items = page == 0 ? g_page_main : page == 1 ? g_page_options
                                   : page == 2 ? g_page_special : page == 7 ? g_page_records : page == PAGE_GAME ? g_page_game : page == PAGE_LAUNCH_OPTIONS ? g_page_launch_options : g_page_attack;
            int n = page == 0 ? 5 : page == 1 ? OPT_LINES : page == 2 ? 3 : page == 7 ? 6 : page == PAGE_GAME ? launcher_entries() : page == PAGE_LAUNCH_OPTIONS ? 5 : 2;      /* 3 and 5: NEW / RESUME; the game's two */
            memcpy(g_pal, pal_main, sizeof g_pal);
            {
                /* a page, or a line of it, that is not what the cubes spell: they
                   turn away and the new ones take their place (0x29838) */
                char sig[512] = "";
                for (int i = 0; i < n; i++) {
                    strncat(sig, g_menu_text[items[i].line + (items[i].value ? *items[i].value : 0)], 40);
                    strcat(sig, "|");
                }
                if(page==PAGE_LAUNCH_OPTIONS && g_ms_shown==page && strcmp(sig,page_sig)) {ms_options_update();strcpy(page_sig,sig);}
                if (strcmp(sig, page_sig)) {
                    if (g_ms_shown == -1 || shotfile[0]) {
                        ms_page_build(items, n, sel[page], 1);
                        g_ms_shown = page; g_ms_leaving = 0; strcpy(page_sig, sig);
                    } else g_ms_leaving = 1;
                }
                for (int k = 0; k < steps; k++) {
                    if (ms_page_step(dt, sel[page]) && g_ms_leaving) {
                        ms_page_build(items, n, sel[page], 0);
                        g_ms_shown = page; g_ms_leaving = 0; strcpy(page_sig, sig);
                    }
                    ms_cam_step(dt);
                }
                ms_begin(bg_main);
                camera c = ms_cam_port();
                /* Centre the launcher below the original logos without shrinking its rows. */
                if(page==PAGE_GAME)c.z=0.0f;
                if(page==PAGE_LAUNCH_OPTIONS){c.y=LAUNCH_OPTIONS_DEPTH;c.z=0.0f;}
                view_setup(&c);
                ms_letters_draw(&c);
                for (int k = 0; k < steps; k++) ms_logos(dt);
                /* 0x2df38: the game's own word for what the port cannot do either */
                if (net_msg && (tick * 2 & 0x7f) < 0x48) hud_text_centred(0xbe, g_menu_text[55], 0, 2);
            }
            loaded_screen = -1;
            if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
            MENU_SHOW();
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren); res_started();
            if (page == PAGE_GAME && !traced_launcher && getenv("OS_MENU_TRACE")) {
                fprintf(stderr, "launcher displayed: selected=%d rows=%d\n", sel[page], n);
                traced_launcher = 1;
            }
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) result = 0;
                if(ev.type==SDL_MOUSEBUTTONDOWN && ev.button.button==SDL_BUTTON_LEFT &&
                   (page==PAGE_GAME || page==PAGE_LAUNCH_OPTIONS)) {
                    /* SDL_RenderSetLogicalSize already converts mouse coordinates. */
                    float my=(float)ev.button.y;
                    float best=32.0f;int row=-1;
                    for(int k=0;k<MS_LETTERS;k++)if(g_ml[k].used) {
                        const ms_letter *letter=&g_ml[k];
                        float depth=(page==PAGE_LAUNCH_OPTIONS?LAUNCH_OPTIONS_DEPTH:4100.0f)-letter->pos[2];
                        if(depth<=0)continue;
                        float y=(0.5f-letter->pos[1]*GAME_FOCAL/(200.0f*depth))*720.0f;
                        float distance=fabsf(my-y);
                        if(distance<best){best=distance;row=g_ml[k].line;}
                    }
                    if(row<0 || row>=n)continue;
                    sel[page]=row;ev.type=SDL_KEYDOWN;ev.key.keysym.sym=SDLK_RETURN;
                }
                if (ev.type != SDL_KEYDOWN) continue;
                const menu_item *it = &items[sel[page]];
                idle = 0.0f;
                CHEAT_KEY(ev.key.keysym.sym);
                switch (ev.key.keysym.sym) {
                /* sounds: 1 from line to line (0x283ca); 0 into a page, 3 into a
                   game (0x28b5f, 0x28ba2); 2 for an option and 0 for ESC are the
                   port's reading of 0x28df0 and 0x280ec */
                case SDLK_UP:   if (sel[page] > 0) { sel[page]--; snd_play(1); net_msg = 0; } break;         /* 0x2848e: no wrap */
                case SDLK_DOWN: if (sel[page] < n - 1) { sel[page]++; snd_play(1); net_msg = 0; } break;
                case SDLK_LEFT:
                    if (it->value && it->works) { *it->value = (*it->value + it->max) % (it->max + 1); snd_play(2); }
                    break;
                case SDLK_RIGHT: case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
                    if (page == 0 && it->line == 3) net_msg = 1;     /* NETWORK GAME: "NETWORK NOT FOUND" (0x20984 = 2) */
                    if (!it->works) break;
                    snd_play(it->value ? 2 : (page == 0 && (it->line == 1 || it->line == 2 || it->line == 4)) || page == 1
                                             || (page == 2 && it->line == 28) || page == 7 ? 0 : 3);
                    if (it->value) *it->value = (*it->value + 1) % (it->max + 1);   /* 0x297d4 */
                    else if(page==PAGE_LAUNCH_OPTIONS) {
                        if(sel[page]==4){page=PAGE_GAME;break;}
                        if(sel[page]==0)g_launch.res=!g_launch.res;
                        if(sel[page]==1)g_launch.colors=!g_launch.colors;
                        if(sel[page]==2 && os_3dfx_available())g_launch.renderer=!g_launch.renderer;
                        if(sel[page]==3) {
                            int next=g_launch.backend==OS_BACKEND_OPENGL?OS_BACKEND_METAL:OS_BACKEND_OPENGL;
                            if(!os_gpu_backend_available(next))break;
                            g_launch.backend=next;
                        }
                        launcher_settings_save();launcher_options_text();
                    }
                    else if(page==PAGE_GAME && it->line==79)page=PAGE_LAUNCH_OPTIONS;
                    else if (page == PAGE_GAME) {                     /* the port's: the game chosen, kept, and begun */
                        const os_launch_profile*profile=NULL;
                        for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)if(os_launch_profiles[i].label==it->line){profile=os_launch_profiles+i;break;}
                        if(!profile)break;
                        g_cfg.game = profile->saved_id;
                        cfg_save();
                        setenv("OS_GAME_CHOSEN", "1", 1);
                        unsetenv("OS_INTRO_DONE");
                        launcher_settings_save();
                        setenv("OS_RES",g_launch.res?"high":"low",1);
                        os_select_renderer(profile->game==OS_GAME_SCREAMER?0:g_launch.renderer,
                                           profile->game==OS_GAME_SCREAMER?0:g_launch.colors);
                        if(g_launch.backend!=os_backend()) {
                            SDL_DestroyTexture(os_slot(2));SDL_DestroyRenderer(os_slot(1));SDL_DestroyWindow(os_slot(0));
                            os_slot_set(2,NULL);os_slot_set(1,NULL);os_slot_set(0,NULL);
                        }
                        os_select_backend(g_launch.backend);
                        os_select_backend(os_backend()); /* launcher selection survives each game's defaults */
                        os_select_game(profile->game);
                        res_started();
                        os_go(1, NULL, NULL);
                    }
                    else if (page == 1 && it->line == 21) page = 7;                 /* VIEW RECORDS */
                    else if (page == 7) { rec_track = it->line - 31; rec_sel = 0; page = 8; }   /* 0x2c844 */
                    /* every game starts with ENTER YOUR NAME, which then goes on
                       to the screen put aside at 0x1d234 (0x28b80 .. 0x28cba) */
                    else if ((name_from = page) == 0 && it->line == 0) { mode = 1; page = -2; next_page = -1; next_screen = 0; }
                    else if (page == 0 && it->line == 1) page = 5;
                    else if (page == 0 && it->line == 2) page = 2;
                    else if (page == 5 && it->line == 24) {            /* NEW (0x28c6b): the name, the welcome, the car */
                        champ_new(); mode = 2; page = -2; next_page = 6;
                    } else if (page == 5) {                            /* RESUME: the screen before the last race (0x28c9e) */
                        champ_load(); g_ch.stage = g_ch.prev; mode = 2; page = -2; next_page = 6;
                    }
                    else if (page == 0 && it->line == 4) page = 1;
                    else if (page == 2 && it->line == 28) page = 3;
                    else if (page == 2) { mode = it->line == 29 ? MODE_CONES : MODE_SLALOM; page = -2; next_page = -1; next_screen = 0; }
                    else if (page == 3) { mode = MODE_ATTACK; resume = it->line == 25; page = -2; next_page = -1; next_screen = 0; }
                    break;
                case SDLK_ESCAPE: snd_play(0); if (page == 3) page = 2; else if (page == 7) page = 1; else if(page==PAGE_LAUNCH_OPTIONS)page=PAGE_GAME; else if (page == PAGE_GAME) result = 0;
                                  else if (page != 0) page = 0;
                                  else { result = 0; os_return_to_launcher(); }
                                  break;
                case SDLK_F11:
                    SDL_SetWindowFullscreen(win, (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP)
                                                 ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                    break;
                case SDLK_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
                default: break;
                }
            }
            continue;
        }
        if (loaded_screen != screen || loaded_pick != pick[screen]) {
            char file[128];
            if (screen == 0) snprintf(file, sizeof file, "build/dec/MENU/AMAP%d.3DX", pick[0] % 6 + 1);
            else snprintf(file, sizeof file, "build/dec/MENU/A%s.3DX", specs[pick[1]].name);
            (void)file; (void)model;
            loaded_screen = screen; loaded_pick = pick[screen];
        }
        {
            /* 0x2ca10 / 0x2cb88: the whole row is there, each one turning on the
               spot (a quarter turn a second the cars, half that the tracks) */
            static car_pose still;
            memcpy(g_pal, screen == 0 ? bgpal[0] : pal_cars, sizeof g_pal);
            for (int k = 0; k < steps; k++) {
                g_ms_turn_car += dt * 1.5707964f; if (g_ms_turn_car >= 6.2831855f) g_ms_turn_car = 0.0f;
                g_ms_turn_map += dt * 0.7853982f; if (g_ms_turn_map >= 6.2831855f) g_ms_turn_map = 0.0f;
                ms_cam_step(dt);
            }
            ms_begin(screen == 0 ? bg[0] : bg_cars);
            camera c = ms_cam_port();
            view_setup(&c);
            if (screen == 0) {
                for (int i = 0; i < 12; i++)
                    if (g_ms_map_ok[i % 6] && abs(i - pick[0]) <= 1)
                        ms_draw(&g_ms_map[i % 6], (float)i * -40000.0f, 0.0f, 2900.0f, 0.0f, g_ms_turn_map, 0.0f,
                                0x6000, NULL, &c);
            } else {
                for (int i = 0; i < g_nmenu_car; i++) {
                    int model_no = atoi(specs[i].name + 4) % 7;
                    if (g_ms_car_ok[model_no] && abs(i - pick[1]) <= 2)
                        ms_draw(&g_ms_car[model_no], (float)i * -4000.0f, 0.0f, 2900.0f, 0.0f, g_ms_turn_car, 0.0f,
                                specs[i].livery | 0x6000, &still, &c);
                }
            }
            menu_frame(screen, pick[screen], turn, NULL, NULL, 0);
        }
        if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
        MENU_SHOW();
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren); res_started();
        turn += 0.012f;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) result = 0;
            if (ev.type != SDL_KEYDOWN) continue;
            int max = screen == 0 ? g_track_max : g_car_max;
            int key0 = ev.key.keysym.sym;
            /* 0x28fd5, 0x28255: leaving the track screen, the new track has been seen */
            if (screen == 0 && (key0 == SDLK_RETURN || key0 == SDLK_KP_ENTER || key0 == SDLK_SPACE || key0 == SDLK_ESCAPE)
                && g_save.seen != g_save.level) { g_save.seen = g_save.level; save_write(); }
            CHEAT_KEY(key0);
            switch (ev.key.keysym.sym) {
            /* 0x2859e .. 0x287cd: not until the camera is most of the way to the last one */
            case SDLK_LEFT: case SDLK_RIGHT: {
                int to = pick[screen] + (ev.key.keysym.sym == SDLK_RIGHT ? 1 : -1);
                if (to < 0 || to > max || g_mc.f >= 0.8f) break;
                pick[screen] = to; snd_play(6);
                ms_cam_go((float)to * (screen == 0 ? -40000.0f : -4000.0f), g_mc.p1[1], g_mc.p1[2], 0.0f);
                break;
            }
            case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
                snd_play(0);
                if (screen == 0) screen = 1;
                else if (mode == 2) { pick[0] = champ_stage_at(g_ch.stage).race; g_ch.car = pick[1]; champ_save(); result = 1; }  /* 0x28f22 */
                else result = 1;
                break;
            /* 0x2821e: back from the tracks is the name screen */
            case SDLK_ESCAPE: if (mode == 2) page = 6; else if (screen == 1) screen = 0;
                              else { page = -2; next_page = -1; next_screen = 0; } break;
            case SDLK_F11:
                SDL_SetWindowFullscreen(win, (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP)
                                             ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                break;
            case SDLK_F12: {
                static int shots = 0;
                char name[64];
                snprintf(name, sizeof name, "menu_%03d.ppm", shots++);
                write_ppm(name);
                printf("saved %s\n", name);
                break;
            }
            default: break;
            }
        }
    }
    (void)tex; (void)ren; (void)win;         /* the window stays: it is the program's, not the menu's */
    *track = pick[0] + 1;
    *car = pick[1];
    {
        static const char *laps[4] = { "3", "5", "10", "25" };
        if (!shotfile[0] && !getenv("OS_MENU_KEYS")) {
            g_cfg.detail = g_opt_detail;
            if (result == 1 && !rplfile[0]) { g_cfg.car = pick[1]; if (mode != 2) g_cfg.track = pick[0]; }
            g_cfg.diff = g_opt_diff; g_cfg.laps = g_opt_laps; g_cfg.speech = g_opt_speech; g_cfg.music = g_opt_music;
            cfg_save();
        }
        setenv("OS_FROM_RACE_OPTS", "1", 1);
        char lines[96];
        snprintf(lines, sizeof lines, "%d,%d,%d,%d,%d,%d,%d,%d", sel[0], sel[1], sel[2], sel[3], sel[4], sel[5], sel[6], sel[7]);
        setenv("OS_MENU_LINES", lines, 1);
        setenv("OS_LAPS", laps[g_opt_laps & 3], 1);
        char diff[8];
        snprintf(diff, sizeof diff, "%d", g_opt_diff == 3 ? 4 : g_opt_diff);     /* 0x2a131: the fourth is file E */
        setenv("OS_DIFF", diff, 1);
        if (g_opt_speech) unsetenv("OS_NOSPEECH"); else setenv("OS_NOSPEECH", "1", 1);
        if (g_opt_music) unsetenv("OS_NOMUSIC"); else setenv("OS_NOMUSIC", "1", 1);
        if (mode == MODE_CONES) setenv("OS_MODE", "cones", 1);
        else if (mode == MODE_SLALOM) setenv("OS_MODE", "slalom", 1);
        else if (mode == MODE_ATTACK) setenv("OS_MODE", "attack", 1);
        else unsetenv("OS_MODE");
        if (mode == MODE_ATTACK && resume) setenv("OS_GHOST", "1", 1); else unsetenv("OS_GHOST");
        if (mode == 2 && result == 1) {          /* 0x28ef6: three laps, the league's opponents */
            static const char *file[4] = { "0", "1", "2", "4" };
            setenv("OS_KEEP_DIFF", diff, 1);
            setenv("OS_KEEP_LAPS", laps[g_opt_laps & 3], 1);
            setenv("OS_DIFF", file[champ_stage_at(g_ch.stage).league & 3], 1);
            setenv("OS_LAPS", "3", 1);
            setenv("OS_CHAMP", "1", 1);
        } else { unsetenv("OS_CHAMP"); unsetenv("OS_KEEP_DIFF"); unsetenv("OS_KEEP_LAPS"); }
        char word[16];
        snprintf(word, sizeof word, "%d", cheat_word);
        setenv("OS_CHEAT", word, 1);
        if (rplfile[0] && result == 1) {         /* a record's replay: the race as it was */
            char v[16];
            setenv("OS_KEEP_DIFF", diff, 1);
            setenv("OS_KEEP_LAPS", laps[g_opt_laps & 3], 1);
            setenv("OS_KEEP_CHEAT", word, 1);
            snprintf(v, sizeof v, "%d", rplhead.diff);  setenv("OS_DIFF", v, 1);
            snprintf(v, sizeof v, "%d", rplhead.laps);  setenv("OS_LAPS", v, 1);
            snprintf(v, sizeof v, "%d", rplhead.cheat); setenv("OS_CHEAT", v, 1);
            setenv("OS_REPLAYFILE", rplfile, 1);
        } else unsetenv("OS_REPLAYFILE");
    }
    snd_close();
    return result;
}
