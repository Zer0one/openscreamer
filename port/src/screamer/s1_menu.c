/*
 * s1_menu.c - Screamer's menu.  It also shows the launcher's pages, as more of its own:
 * what they say and do is in launcher/launcher_pages.c.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/keys.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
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
#include "launcher/launcher_pages.h"
#include "launcher/launcher_settings.h"

#define MENU_CARS 16
typedef struct { char name[24]; int gearbox, kmh, grip, accel; } menu_car;
static menu_car g_menu_car[MENU_CARS];
static int      g_nmenu_car;
static char     g_menu_track[12][24];             /* 7..12: the same six, driven the other way */
char     g_menu_text[94][40];
/* 0x287a8 / 0x28726: the last track and the last car that can be chosen */
static int      g_track_max = 5, g_car_max = 12, g_menu_tick;

static void s1_menu_frame(int screen, int pick, float turn, const uint8_t *bg, mesh *model, int livery)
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
static const s1_menu_item g_page_main[] = {
    { 0, 1, NULL, 0 }, { 1, 1, NULL, 0 }, { 2, 1, NULL, 0 }, { 3, 0, NULL, 0 }, { 4, 1, NULL, 0 },
};
static const s1_menu_item g_page_special[] = {      /* the game's page 4 */
    { 28, 1, NULL, 0 }, { 29, 1, NULL, 0 }, { 30, 1, NULL, 0 },
};
static const s1_menu_item g_page_attack[] = {       /* the game's page 3: NEW / RESUME */
    { 24, 1, NULL, 0 }, { 25, 1, NULL, 0 },
};
static s1_menu_item g_page_options[] = {            /* the difficulty's highest value is 0x2081c */
    /* the first line is the game's DETAIL option (how far it draws: see g_far_z); the port adds a
       fourth value, ULTRA (texts 62..65 are the port's: see menu_texts).  The picture's size is
       the launcher's SCREEN */
    { 62, 1, &g_opt_detail, 3 },
#define OPT_DIFF 1
#define OPT_LINES 6
    { 8, 1, &g_opt_diff, 2 }, { 13, 1, &g_opt_laps, 3 },
    { 17, 1, &g_opt_speech, 1 }, { 19, 1, &g_opt_music, 1 }, { 21, 1, NULL, 0 },
};
static const s1_menu_item g_page_records[] = {      /* the game's page 6: a track's records */
    { 31, 1, NULL, 0 }, { 32, 1, NULL, 0 }, { 33, 1, NULL, 0 }, { 34, 1, NULL, 0 }, { 35, 1, NULL, 0 }, { 36, 1, NULL, 0 },
};

static const int g_laps_of[4] = { 3, 5, 10, 25 };       /* LAP NUMBER's four values */

void s1_menu_settings(s1_race_order *order)
{
    const s1_kept *kept = s1_kept_get();
    if (!kept->menu.there) return;
    order->difficulty = kept->menu.difficulty == 3 ? 4 : kept->menu.difficulty;
    order->laps = g_laps_of[kept->menu.laps & 3];
    order->cheat = kept->menu.cheat;
    order->speech = kept->menu.speech != 0;
    order->music = kept->menu.music != 0;
}

/* returns 1 with the order for a race (its track 1..12, its car a row of CARS_DATA), 2 with the
   intro's, 0 to quit */
int s1_menu_run(s1_race_order *order)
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
    launcher_texts();
    s1_car_spec specs[S1_CAR_SPECS_MAX];
    int nspec = s1_cars_dtr_load(specs, S1_CAR_SPECS_MAX, "build/dec/GEN/CARS.DTR");
    if (g_nmenu_car > nspec) g_nmenu_car = nspec;

    g_fnt_file = "build/dec/GRAF/MENUL.FNT";
    g_spr_file = "build/dec/GRAF/MENUL.SPR";
    hud_load();
    mlb_load("build/dec/MENU/MENU.MLB");
    if (!pcx_load("build/dec/GRAF/MENU3L.PCX", bg[0], bgpal[0]) ||
        !pcx_load("build/dec/GRAF/MENU2L.PCX", bg[1], bgpal[1]) || !g_nfont || !g_nmenu_car) {
        host_error("menu: its files are missing under build/dec (GRAF, MENU, LOCAL)\n", NULL);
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
    s1_ms_load(specs, nspec);
    int scr_shown = -1, leaving_set = 0;
    float fade = 0.0f, fade_in = 0.6f;
    char page_sig[512] = "";
    uint32_t last_t = 0;
    int screen = 0, pick[2] = { 0, 0 }, loaded_screen = -1, loaded_pick = -1;
    /* pages 5 and 6 are the championship: NEW / RESUME, and its stage screens */
    int page = 0, sel[12] = { 0 }, mode = 1, resume = 0, tick = 0;
    s1_kept *kept = s1_kept_get();
    if (launcher_open(&page, sel)) { }
    else if (kept->menu.there)                 /* 0x1fb04: each page keeps its line while the game runs */
        memcpy(sel, kept->menu.line, sizeof kept->menu.line);
    pick[0] = g_cfg.track; pick[1] = g_cfg.car;  /* 0x203c4, 0x203c0: and the last track and car, from one day to the next (CHOICE.DAT) */
    static uint8_t bg_champ[FB_MAXW * FB_MAXH];
    static uint32_t pal_champ[256];
    int champ_pic = -1;
    s1_champ_texts();
    if (kept->back && kept->order.championship) {        /* back from a championship race */
        s1_champ_load();
        if (kept->result.there) s1_champ_result(kept->result.rank, kept->result.time, kept->result.over);
        mode = 2; page = 6;
    }            /* page 0 main, 1 options, -1 = the selection screens */
    kept->back = 0;
    s1_save_load();
    /* OS_UNLOCK=1: everything open, for testing (not saved) */
    int unlock = getenv("OS_UNLOCK") != NULL;
    int name_pos = 0, name_letter = g_save.name[0] - 'A', next_page = -1, next_screen = 0, name_from = 0, rec_track = 0, rec_sel = 0;
    /* the options: as the menu left them; its first time as the settings file has them, with
       what the run's switches ask over that (OS_DIFF, OS_LAPS, OS_NOMUSIC: a first value, which
       the page then changes) */
    g_opt_detail = g_cfg.detail;
    if (kept->menu.there) {
        g_opt_diff = kept->menu.difficulty; g_opt_laps = kept->menu.laps;
        g_opt_speech = kept->menu.speech; g_opt_music = kept->menu.music;
    } else {
        g_opt_diff = g_cfg.diff; g_opt_laps = g_cfg.laps;
        if (getenv("OS_DIFF")) { g_opt_diff = atoi(getenv("OS_DIFF")); if (g_opt_diff > 3) g_opt_diff = 3; }
        if (getenv("OS_LAPS")) {
            int l = atoi(getenv("OS_LAPS"));
            g_opt_laps = l == 5 ? 1 : l == 10 ? 2 : l == 25 ? 3 : 0;
        }
        g_opt_speech = g_cfg.speech;
        g_opt_music = getenv("OS_NOMUSIC") ? 0 : g_cfg.music;
    }
    if (getenv("OS_MENU_PAGE")) { page = atoi(getenv("OS_MENU_PAGE")); if (page > PAGE_GAME) page = PAGE_GAME; }
    if (getenv("OS_REC_TRACK")) rec_track = atoi(getenv("OS_REC_TRACK")) % 6;
    if (getenv("OS_CHAMP_STAGE")) { s1_champ_new(); g_ch.stage = atoi(getenv("OS_CHAMP_STAGE")); g_ch.pos[0] = 2; g_ch.pts[0] = 7; g_ch.time[0] = 151.37f; }
    float turn = 0.0f;
    const char *shot = getenv("OS_MENU_SHOT");          /* "screen,pick,file": one frame, no window */
    char shotfile[256] = "";
    if (shot && sscanf(shot, "%d,%d,%255s", &screen, &pick[1], shotfile) == 3) {
        if (!getenv("OS_MENU_PAGE")) page = -1;
        pick[0] = pick[1];
        if (screen == 0 && pick[0] > 11) pick[0] = 11;
        turn = getenv("OS_MENU_TURN") ? (float)atof(getenv("OS_MENU_TURN")) : 0.9f;
    }

    if (!shotfile[0]) {
        if (!host_window()) return 0;
        host_title("OpenScreamer");
        if (!host_picture(FB_W, FB_H) && g_s == 2) res_fail("the window for it could not be made");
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
        if ((k) >= 'a' && (k) <= 'z') { \
            int fits = 0; \
            if (ntyped < 5) typed[ntyped++] = (char)('A' + ((k) - 'a')); \
            typed[ntyped] = 0; \
            for (int c_ = 0; c_ < 9; c_++) { \
                if (strncmp(cheat[c_].word, typed, (size_t)ntyped)) continue; \
                fits = 1; \
                if (ntyped < 5) continue; \
                if (cheat[c_].what == 0) { g_save.bullet = cheat[c_].value; s1_save_write(); } \
                if (cheat[c_].what == 1) { g_save.level = cheat[c_].value; s1_save_write(); } \
                if (cheat[c_].what == 2) cheat_word = cheat[c_].flip ? cheat_word ^ cheat[c_].value : cheat[c_].value; \
                if (cheat[c_].what == 3) { g_opt_diff = cheat[c_].value; cheat_diff = 1; } \
                snd_play(8); \
                printf("cheat: %s\n", cheat[c_].word); fflush(stdout); \
                ntyped = 0; \
            } \
            if (!fits) ntyped = 0; \
        } } while (0)
    int net_msg = 0;
    const char *rpl_msg = NULL;               /* why a record's replay is not played */
    char typed[8] = "", rplfile[128] = "";
    s1_replay_head rplhead;
    int ntyped = 0, cheat_word = kept->menu.there ? kept->menu.cheat : getenv("OS_CHEAT") ? atoi(getenv("OS_CHEAT")) : 0, cheat_diff = 0;
    int result = -1, music_on = 0;
    while (result < 0) {
        /* 0x29e47: the menu plays "music%d" of 0x1f00 = s1_song_for(1), while MUSIC is on */
        if (!shotfile[0] && music_on != g_opt_music) {
            music_on = g_opt_music;
            snd_music("build/dec/MUSIC", music_on ? s1_song_for(1) : 0);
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
            static const char *script; static uint32_t script_t; static int script_on, script_shots;
            if (!script_on) { script_on = 1; script = getenv("OS_MENU_KEYS"); script_t = (uint32_t)host_ms(); }
            if (script && (uint32_t)host_ms() - script_t > 1200) {
                script_t = (uint32_t)host_ms();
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
                        int x, y;
                        if (k == 'C' && getenv("OS_MENU_CLICK") && sscanf(getenv("OS_MENU_CLICK"), "%d,%d", &x, &y) == 2)
                            host_post_click(x, y);
                        else host_post_key(k == 'U' ? OS_KEY_UP : k == 'D' ? OS_KEY_DOWN : k == 'L' ? OS_KEY_LEFT
                                         : k == 'R' ? OS_KEY_RIGHT : k == 'E' ? OS_KEY_RETURN : k == 'X' ? OS_KEY_ESCAPE : k);
                    }
                }
            }
        }
        float dt = 0.04f;
        int steps = 1;
        static float idle;
        if (shotfile[0]) steps = getenv("OS_MENU_STEPS") ? atoi(getenv("OS_MENU_STEPS")) : 100;
        else {
            uint32_t now_t = (uint32_t)host_ms();
            dt = last_t ? (float)(now_t - last_t) / 1000.0f : 0.02f;
            last_t = now_t;
            if (dt < 0.005f) dt = 0.005f;
            if (dt > 0.1f) dt = 0.1f;
        }
#define MENU_SHOW() do { \
            memcpy(frozen, fb, FB_BYTES); \
            if (fade < 1.0f) g_show_fade = fade; \
            fps_draw(); \
            show_picture(); } while (0)
        /* the game's screens: 0 the pages, 2 cars, 3 tracks, 4 the name, 5 championship, 6 records */
        int want = page == 6 ? 5 : page == 8 ? 6 : page == -2 ? 4 : page == -1 ? (screen == 0 ? 3 : 2) : 0;
        /* 0x27f9c: the pages left alone for 30 s (0xedc) give way to the intro again */
        idle = (want == 0 && !launcher_is_page(page) && !shotfile[0]) ? idle + dt : 0.0f;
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
                    s1_ms_cam_step(dt);
                    g_mc.roll += dt * (float)M_PI;
                    memcpy(g_pal, pal_main, sizeof g_pal);
                    s1_ms_begin(bg_main);
                    camera c = s1_ms_cam_port();
                    view_setup(&c);
                    s1_ms_letters_draw(&c);
                    s1_ms_logos(0.0f);
                } else memcpy(fb, frozen, FB_BYTES);
                float keep = fade;
                MENU_SHOW();
                memcpy(frozen, fb, 0);
                fade = keep;
                host_present(); res_started();
                os_event ev;
                while (host_poll(&ev)) if (ev.type == OS_EVENT_QUIT) { result = 0; fade = 0.0f; }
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
            s1_ms_enter(want, pick[1], pick[0], name_letter);
            page_sig[0] = 0;
        }
        if (fade < 1.0f) { fade += dt * fade_in; if (fade > 1.0f) fade = 1.0f; }
        if (page == -2 || page == 8) {           /* the name (screen 4), a track's records (screen 6) */
            if (page == -2) {
                memcpy(g_pal, bgpal[1], sizeof g_pal);
                for (int k = 0; k < steps; k++) { s1_ms_ring_step(dt, name_letter); s1_ms_cam_step(dt); }
                s1_ms_begin(bg[1]);
                camera c = s1_ms_cam_port();
                view_setup(&c);
                s1_ms_letters_draw(&c);
                s1_name_draw(NULL, name_pos);
            }
            else {
                if (champ_pic != 100 + rec_track) {
                    char file[64];
                    snprintf(file, sizeof file, "build/dec/GRAF/LOAD%dL.PCX", rec_track + 1);
                    pcx_load(file, bg_champ, pal_champ);
                    champ_pic = 100 + rec_track;
                }
                memcpy(g_pal, pal_champ, sizeof g_pal);
                s1_records_draw(bg_champ, rec_track, rec_sel);
                /* the port's words, said as the game says NETWORK NOT FOUND */
                if (rpl_msg && (tick * 2 & 0x7f) < 0x48) hud_text_centred(0xbe, rpl_msg, 0, 2);
            }
            loaded_screen = -1;
            if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
            MENU_SHOW();
            host_present(); res_started();
            os_event ev;
            while (host_poll(&ev)) {
                if (ev.type == OS_EVENT_QUIT) result = 0;
                if (ev.type != OS_EVENT_KEY_DOWN) continue;
                int key = ev.key;
                if (key == OS_KEY_F12) { write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); }
                if (page == 8) {                 /* 0x283f0, 0x284e0 */
                    CHEAT_KEY(key);
                    if (key == OS_KEY_UP && rec_sel > 0)   { rec_sel--; snd_play(4); rpl_msg = NULL; }
                    if (key == OS_KEY_DOWN && rec_sel < 4) { rec_sel++; snd_play(4); rpl_msg = NULL; }
                    if (key == OS_KEY_ESCAPE) { page = 7; snd_play(0); rpl_msg = NULL; }
                    /* 0x291f7: ENTER on a total that kept its replay plays it */
                    if ((key == OS_KEY_RETURN || key == OS_KEY_KP_ENTER) && g_save.t[rec_track].rpl[rec_sel]) {
                        s1_replay_name(rplfile, sizeof rplfile, rec_track + 1, g_save.t[rec_track].rpl[rec_sel]);
                        const s1_replay_state kept_replay = s1_replay_head_read(rplfile, &rplhead);
                        if (kept_replay == S1_REPLAY_GOOD) {
                            pick[0] = rplhead.track - 1 + (rplhead.reverse ? 6 : 0); pick[1] = rplhead.car;
                            mode = 1; result = 1; snd_play(3);
                        } else {
                            rpl_msg = kept_replay == S1_REPLAY_OLD ? "REPLAY OF AN OLDER VERSION" : "REPLAY NOT FOUND";
                            rplfile[0] = 0;
                        }
                    }
                    continue;
                }
                CHEAT_KEY(key);
                /* 0x284c1, 0x283d1: UP / DOWN go from letter to letter; 0x28696,
                   0x2882e: LEFT / RIGHT turn the alphabet.  ONE alphabet position
                   serves all three letters, as in the game */
                if (key == OS_KEY_UP && name_pos > 0)   { name_pos--; snd_play(5); }
                if (key == OS_KEY_DOWN && name_pos < 2) { name_pos++; snd_play(5); }
                if ((key == OS_KEY_LEFT || key == OS_KEY_RIGHT) && g_mc.f < 0.1f) {      /* 0x28819: one step at a time */
                    name_letter += key == OS_KEY_RIGHT ? 1 : -1;
                    if (name_letter < 0) name_letter = 25;
                    if (name_letter > 25) name_letter = 0;
                    g_save.name[name_pos] = (char)('A' + name_letter);
                    float a = (float)name_letter * -0.24166098f;       /* the camera walks round to it */
                    s1_ms_cam_go(sinf(a) * 4500.0f, 1800.0f, cosf(a) * 4500.0f, (float)name_letter * 0.24166098f);
                }
                if (key == OS_KEY_RETURN || key == OS_KEY_KP_ENTER || key == OS_KEY_SPACE) {   /* 0x29005 */
                    s1_save_write();
                    page = next_page; screen = next_screen; snd_play(0);
                }
                if (key == OS_KEY_ESCAPE) { page = name_from; snd_play(0); }         /* 0x282fa: the page it was called from */
            }
            continue;
        }
        if (page == 6) {                         /* a championship stage */
            s1_champ_stage st = s1_champ_stage_at(g_ch.stage);
            if (champ_pic != st.pic) {
                char file[64];
                snprintf(file, sizeof file, "build/dec/GRAF/CHAMP%dL.PCX", st.pic);
                pcx_load(file, bg_champ, pal_champ);
                champ_pic = st.pic;
            }
            memcpy(g_pal, pal_champ, sizeof g_pal);
            s1_champ_draw(bg_champ, shotfile[0] ? 0 : tick * 2);
            loaded_screen = -1;
            if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
            MENU_SHOW();
            host_present(); res_started();
            os_event ev;
            while (host_poll(&ev)) {
                if (ev.type == OS_EVENT_QUIT) result = 0;
                if (ev.type != OS_EVENT_KEY_DOWN) continue;
                switch (ev.key) {
                case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE: {
                    int what = s1_champ_enter();
                    if (what == 1) { page = -1; screen = 1; snd_play(0); }          /* 0x291ae: the car, before every race */
                    else if (what == 2) page = 0;
                    break;
                }
                case OS_KEY_ESCAPE: page = 0; break;
                case OS_KEY_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
                default: break;
                }
            }
            continue;
        }
        if (page >= 0) {
            const s1_menu_item *items = page == 0 ? g_page_main : page == 1 ? g_page_options
                                   : page == 2 ? g_page_special : page == 7 ? g_page_records : g_page_attack;
            int n = page == 0 ? 5 : page == 1 ? OPT_LINES : page == 2 ? 3 : page == 7 ? 6 : 2;      /* 3 and 5: NEW / RESUME; the game's two */
            if (launcher_is_page(page)) items = launcher_items(page, &n);
            launcher_step(page, sel[page]);
            memcpy(g_pal, pal_main, sizeof g_pal);
            {
                /* a page, or a line of it, that is not what the cubes spell: they
                   turn away and the new ones take their place (0x29838) */
                char sig[512] = "";
                for (int i = 0; i < n; i++) {
                    strncat(sig, g_menu_text[items[i].line + (items[i].value ? *items[i].value : 0)], 40);
                    strcat(sig, "|");
                }
                if(launcher_values_turn(page) && g_ms_shown==page && strcmp(sig,page_sig)) {s1_ms_values_update(page,items,n);strcpy(page_sig,sig);}
                if (strcmp(sig, page_sig)) {
                    if (g_ms_shown == -1 || shotfile[0]) {
                        s1_ms_page_build(items, n, sel[page], 1);
                        g_ms_shown = page; g_ms_leaving = 0; strcpy(page_sig, sig);
                    } else g_ms_leaving = 1;
                }
                for (int k = 0; k < steps; k++) {
                    if (s1_ms_page_step(dt, sel[page]) && g_ms_leaving) {
                        s1_ms_page_build(items, n, sel[page], 0);
                        g_ms_shown = page; g_ms_leaving = 0; strcpy(page_sig, sig);
                    }
                    s1_ms_cam_step(dt);
                }
                s1_ms_begin(bg_main);
                camera c = s1_ms_cam_port();
                launcher_camera(page, &c);
                view_setup(&c);
                s1_ms_letters_draw(&c);
                for (int k = 0; k < steps; k++) s1_ms_logos(dt);
                launcher_words(page, sel[page]);
                /* 0x2df38: the game's own word for what the port cannot do either */
                if (net_msg && (tick * 2 & 0x7f) < 0x48) hud_text_centred(0xbe, g_menu_text[55], 0, 2);
            }
            loaded_screen = -1;
            if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
            MENU_SHOW();
            host_present(); res_started();
            launcher_shown(page, sel[page], n);
            os_event ev;
            while (host_poll(&ev)) {
                if (ev.type == OS_EVENT_QUIT) result = 0;
                if(ev.type==OS_EVENT_MOUSE_DOWN && ev.button==1 &&
                   launcher_is_page(page)) {
                    int at,row=launcher_mouse_row(page,(float)ev.x,(float)ev.y,&at);
                    if(row<0 || row>=n)continue;
                    sel[page]=row;
                    if(launcher_click(&page,row,at))break;
                    ev.type=OS_EVENT_KEY_DOWN;ev.key=OS_KEY_RETURN;
                }
                if (ev.type != OS_EVENT_KEY_DOWN) continue;
                if (launcher_event(&page, &sel[page], &ev)) break;
                const s1_menu_item *it = &items[sel[page]];
                idle = 0.0f;
                CHEAT_KEY(ev.key);
                switch (ev.key) {
                /* sounds: 1 from line to line (0x283ca); 0 into a page, 3 into a
                   game (0x28b5f, 0x28ba2); 2 for an option and 0 for ESC are the
                   port's reading of 0x28df0 and 0x280ec */
                case OS_KEY_UP:   if (sel[page] > 0) { sel[page]--; snd_play(1); net_msg = 0; } break;         /* 0x2848e: no wrap */
                case OS_KEY_DOWN: if (sel[page] < n - 1) { sel[page]++; snd_play(1); net_msg = 0; } break;
                case OS_KEY_LEFT:
                    if (it->value && it->works) { *it->value = (*it->value + it->max) % (it->max + 1); snd_play(2); }
                    break;
                case OS_KEY_RIGHT: case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE:
                    if (page == 0 && it->line == 3) net_msg = 1;     /* NETWORK GAME: "NETWORK NOT FOUND" (0x20984 = 2) */
                    if (!it->works) break;
                    snd_play(it->value ? 2 : (page == 0 && (it->line == 1 || it->line == 2 || it->line == 4)) || page == 1
                                             || (page == 2 && it->line == 28) || page == 7 ? 0 : 3);
                    if (it->value) *it->value = (*it->value + 1) % (it->max + 1);   /* 0x297d4 */
                    else if (launcher_is_page(page)) page = launcher_enter(page, sel[page], it);
                    else if (page == 1 && it->line == 21) page = 7;                 /* VIEW RECORDS */
                    else if (page == 7) { rec_track = it->line - 31; rec_sel = 0; page = 8; }   /* 0x2c844 */
                    /* every game starts with ENTER YOUR NAME, which then goes on
                       to the screen put aside at 0x1d234 (0x28b80 .. 0x28cba) */
                    else if ((name_from = page) == 0 && it->line == 0) { mode = 1; page = -2; next_page = -1; next_screen = 0; }
                    else if (page == 0 && it->line == 1) page = 5;
                    else if (page == 0 && it->line == 2) page = 2;
                    else if (page == 5 && it->line == 24) {            /* NEW (0x28c6b): the name, the welcome, the car */
                        s1_champ_new(); mode = 2; page = -2; next_page = 6;
                    } else if (page == 5) {                            /* RESUME: the screen before the last race (0x28c9e) */
                        s1_champ_load(); g_ch.stage = g_ch.prev; mode = 2; page = -2; next_page = 6;
                    }
                    else if (page == 0 && it->line == 4) page = 1;
                    else if (page == 2 && it->line == 28) page = 3;
                    else if (page == 2) { mode = it->line == 29 ? S1_MODE_CONES : S1_MODE_SLALOM; page = -2; next_page = -1; next_screen = 0; }
                    else if (page == 3) { mode = S1_MODE_ATTACK; resume = it->line == 25; page = -2; next_page = -1; next_screen = 0; }
                    break;
                case OS_KEY_ESCAPE: snd_play(0); if (page == 3) page = 2; else if (page == 7) page = 1; else if (launcher_is_page(page)) { if (!launcher_back(&page)) result = 0; }
                                  else if (page != 0) page = 0;
                                  else { result = 0; os_return_to_launcher(); }
                                  break;
                case OS_KEY_F11:
                    host_full_screen();
                    break;
                case OS_KEY_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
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
                s1_ms_cam_step(dt);
            }
            s1_ms_begin(screen == 0 ? bg[0] : bg_cars);
            camera c = s1_ms_cam_port();
            view_setup(&c);
            if (screen == 0) {
                for (int i = 0; i < 12; i++)
                    if (g_ms_map_ok[i % 6] && abs(i - pick[0]) <= 1)
                        s1_ms_draw(&g_ms_map[i % 6], (float)i * -40000.0f, 0.0f, 2900.0f, 0.0f, g_ms_turn_map, 0.0f,
                                0x6000, NULL, &c);
            } else {
                for (int i = 0; i < g_nmenu_car; i++) {
                    int model_no = atoi(specs[i].name + 4) % 7;
                    if (g_ms_car_ok[model_no] && abs(i - pick[1]) <= 2)
                        s1_ms_draw(&g_ms_car[model_no], (float)i * -4000.0f, 0.0f, 2900.0f, 0.0f, g_ms_turn_car, 0.0f,
                                specs[i].livery | 0x6000, &still, &c);
                }
            }
            s1_menu_frame(screen, pick[screen], turn, NULL, NULL, 0);
        }
        if (shotfile[0]) { write_ppm(shotfile); result = 0; break; }
        MENU_SHOW();
        host_present(); res_started();
        turn += 0.012f;
        os_event ev;
        while (host_poll(&ev)) {
            if (ev.type == OS_EVENT_QUIT) result = 0;
            if (ev.type != OS_EVENT_KEY_DOWN) continue;
            int max = screen == 0 ? g_track_max : g_car_max;
            int key0 = ev.key;
            /* 0x28fd5, 0x28255: leaving the track screen, the new track has been seen */
            if (screen == 0 && (key0 == OS_KEY_RETURN || key0 == OS_KEY_KP_ENTER || key0 == OS_KEY_SPACE || key0 == OS_KEY_ESCAPE)
                && g_save.seen != g_save.level) { g_save.seen = g_save.level; s1_save_write(); }
            CHEAT_KEY(key0);
            switch (ev.key) {
            /* 0x2859e .. 0x287cd: not until the camera is most of the way to the last one */
            case OS_KEY_LEFT: case OS_KEY_RIGHT: {
                int to = pick[screen] + (ev.key == OS_KEY_RIGHT ? 1 : -1);
                if (to < 0 || to > max || g_mc.f >= 0.8f) break;
                pick[screen] = to; snd_play(6);
                s1_ms_cam_go((float)to * (screen == 0 ? -40000.0f : -4000.0f), g_mc.p1[1], g_mc.p1[2], 0.0f);
                break;
            }
            case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE:
                snd_play(0);
                if (screen == 0) screen = 1;
                else if (mode == 2) { pick[0] = s1_champ_stage_at(g_ch.stage).race; g_ch.car = pick[1]; s1_champ_save(); result = 1; }  /* 0x28f22 */
                else result = 1;
                break;
            /* 0x2821e: back from the tracks is the name screen */
            case OS_KEY_ESCAPE: if (mode == 2) page = 6; else if (screen == 1) screen = 0;
                              else { page = -2; next_page = -1; next_screen = 0; } break;
            case OS_KEY_F11:
                host_full_screen();
                break;
            case OS_KEY_F12: {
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
    /* the window stays: it is the program's, not the menu's */
    {
        if (!shotfile[0] && !getenv("OS_MENU_KEYS")) {
            g_cfg.detail = g_opt_detail;
            if (result == 1 && !rplfile[0]) { g_cfg.car = pick[1]; if (mode != 2) g_cfg.track = pick[0]; }
            g_cfg.diff = g_opt_diff; g_cfg.laps = g_opt_laps; g_cfg.speech = g_opt_speech; g_cfg.music = g_opt_music;
            cfg_save();
        }
        /* THE ORDER for the race, or for the intro: what the pages say */
        memset(order, 0, sizeof *order);
        order->track = pick[0] + 1;
        order->car = pick[1];
        order->difficulty = g_opt_diff == 3 ? 4 : g_opt_diff;                    /* 0x2a131: the fourth is file E */
        order->laps = g_laps_of[g_opt_laps & 3];
        order->speech = g_opt_speech != 0;
        order->music = g_opt_music != 0;
        order->mode = mode == S1_MODE_CONES || mode == S1_MODE_SLALOM || mode == S1_MODE_ATTACK ? mode : 1;
        order->ghost = mode == S1_MODE_ATTACK && resume;
        order->cheat = cheat_word | s1_race_order_turns();
        if (mode == 2 && result == 1) {          /* 0x28ef6: three laps, the league's opponents */
            static const int file[4] = { 0, 1, 2, 4 };
            order->difficulty = file[s1_champ_stage_at(g_ch.stage).league & 3];
            order->laps = 3;
            order->championship = 1;
        }
        if (rplfile[0] && result == 1) {         /* a record's replay: the race as it was */
            order->difficulty = rplhead.diff;
            order->laps = rplhead.laps;
            order->cheat = rplhead.cheat;
            order->replay = 1;
            snprintf(order->replay_file, sizeof order->replay_file, "%s", rplfile);
        }
        /* and what the menu remembers for its next time (s1_menu_memory) */
        kept->menu.there = 1;
        kept->menu.difficulty = g_opt_diff; kept->menu.laps = g_opt_laps;
        kept->menu.speech = g_opt_speech; kept->menu.music = g_opt_music;
        kept->menu.cheat = cheat_word;
        memcpy(kept->menu.line, sel, sizeof kept->menu.line);
    }
    snd_close();
    return result;
}
