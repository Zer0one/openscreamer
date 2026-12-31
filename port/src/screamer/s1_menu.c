/*
 * s1_menu.c - Screamer's menu.  Its room of letters (s1_menu_scene.c), its song and its sounds
 * are also what the launcher shows its own pages with (launcher/launcher_engine.c).
 */

#include "common/maths.h"
#include "common/own_texts.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/flow.h"
#include "engine/keys.h"
#include "engine/key_state.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/link.h"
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
#include "engine/state.h"

#define MENU_CARS 16
typedef struct { char name[24]; int gearbox, kmh, grip, accel; } menu_car;
static menu_car g_menu_car[MENU_CARS];
static int      g_nmenu_car;
static char     g_menu_track[12][24];             /* 7..12: the same six, driven the other way */
char     g_menu_text[S1_MENU_TEXTS][40];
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
    { 0, 1, NULL, 0 }, { 1, 1, NULL, 0 }, { 2, 1, NULL, 0 }, { 3, 1, NULL, 0 }, { 4, 1, NULL, 0 },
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

/* OS_MENU_KEYS="DEUS..." presses keys by itself, one every 1.2 s, for testing: U D L R,
   E enter, X escape, C a click at OS_MENU_CLICK, S save the picture last shown, a-z typed.
   In the network game a figure waits until so many players are in the list; at a | the script waits
   for its race to be over, and goes on after it.
   Once a picture; 1: the script has come to its end, and the menu is to be left */
static uint32_t script_t;               /* when the script last pressed a key */
static int script_on, script_at, script_shots;          /* it has begun; its next letter, -1 past the end; pictures saved */

int s1_menu_script(const os_pixel *shown)
{
    const char *script = getenv("OS_MENU_KEYS");
    s1_kept *kept = s1_kept_get();
    if (!script_on) { script_on = 1; script_at = kept->script_at; script_t = (uint32_t)host_ms(); }
    if (!script || script_at < 0 || (uint32_t)host_ms() - script_t <= 1200) return 0;
    script_t = (uint32_t)host_ms();
    char k = script_at < (int)strlen(script) ? script[script_at] : 0;
    if (!k) { script_at = -1; return 1; }
    if (k == '|') return 0;
    if (k >= '2' && k <= '8') { if (kept->link.players >= k - '0') script_at++; return 0; }
    script_at++;
    if (k == 'S') {
        char name[64];
        snprintf(name, sizeof name, "menu_script_%d.ppm", script_shots++);
        memcpy(fb, shown, FB_BYTES);
        write_ppm(name);
    } else {
        int x, y;
        if (k == 'C' && getenv("OS_MENU_CLICK") && sscanf(getenv("OS_MENU_CLICK"), "%d,%d", &x, &y) == 2)
            host_post_click(x, y);
        else host_post_key(k == 'U' ? OS_KEY_UP : k == 'D' ? OS_KEY_DOWN : k == 'L' ? OS_KEY_LEFT
                         : k == 'R' ? OS_KEY_RIGHT : k == 'E' ? OS_KEY_RETURN : k == 'X' ? OS_KEY_ESCAPE : k);
    }
    return 0;
}

/*
 * WHAT THE MENU KEEPS from one picture to the next: it goes by steps (s1_menu_begin, then
 * s1_menu_step for every picture), so what its loop had as variables is this record -- the
 * program's own data, put back with the rest between the parts.
 */
typedef struct {
    int after;                  /* which picture was handed over: its keys come first in the next step */
    char lines[96][40];
    uint8_t bg[2][FB_MAXW * FB_MAXH];
    uint32_t bgpal[2][256];
    mesh model;
    s1_car_spec specs[S1_CAR_SPECS_MAX];
    scene empty;                  /* draw_object looks at the scene's count */
    uint8_t bg_main[FB_MAXW * FB_MAXH];
    uint8_t bg_cars[FB_MAXW * FB_MAXH];
    uint8_t bg_list[FB_MAXW * FB_MAXH];         /* the network game's PLAYERS LIST */
    uint32_t pal_main[256];
    uint32_t pal_cars[256];
    uint32_t pal_list[256];
    os_pixel frozen[FB_MAXW * (FB_MAXH + 40)];
    uint8_t bg_champ[FB_MAXW * FB_MAXH];
    uint32_t pal_champ[256];
    s1_replay_head rplhead;
    car_pose still;
    char page_sig[512];
    char shotfile[256];
    char typed[8];
    char rplfile[128];
    int pick[2];
    int sel[12];
    int n;
    int nspec;
    int scr_shown;
    int leaving_set;
    uint32_t last_t;
    int screen;
    int loaded_screen;
    int loaded_pick;
    int page;
    int mode;
    int resume;
    int tick;
    int champ_pic;
    int unlock;
    int name_pos;
    int name_letter;
    int next_page;
    int next_screen;
    int name_from;
    int rec_track;
    int rec_sel;
    int net_msg;
    int link_enter;               /* ENTER was pressed on the list of players */
    int ntyped;
    int cheat_word;
    int cheat_diff;
    int result;
    int music_on;
    int steps;
    int want;
    int shots;
    os_key_state keys;            /* the six keys as they are held, */
    int taken;                    /* and the one taken last (menu_held) */
    float fade, fade_in, turn, dt, idle;
    s1_kept *kept;
    const char *rpl_msg;          /* why a record's replay is not played */
    const s1_menu_item *items;
    s1_race_order *order;
} s1_menu_state;

static s1_menu_state g_menu;

/* the port's two answers to a record's replay that cannot be played */
static const char *menu_rpl_said(int which)
{
    return which == 1 ? os_own_text_of(OS_TEXT_REPLAY_OLD) : which == 2 ? os_own_text_of(OS_TEXT_REPLAY_MISSING) : NULL;
}

/* a picture was handed over from one of the places that show one */
enum { S1_MENU_AFTER_LEAVING = 1, S1_MENU_AFTER_NAME, S1_MENU_AFTER_CHAMP, S1_MENU_AFTER_PAGE, S1_MENU_AFTER_PICK, S1_MENU_AFTER_LINK };

/* the network game's pages (m->page): the list of players, waiting for the track, the table of a race */
enum { S1_PAGE_LIST = -3, S1_PAGE_WAITING = -4, S1_PAGE_TABLE = -5 };

/* THE CHEATS (0x288dc, table at 0x2e00, words from MENU.DTR): five letters
   typed anywhere in the menu.  Letters that fit no word start again. */
static const struct { const char *word; int what, value, flip; } menu_cheat[9] = {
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
        if (m->ntyped < 5) m->typed[m->ntyped++] = (char)('A' + ((k) - 'a')); \
        m->typed[m->ntyped] = 0; \
        for (int c_ = 0; c_ < 9; c_++) { \
            if (strncmp(menu_cheat[c_].word, m->typed, (size_t)m->ntyped)) continue; \
            fits = 1; \
            if (m->ntyped < 5) continue; \
            if (menu_cheat[c_].what == 0) { g_save.bullet = menu_cheat[c_].value; s1_save_write(); } \
            if (menu_cheat[c_].what == 1) { g_save.level = menu_cheat[c_].value; s1_save_write(); } \
            if (menu_cheat[c_].what == 2) m->cheat_word = menu_cheat[c_].flip ? m->cheat_word ^ menu_cheat[c_].value : menu_cheat[c_].value; \
            if (menu_cheat[c_].what == 3) { g_opt_diff = menu_cheat[c_].value; m->cheat_diff = 1; } \
            snd_play(8); \
            printf("cheat: %s\n", menu_cheat[c_].word); fflush(stdout); \
            m->ntyped = 0; \
        } \
        if (!fits) m->ntyped = 0; \
    } } while (0)

#define MENU_SHOW() do { \
    memcpy(m->frozen, fb, FB_BYTES); \
    if (m->fade < 1.0f) g_show_fade = m->fade; \
    fps_draw(); \
    show_picture(); } while (0)

/* the menu begins: its files, its window, what it remembers.  0: there is no menu to show (its
   files are missing, or there is no window) and the program is to end */
int s1_menu_begin(s1_race_order *order)
{
    s1_menu_state *m = &g_menu;
    m->order = order;
    m->n = text_lines("build/dec/LOCAL/CARDAT.TXT", m->lines, 96);
    g_nmenu_car = 0;
    for (int i = 0; i + 5 < m->n + 1 && g_nmenu_car < MENU_CARS && i + 4 < m->n; i += 6) {
        menu_car *c = &g_menu_car[g_nmenu_car++];
        snprintf(c->name, sizeof c->name, "%.23s", m->lines[i]);
        c->gearbox = atoi(m->lines[i + 1]); c->kmh = atoi(m->lines[i + 2]);
        c->grip = atoi(m->lines[i + 3]);    c->accel = atoi(m->lines[i + 4]);
    }
    m->n = text_lines("build/dec/LOCAL/TRACKDAT.TXT", m->lines, 96);
    for (int i = 0; i < 12 && i * 4 < m->n; i++) snprintf(g_menu_track[i], sizeof g_menu_track[i], "%.23s", m->lines[i * 4]);
    text_lines("build/dec/LOCAL/MENU.TXT", g_menu_text, 60);
    for (int k = 0; k < 3; k++) strcpy(g_menu_text[62 + k], g_menu_text[5 + k]);     /* LOW / MID / HI DETAIL */
    snprintf(g_menu_text[65], sizeof g_menu_text[65], "%s", os_own_text_of(OS_TEXT_ULTRA_DETAIL));
    m->nspec = s1_cars_dtr_load(m->specs, S1_CAR_SPECS_MAX, "build/dec/GEN/CARS.DTR");
    if (g_nmenu_car > m->nspec) g_nmenu_car = m->nspec;

    g_fnt_file = "build/dec/GRAF/MENUL.FNT";
    g_spr_file = "build/dec/GRAF/MENUL.SPR";
    hud_load();
    mlb_load("build/dec/MENU/MENU.MLB");
    if (!pcx_load("build/dec/GRAF/MENU3L.PCX", m->bg[0], m->bgpal[0]) ||
        !pcx_load("build/dec/GRAF/MENU2L.PCX", m->bg[1], m->bgpal[1]) || !g_nfont || !g_nmenu_car) {
        host_error("menu: its files are missing under build/dec (GRAF, MENU, LOCAL)\n", NULL);
        return 0;
    }
    lens_set(1, GAME_FOCAL); g_focal_y = GAME_FOCAL * (float)SY;
    fb  = malloc(sizeof *fb       * FB_MAXW * (FB_MAXH + TALL_ROWS));     /* (the biggest: the size can change as it runs) */
    zb  = malloc(sizeof(float)    * FB_MAXW * (FB_MAXH + TALL_ROWS));
    idb = malloc(sizeof(int16_t)  * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (g_s == 2 && (!fb || !zb || !idb)) res_fail("no memory for the bigger picture");
    g_scene = &m->empty;

    pcx_load("build/dec/GRAF/MENU1L.PCX", m->bg_main, m->pal_main);
    pcx_load("build/dec/GRAF/MENU4L.PCX", m->bg_cars, m->pal_cars);     /* 0x1110: the cars' picture */
    pcx_load("build/dec/GRAF/NETL.PCX", m->bg_list, m->pal_list);       /* 0x2c8a7 */
    s1_ms_load();
    m->scr_shown = -1; m->leaving_set = 0;
    m->fade = 0.0f; m->fade_in = 0.6f;
    m->page_sig[0] = 0;
    m->last_t = 0;
    m->screen = 0; m->pick[0] = m->pick[1] = 0; m->loaded_screen = -1; m->loaded_pick = -1;
    /* pages 5 and 6 are the championship: NEW / RESUME, and its stage screens */
    m->page = 0; memset(m->sel, 0, sizeof m->sel); m->mode = 1; m->resume = 0; m->tick = 0;
    m->kept = s1_kept_get();
    if (m->kept->menu.there)                      /* 0x1fb04: each page keeps its line while the game runs */
        memcpy(m->sel, m->kept->menu.line, sizeof m->kept->menu.line);
    m->pick[0] = g_cfg.track; m->pick[1] = g_cfg.car;  /* 0x203c4, 0x203c0: and the last track and car, from one day to the next (CHOICE.DAT) */
    m->champ_pic = -1;
    s1_champ_texts();
    if (m->kept->back && m->kept->order.championship) {        /* back from a championship race */
        s1_champ_load();
        if (m->kept->result.there) s1_champ_result(m->kept->result.rank, m->kept->result.time, m->kept->result.over);
        m->mode = 2; m->page = 6;
    }            /* page 0 main, 1 options, -1 = the selection screens */
    if (m->kept->back && m->kept->order.network && m->kept->result.finishers) m->page = S1_PAGE_TABLE;      /* 0x2a662 */
    if (m->kept->link.open) s1_link_leave(&m->kept->link, 1);        /* (the game was stopped with the line open) */
    m->kept->back = 0;
    s1_save_load();
    /* OS_UNLOCK=1: everything open, for testing (not saved) */
    m->unlock = getenv("OS_UNLOCK") != NULL;
    m->name_pos = 0; m->name_letter = g_save.name[0] - 'A'; m->next_page = -1; m->next_screen = 0; m->name_from = 0; m->rec_track = 0; m->rec_sel = 0;
    /* the options: as the menu left them; its first time as the settings file has them, with
       what the run's switches ask over that (OS_DIFF, OS_LAPS, OS_NOMUSIC: a first value, which
       the page then changes) */
    g_opt_detail = g_cfg.detail;
    if (m->kept->menu.there) {
        g_opt_diff = m->kept->menu.difficulty; g_opt_laps = m->kept->menu.laps;
        g_opt_speech = m->kept->menu.speech; g_opt_music = m->kept->menu.music;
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
    if (getenv("OS_MENU_PAGE")) { m->page = atoi(getenv("OS_MENU_PAGE")); if (m->page > 8) m->page = 8; }     /* (from 9 on: the launcher's) */
    if (getenv("OS_REC_TRACK")) m->rec_track = atoi(getenv("OS_REC_TRACK")) % 6;
    if (getenv("OS_CHAMP_STAGE")) { s1_champ_new(); g_ch.stage = atoi(getenv("OS_CHAMP_STAGE")); g_ch.pos[0] = 2; g_ch.pts[0] = 7; g_ch.time[0] = 151.37f; }
    m->turn = 0.0f;
    const char *shot = getenv("OS_MENU_SHOT");          /* "screen,pick,file": one frame, no window */
    m->shotfile[0] = 0;
    if (shot && sscanf(shot, "%d,%d,%255s", &m->screen, &m->pick[1], m->shotfile) == 3) {
        if (!getenv("OS_MENU_PAGE")) m->page = -1;
        m->pick[0] = m->pick[1];
        if (m->screen == 0 && m->pick[0] > 11) m->pick[0] = 11;
        m->turn = getenv("OS_MENU_TURN") ? (float)atof(getenv("OS_MENU_TURN")) : 0.9f;
    }

    if (!m->shotfile[0]) {
        if (!host_window()) os_fail(NULL);
        host_title("OpenScreamer");
        if (!host_picture(FB_W, FB_H) && g_s == 2) res_fail("the window for it could not be made");
        /* the menu has its own nine samples, MENU.DTR's SOUND_FX (smenu1..9); the
           numbers below are the ones the game passes to 0x1f708 */
        snd_init("build/dec/SOUND", "build/dec/GEN/MENU.DTR");
        volumes_menu();
    }
    memset(&m->keys, 0, sizeof m->keys); m->taken = 0;
    m->net_msg = 0;
    m->rpl_msg = NULL;
    m->typed[0] = 0; m->rplfile[0] = 0;
    m->ntyped = 0; m->cheat_word = m->kept->menu.there ? m->kept->menu.cheat : getenv("OS_CHEAT") ? atoi(getenv("OS_CHEAT")) : 0; m->cheat_diff = 0;
    m->result = -1; m->music_on = 0;
    return 1;
}

/* a page's lines */
static void menu_page_items(s1_menu_state *m)
{
    m->items = m->page == 0 ? g_page_main : m->page == 1 ? g_page_options
                           : m->page == 2 ? g_page_special : m->page == 7 ? g_page_records : g_page_attack;
    m->n = m->page == 0 ? 5 : m->page == 1 ? OPT_LINES : m->page == 2 ? 3 : m->page == 7 ? 6 : 2;      /* 3 and 5: NEW / RESUME; the game's two */
}

/* the picture behind a championship stage (its number), or behind a track's records (100 + the
   track); m->champ_pic says which one is in memory */
static void menu_champ_picture(s1_menu_state *m, int which)
{
    char file[64];
    if (which >= 100) snprintf(file, sizeof file, "build/dec/GRAF/LOAD%dL.PCX", which - 100 + 1);
    else snprintf(file, sizeof file, "build/dec/GRAF/CHAMP%dL.PCX", which);
    pcx_load(file, m->bg_champ, m->pal_champ);
    m->champ_pic = which;
}

/*
 * THE NETWORK GAME'S PAGES (s1_link.c).  NETWORK GAME asks for the name, then for the car; then there is
 * the list of who is there (0x2d654), where any of them starts the game with ENTER.  One, drawn by
 * lot, gets the track screen, and the others see his name and what he is looking at (0x2db92).
 * After the race the table of those who came in (0x2a660), and the main page.
 */
static s1_link_word menu_word(const s1_menu_state *m)
{
    s1_link_word w = { 0 };
    w.car = m->pick[1]; w.track = m->pick[0];
    w.difficulty = g_opt_diff == 3 ? 4 : g_opt_diff; w.laps = g_laps_of[g_opt_laps & 3]; w.cheat = m->cheat_word;
    memcpy(w.name, g_save.name, 3);
    return w;
}

/* 0x2ddf0: one leaves, or there is no game to be had: the main page */
static void menu_link_over(s1_menu_state *m)
{
    s1_link_leave(&m->kept->link, 1);
    m->page = 0;
}

/* a picture's worth of the list, or of the choice */
static void menu_link_turn(s1_menu_state *m)
{
    s1_link *l = &m->kept->link;
    const s1_link_word mine = menu_word(m);
    int answer = S1_LINK_WAIT;
    if (!l->started) {
        answer = s1_link_lobby(l, &mine);
        if (answer == S1_LINK_WAIT && m->link_enter && l->players > 1) s1_link_start(l, &mine, network_fixes());
        m->link_enter = 0;
    }
    if (answer != S1_LINK_LEFT && l->started) answer = s1_link_choose(l, &mine);
    if (answer == S1_LINK_LEFT) { menu_link_over(m); return; }
    if (!l->chosen) return;
    if (s1_link_chooses(l)) { m->page = -1; m->screen = 0; }
    else if (m->page != S1_PAGE_WAITING) { m->page = S1_PAGE_WAITING; snd_play(7); }
    if (answer == S1_LINK_DONE) m->result = 1;
}

static void menu_link_player(const s1_link_word *w, int x, int y)
{
    hud_text(x, y, w->name, 0, 2, 1);
    hud_sprite_draw(x + 0x21, y - 0xf, w->car + 0x10);
}

static void menu_link_list(const s1_link *l)
{
    hud_text_centred(4, g_menu_text[48], 2, 2);
    hud_text_centred(0x14, g_menu_text[51], 0, 2);
    if (l->players > 1) hud_text_centred(0xba, g_menu_text[52], 0, 2);
    menu_link_player(&l->player[l->me], 12, 0x34);
    for (int i = 0, n = 1; i < l->players; i++)              /* two in a row, this player the first */
        if (i != l->me) { menu_link_player(&l->player[i], 12 + (n & 1) * 0x9c, 0x34 + n / 2 * 0x26); n++; }
}

static void menu_link_waiting(const s1_link *l)
{
    const s1_link_word *w = s1_link_chooser(l);
    hud_text_centred(2, g_menu_text[45], 3, 2);
    if (!w) return;
    hud_text_centred(0x50, w->name, 2, 2);
    hud_text_centred(0x6e, g_menu_text[49], 2, 2);
    hud_text_centred(0x96, g_menu_track[w->track], 3, 2);
}

static void menu_link_table(const s1_race_result *result)
{
    char line[96];
    hud_text_centred(2, g_menu_text[50], 3, 2);
    for (int i = 0; i < result->finishers; i++) {
        const s1_link_result *r = &result->table[i];
        const int whole = (int)r->time;
        snprintf(line, sizeof line, "\001%d. %s %02d.%02d.%02d \002%s", i + 1, r->name, whole / 60, whole % 60,
                 (int)((r->time - (float)whole) * 100.0f), r->car < g_nmenu_car ? g_menu_car[r->car].name : "");
        hud_text(0x20, 0x40 + i * 0x10, line, 0, 2, 1);
    }
}

/* a turn of the menu up to its picture: which of the places it is (S1_MENU_AFTER_), or 0
   when the menu is left (also a test's one picture into a file) */
static int s1_menu_turn(s1_menu_state *m)
{
    /* 0x29e47: the menu plays "music%d" of 0x1f00 = s1_song_for(1), while MUSIC is on */
    if (!m->shotfile[0] && m->music_on != g_opt_music) {
        m->music_on = g_opt_music;
        s1_music_menu(m->music_on ? s1_song_for(1) : 0);
        volumes_menu();                         /* (the disc's track has the CD volume for its own) */
    }
    m->tick++;
    g_menu_tick = m->tick;
    g_track_max = m->unlock ? 11 : g_save.level + 2 > 11 ? 11 : g_save.level + 2;
    g_car_max = (m->unlock || g_save.bullet) ? 12 : 11;
    if (g_car_max > g_nmenu_car - 1) g_car_max = g_nmenu_car - 1;
    if (!m->shotfile[0] && m->pick[0] > g_track_max) m->pick[0] = g_track_max;
    if (!m->shotfile[0] && m->pick[1] > g_car_max) m->pick[1] = g_car_max;
    g_page_options[OPT_DIFF].max = (m->unlock || g_save.bullet || m->cheat_diff) ? 3 : 2;            /* AFTERBURNER */
    if (g_opt_diff > g_page_options[OPT_DIFF].max) g_opt_diff = g_page_options[OPT_DIFF].max;
    if (s1_menu_script(m->frozen)) m->result = 0;
    m->dt = 0.04f;
    m->steps = 1;
    if (m->shotfile[0]) m->steps = getenv("OS_MENU_STEPS") ? atoi(getenv("OS_MENU_STEPS")) : 100;
    else {
        uint32_t now_t = (uint32_t)host_ms();
        m->dt = m->last_t ? (float)(now_t - m->last_t) / 1000.0f : 0.02f;
        m->last_t = now_t;
        if (m->dt > 0.1f) m->dt = 0.1f;
    }
    /* the game's screens: 0 the pages, 2 cars, 3 tracks, 4 the name, 5 championship, 6 records; 7 to 9 the network game's */
    if (m->kept->link.open && m->result < 0) menu_link_turn(m);
    m->want = m->page <= S1_PAGE_LIST ? 4 - m->page : m->page == 6 ? 5 : m->page == 8 ? 6 : m->page == -2 ? 4 : m->page == -1 ? (m->screen == 0 ? 3 : 2) : 0;
    /* 0x27f9c: the main page left alone for 30 s (0xedc) gives way to the intro again; the pages
       under it do not (0x288a4) */
    m->idle = (m->want == 0 && m->page == 0 && !m->shotfile[0]) ? m->idle + m->dt : 0.0f;
    if (m->idle > 30.0f && m->result < 0 && !getenv("OS_NOINTRO") && !getenv("OS_MENU_KEYS")) { m->idle = 0.0f; m->result = 2; }
    if (!m->shotfile[0] && m->scr_shown >= 0 && (m->want != m->scr_shown || m->result >= 0)) {
        /* 0x29738: the pages go dark in half a second when another screen is chosen on them,
           their camera pulling away and rolling (0x293e8, 0x294ab).  Every other screen is
           black at once, and so is the way out of the menu */
        if (m->scr_shown == 0 && m->result < 0) {
            if (!m->leaving_set) {
                m->leaving_set = 1;
                memcpy(g_mc.p0, g_mc.now, sizeof g_mc.p0);
                g_mc.p1[2] = 20000.0f; g_mc.f = 1.0f; g_mc.speed = 0.6f; g_mc.roll = -(float)M_PI;
            }
            m->fade -= m->dt * 2.0f;
            if (m->fade > 0.0f) {
                s1_ms_cam_step(m->dt);
                g_mc.roll += m->dt * (float)M_PI;
                memcpy(g_pal, m->pal_main, sizeof g_pal);
                s1_ms_begin(m->bg_main);
                camera c = s1_ms_cam_port();
                view_setup(&c);
                s1_ms_letters_draw(&c);
                s1_ms_logos(0.0f);
                MENU_SHOW();
                return S1_MENU_AFTER_LEAVING;
            }
        }
        m->fade = 0.0f; m->scr_shown = -1; m->leaving_set = 0;
        if (m->result >= 0) {               /* (the black picture stands while the next part is made ready) */
            memcpy(fb, m->frozen, FB_BYTES);
            MENU_SHOW();
            return S1_MENU_AFTER_LEAVING;
        }
    }
    if (m->result >= 0) return 0;
    if (m->scr_shown != m->want) {
        m->scr_shown = m->want;
        m->fade = m->shotfile[0] ? 1.0f : 0.0f;
        m->fade_in = m->want == 0 ? 0.6f : 1.5f;
        s1_ms_enter(m->want, m->pick[1], m->pick[0], m->name_letter);
        if (m->want == 0) snd_play(0);          /* 0x2a09e: the pages come with it, wherever from */
        m->page_sig[0] = 0;
    }
    if (m->fade < 1.0f) { m->fade += m->dt * m->fade_in; if (m->fade > 1.0f) m->fade = 1.0f; }
    if (m->page <= S1_PAGE_LIST) {
        if (m->page == S1_PAGE_TABLE && m->champ_pic != 5) menu_champ_picture(m, 5);
        memcpy(g_pal, m->page == S1_PAGE_LIST ? m->pal_list : m->page == S1_PAGE_WAITING ? m->bgpal[0] : m->pal_champ, sizeof g_pal);
        pic_put(m->page == S1_PAGE_LIST ? m->bg_list : m->page == S1_PAGE_WAITING ? m->bg[0] : m->bg_champ, 0);
        if (m->page == S1_PAGE_LIST) menu_link_list(&m->kept->link);
        else if (m->page == S1_PAGE_WAITING) menu_link_waiting(&m->kept->link);
        else menu_link_table(&m->kept->result);
        m->loaded_screen = -1;
        MENU_SHOW();
        return S1_MENU_AFTER_LINK;
    }
    if (m->page == -2 || m->page == 8) {           /* the name (screen 4), a track's records (screen 6) */
        if (m->page == -2) {
            memcpy(g_pal, m->bgpal[1], sizeof g_pal);
            for (int k = 0; k < m->steps; k++) { s1_ms_ring_step(m->dt, m->name_letter); s1_ms_cam_step(m->dt); }
            s1_ms_begin(m->bg[1]);
            camera c = s1_ms_cam_port();
            view_setup(&c);
            s1_ms_letters_draw(&c);
            s1_name_draw(NULL, m->name_pos);
        }
        else {
            if (m->champ_pic != 100 + m->rec_track) menu_champ_picture(m, 100 + m->rec_track);
            memcpy(g_pal, m->pal_champ, sizeof g_pal);
            s1_records_draw(m->bg_champ, m->rec_track, m->rec_sel);
            /* the port's words, said as the game says NETWORK NOT FOUND */
            if (m->rpl_msg && (m->tick * 2 & 0x7f) < 0x48) hud_text_centred(0xbe, m->rpl_msg, 0, 2);
        }
        m->loaded_screen = -1;
        if (m->shotfile[0]) { write_ppm(m->shotfile); m->result = 0; return 0; }
        MENU_SHOW();
        return S1_MENU_AFTER_NAME;
    }
    if (m->page == 6) {                         /* a championship stage */
        s1_champ_stage st = s1_champ_stage_at(g_ch.stage);
        if (m->champ_pic != st.pic) menu_champ_picture(m, st.pic);
        memcpy(g_pal, m->pal_champ, sizeof g_pal);
        s1_champ_draw(m->bg_champ, m->shotfile[0] ? 0 : m->tick * 2);
        m->loaded_screen = -1;
        if (m->shotfile[0]) { write_ppm(m->shotfile); m->result = 0; return 0; }
        MENU_SHOW();
        return S1_MENU_AFTER_CHAMP;
    }
    if (m->page >= 0) {
        menu_page_items(m);
        memcpy(g_pal, m->pal_main, sizeof g_pal);
        {
            /* a page, or a line of it, that is not what the cubes spell: they
               turn away and the new ones take their place (0x29838) */
            char sig[512] = "";
            for (int i = 0; i < m->n; i++) {
                strncat(sig, g_menu_text[m->items[i].line + (m->items[i].value ? *m->items[i].value : 0)], 40);
                strcat(sig, "|");
            }
            if (strcmp(sig, m->page_sig)) {
                if (g_ms_shown == -1 || m->shotfile[0]) {
                    s1_ms_page_build(m->items, m->n, m->sel[m->page], 1);
                    g_ms_shown = m->page; g_ms_leaving = 0; strcpy(m->page_sig, sig);
                } else g_ms_leaving = 1;
            }
            for (int k = 0; k < m->steps; k++) {
                if (s1_ms_page_step(m->dt, m->sel[m->page]) && g_ms_leaving) {
                    s1_ms_page_build(m->items, m->n, m->sel[m->page], 0);
                    g_ms_shown = m->page; g_ms_leaving = 0; strcpy(m->page_sig, sig);
                }
                s1_ms_cam_step(m->dt);
            }
            s1_ms_begin(m->bg_main);
            camera c = s1_ms_cam_port();
            view_setup(&c);
            s1_ms_letters_draw(&c);
            for (int k = 0; k < m->steps; k++) s1_ms_logos(m->dt);
            /* 0x2df38: the game's own word for what the port cannot do either */
            if (m->net_msg && (m->tick * 2 & 0x7f) < 0x48) hud_text_centred(0xbe, g_menu_text[55], 0, 2);
        }
        m->loaded_screen = -1;
        if (m->shotfile[0]) { write_ppm(m->shotfile); m->result = 0; return 0; }
        MENU_SHOW();
        return S1_MENU_AFTER_PAGE;
    }
    if (m->loaded_screen != m->screen || m->loaded_pick != m->pick[m->screen]) {
        char file[128];
        if (m->screen == 0) snprintf(file, sizeof file, "build/dec/MENU/AMAP%d.3DX", m->pick[0] % 6 + 1);
        else snprintf(file, sizeof file, "build/dec/MENU/A%s.3DX", m->specs[m->pick[1]].name);
        (void)file; (void)m->model;
        m->loaded_screen = m->screen; m->loaded_pick = m->pick[m->screen];
    }
    {
        /* 0x2ca10 / 0x2cb88: the whole row is there, each one turning on the
           spot (a quarter turn a second the cars, half that the tracks) */
        memcpy(g_pal, m->screen == 0 ? m->bgpal[0] : m->pal_cars, sizeof g_pal);
        for (int k = 0; k < m->steps; k++) {
            g_ms_turn_car += m->dt * 1.5707964f; if (g_ms_turn_car >= 6.2831855f) g_ms_turn_car = 0.0f;
            g_ms_turn_map += m->dt * 0.7853982f; if (g_ms_turn_map >= 6.2831855f) g_ms_turn_map = 0.0f;
            s1_ms_cam_step(m->dt);
        }
        s1_ms_begin(m->screen == 0 ? m->bg[0] : m->bg_cars);
        camera c = s1_ms_cam_port();
        view_setup(&c);
        if (m->screen == 0) {
            for (int i = 0; i < 12; i++)
                if (g_ms_map_ok[i % 6] && abs(i - m->pick[0]) <= 1)
                    s1_ms_draw(&g_ms_map[i % 6], (float)i * -40000.0f, 0.0f, 2900.0f, 0.0f, g_ms_turn_map, 0.0f,
                            0x6000, NULL, &c);
        } else {
            for (int i = 0; i < g_nmenu_car; i++) {
                int model_no = atoi(m->specs[i].name + 4) % 7;
                if (g_ms_car_ok[model_no] && abs(i - m->pick[1]) <= 2)
                    s1_ms_draw(&g_ms_car[model_no], (float)i * -4000.0f, 0.0f, 2900.0f, 0.0f, g_ms_turn_car, 0.0f,
                            m->specs[i].livery | 0x6000, &m->still, &c);
            }
        }
        s1_menu_frame(m->screen, m->pick[m->screen], m->turn, NULL, NULL, 0);
    }
    if (m->shotfile[0]) { write_ppm(m->shotfile); m->result = 0; return 0; }
    MENU_SHOW();
    return S1_MENU_AFTER_PICK;
    return S1_MENU_AFTER_PICK;
}

/* the menu's six keys in the order the game looks at them (0x28080), by their scan codes */
static const struct { int key; uint8_t pc; } menu_key[] = {
    { OS_KEY_ESCAPE, 0x01 }, { OS_KEY_RETURN, 0x1c }, { OS_KEY_KP_ENTER, 0x1c }, { OS_KEY_SPACE, 0x1c },
    { OS_KEY_DOWN, 0x50 }, { OS_KEY_UP, 0x48 }, { OS_KEY_RIGHT, 0x4d }, { OS_KEY_LEFT, 0x4b },
};
enum { MENU_KEYS = sizeof menu_key / sizeof menu_key[0] };

/* the menu's events: a key counts once however long it is held (0x1fb64), and the six are kept
   as they are held for menu_held */
static int menu_event(s1_menu_state *m, os_event *ev)
{
    while (host_poll(ev)) {
        if (ev->type == OS_EVENT_FOCUS_LOST) memset(&m->keys, 0, sizeof m->keys);
        if (ev->type == OS_EVENT_KEY_DOWN || ev->type == OS_EVENT_KEY_UP) {
            for (int i = 0; i < MENU_KEYS; i++)
                if (menu_key[i].key == ev->key) os_keys_event(&m->keys, menu_key[i].pc, ev->type == OS_EVENT_KEY_DOWN);
            if (ev->type == OS_EVENT_KEY_DOWN && ev->repeat) continue;
        }
        return 1;
    }
    return 0;
}

/*
 * THE KEYS AS THEY ARE HELD (0x28080).  Each picture the game looks at the first of the six that
 * is down, and does nothing with the one it took last; while one is down the 30 s of idleness
 * begin again.  What needs more than the press is LEFT and RIGHT on the name, the tracks and the
 * cars (0x2853d .. 0x28896), taken when the camera has come far enough round: the alphabet goes
 * on turning while the key is held, about nine letters a second; a track or a car is one step a
 * press, and a press that came too early is taken as soon as it can be if the key is still held.
 */
static void menu_held(s1_menu_state *m)
{
    uint8_t now[128];
    os_keys_read(&m->keys, now);
    if (getenv("OS_MENU_KEYS")) memset(&m->keys, 0, sizeof m->keys);        /* (the script's keys do not come up) */
    int key = 0;
    for (int i = 0; i < MENU_KEYS && !key; i++) if (now[menu_key[i].pc]) key = menu_key[i].key;
    if (key) m->idle = 0.0f;
    if (key != OS_KEY_LEFT && key != OS_KEY_RIGHT) { m->taken = key; return; }
    if (m->taken == key) return;
    const int by = key == OS_KEY_RIGHT ? 1 : -1;
    if (m->page == -2 && m->scr_shown == 4 && g_mc.f < 0.1f) {                   /* 0x28663, 0x28819 */
        m->name_letter = (m->name_letter + 26 + by) % 26;
        g_save.name[m->name_pos] = (char)('A' + m->name_letter);
        float a = (float)m->name_letter * -0.24166098f;       /* the camera walks round to it */
        s1_ms_cam_go(sinf(a) * 4500.0f, 1800.0f, cosf(a) * 4500.0f, (float)m->name_letter * 0.24166098f);
    }
    if (m->page == -1 && m->scr_shown == (m->screen == 0 ? 3 : 2) && g_mc.f < 0.8f) {        /* 0x2859e .. 0x287cd */
        const int to = m->pick[m->screen] + by;
        if (to < 0 || to > (m->screen == 0 ? g_track_max : g_car_max)) return;
        m->pick[m->screen] = to; m->taken = key; snd_play(6);
        s1_ms_cam_go((float)to * (m->screen == 0 ? -40000.0f : -4000.0f), g_mc.p1[1], g_mc.p1[2], 0.0f);
    }
}

/* the keys after a picture of the pages going dark: ESC brings them back, from black (0x28206) */
static void s1_menu_keys_leaving(s1_menu_state *m)
{
    os_event ev;
    while (menu_event(m, &ev)) {
        if (ev.type == OS_EVENT_QUIT) { m->result = 0; m->fade = 0.0f; }
        if (ev.type == OS_EVENT_KEY_DOWN && ev.key == OS_KEY_ESCAPE && m->result < 0 && m->scr_shown == 0) {
            m->page = m->page == 8 ? 7 : m->name_from;
            m->fade = 0.0f; m->scr_shown = -1; m->leaving_set = 0;
        }
    }
}

/* the keys after a picture of the name (screen 4) and a track's records (screen 6) */
static void s1_menu_keys_name(s1_menu_state *m)
{
    os_event ev;
    while (menu_event(m, &ev)) {
        if (ev.type == OS_EVENT_QUIT) m->result = 0;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        int key = ev.key;
        if (key == OS_KEY_F12) { write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); }
        if (m->page == 8) {                 /* 0x283f0, 0x284e0 */
            CHEAT_KEY(key);
            if (key == OS_KEY_UP && m->rec_sel > 0)   { m->rec_sel--; snd_play(4); m->rpl_msg = NULL; }
            if (key == OS_KEY_DOWN && m->rec_sel < 4) { m->rec_sel++; snd_play(4); m->rpl_msg = NULL; }
            if (key == OS_KEY_ESCAPE) { m->page = 7; m->rpl_msg = NULL; }
            /* 0x291f7: ENTER on a total that kept its replay plays it */
            if ((key == OS_KEY_RETURN || key == OS_KEY_KP_ENTER) && g_save.t[m->rec_track].rpl[m->rec_sel]) {
                s1_replay_name(m->rplfile, sizeof m->rplfile, m->rec_track + 1, g_save.t[m->rec_track].rpl[m->rec_sel]);
                const s1_replay_state kept_replay = s1_replay_head_read(m->rplfile, &m->rplhead);
                if (kept_replay == S1_REPLAY_GOOD) {
                    m->pick[0] = m->rplhead.track - 1 + (m->rplhead.reverse ? 6 : 0); m->pick[1] = m->rplhead.car;
                    m->mode = 1; m->result = 1;
                } else {
                    m->rpl_msg = menu_rpl_said(kept_replay == S1_REPLAY_OLD ? 1 : 2);
                    m->rplfile[0] = 0;
                }
            }
            continue;
        }
        CHEAT_KEY(key);
        /* 0x284c1, 0x283d1: UP / DOWN go from letter to letter; 0x28696,
           0x2882e: LEFT / RIGHT turn the alphabet (menu_held).  ONE alphabet
           position serves all three letters, as in the game */
        if (key == OS_KEY_UP && m->name_pos > 0)   { m->name_pos--; snd_play(5); }
        if (key == OS_KEY_DOWN && m->name_pos < 2) { m->name_pos++; snd_play(5); }
        if (key == OS_KEY_RETURN || key == OS_KEY_KP_ENTER || key == OS_KEY_SPACE) {   /* 0x29005 */
            s1_save_write();
            m->page = m->next_page; m->screen = m->next_screen;      /* (no sound here, nor on the tracks, the cars and the championship) */
        }
        if (key == OS_KEY_ESCAPE) m->page = m->name_from;         /* 0x282fa: the page it was called from */
    }
}

/* the keys after a picture of a championship stage */
static void s1_menu_keys_champ(s1_menu_state *m)
{
    os_event ev;
    while (menu_event(m, &ev)) {
        if (ev.type == OS_EVENT_QUIT) m->result = 0;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        switch (ev.key) {
        case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE: {
            int what = s1_champ_enter();
            if (what == 1) { m->page = -1; m->screen = 1; }          /* 0x291ae: the car, before every race */
            else if (what == 2) m->page = 0;
            else { m->fade = 0.0f; m->scr_shown = -1; }              /* 0x290a5, 0x291ce: the next page, from black */
            break;
        }
        /* (on a result and on the table too, where the game takes no ESC: the maintainer, 27 December 2026) */
        case OS_KEY_ESCAPE: m->page = 0; break;
        case OS_KEY_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
        default: break;
        }
    }
}

/* the keys after a picture of the network game's pages */
static void s1_menu_keys_link(s1_menu_state *m)
{
    const s1_link *l = &m->kept->link;
    os_event ev;
    while (menu_event(m, &ev)) {
        if (ev.type == OS_EVENT_QUIT) m->result = 0;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        const int enter = ev.key == OS_KEY_RETURN || ev.key == OS_KEY_KP_ENTER || ev.key == OS_KEY_SPACE;
        if (ev.key == OS_KEY_F11) host_full_screen();
        if (ev.key == OS_KEY_F12) { write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); }
        if (m->page == S1_PAGE_TABLE) { if (enter || ev.key == OS_KEY_ESCAPE) m->page = 0; }
        else if (m->page == S1_PAGE_LIST && enter) m->link_enter = 1;
        else if (ev.key == OS_KEY_ESCAPE && l->open && (!l->started || l->fixes)) menu_link_over(m);
    }
}

/* the keys after a picture of the pages */
static void s1_menu_keys_page(s1_menu_state *m)
{
    os_event ev;
    while (menu_event(m, &ev)) {
        if (ev.type == OS_EVENT_QUIT) m->result = 0;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        const s1_menu_item *it = &m->items[m->sel[m->page]];
        m->idle = 0.0f;
        if (ev.key == OS_KEY_LEFT || ev.key == OS_KEY_RIGHT) m->taken = ev.key;       /* (the pages': it is not the next screen's too) */
        CHEAT_KEY(ev.key);
        switch (ev.key) {
        /* sounds: 1 from line to line (0x283ca); 0 into a page (0x28b5f), 3 into a
           game and into a track's records (0x28ba2, 0x28d1a); 2 for an option (0x28df0)
           and 0 for ESC (0x280ec) */
        case OS_KEY_UP:   if (m->sel[m->page] > 0) { m->sel[m->page]--; snd_play(1); m->net_msg = 0; } break;         /* 0x2848e: no wrap */
        case OS_KEY_DOWN: if (m->sel[m->page] < m->n - 1) { m->sel[m->page]++; snd_play(1); m->net_msg = 0; } break;
        case OS_KEY_LEFT:
            if (it->value && it->works) { *it->value = (*it->value + it->max) % (it->max + 1); snd_play(2); }
            break;
        case OS_KEY_RIGHT: case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE:
            if (!it->works) break;
            if (m->page == 0 && it->line == 3) {                  /* NETWORK GAME (0x28d28) */
                m->net_msg = !link_open();                        /* "NETWORK NOT FOUND" (0x20984 = 2) */
                link_close();                                     /* (the line is taken with the list) */
                if (m->net_msg) break;
            }
            snd_play(it->value ? 2 : (m->page == 0 && (it->line == 1 || it->line == 2 || it->line == 4)) || m->page == 1
                                     || (m->page == 2 && it->line == 28) ? 0 : 3);
            if (it->value) *it->value = (*it->value + 1) % (it->max + 1);   /* 0x297d4 */
            else if (m->page == 1 && it->line == 21) m->page = 7;                 /* VIEW RECORDS */
            else if (m->page == 7) { m->rec_track = it->line - 31; m->rec_sel = 0; m->page = 8; }   /* 0x2c844 */
            /* every game starts with ENTER YOUR NAME, which then goes on
               to the screen put aside at 0x1d234 (0x28b80 .. 0x28cba) */
            else if ((m->name_from = m->page) == 0 && it->line == 0) { m->mode = 1; m->page = -2; m->next_page = -1; m->next_screen = 0; }
            else if (m->page == 0 && it->line == 3) { m->mode = S1_MODE_NETWORK; m->page = -2; m->next_page = -1; m->next_screen = 1; }
            else if (m->page == 0 && it->line == 1) m->page = 5;
            else if (m->page == 0 && it->line == 2) m->page = 2;
            else if (m->page == 5 && it->line == 24) {            /* NEW (0x28c6b): the name, the welcome, the car */
                s1_champ_new(); m->mode = 2; m->page = -2; m->next_page = 6;
            } else if (m->page == 5) {                            /* RESUME: the screen before the last race (0x28c9e) */
                s1_champ_load(); g_ch.stage = g_ch.prev; m->mode = 2; m->page = -2; m->next_page = 6;
            }
            else if (m->page == 0 && it->line == 4) m->page = 1;
            else if (m->page == 2 && it->line == 28) m->page = 3;
            else if (m->page == 2) { m->mode = it->line == 29 ? S1_MODE_CONES : S1_MODE_SLALOM; m->page = -2; m->next_page = -1; m->next_screen = 0; }
            else if (m->page == 3) { m->mode = S1_MODE_ATTACK; m->resume = it->line == 25; m->page = -2; m->next_page = -1; m->next_screen = 0; }
            break;
        case OS_KEY_ESCAPE: if (m->page) snd_play(0);
                          if (m->page == 3) m->page = 2; else if (m->page == 7) m->page = 1;
                          else if (m->page != 0) m->page = 0;
                          else { m->result = 0; os_return_to_launcher(); }
                          break;
        case OS_KEY_F11:
            host_full_screen();
            break;
        case OS_KEY_F12: write_ppm("menu_page.ppm"); printf("saved menu_page.ppm\n"); break;
        default: break;
        }
    }
}

/* the keys after a picture of the tracks and the cars */
static void s1_menu_keys_pick(s1_menu_state *m)
{
    m->turn += 0.012f;
    os_event ev;
    while (menu_event(m, &ev)) {
        if (ev.type == OS_EVENT_QUIT) m->result = 0;
        if (ev.type != OS_EVENT_KEY_DOWN) continue;
        int key0 = ev.key;
        /* 0x28fd5, 0x28255: leaving the track screen, the new track has been seen */
        if (m->screen == 0 && (key0 == OS_KEY_RETURN || key0 == OS_KEY_KP_ENTER || key0 == OS_KEY_SPACE || key0 == OS_KEY_ESCAPE)
            && g_save.seen != g_save.level) { g_save.seen = g_save.level; s1_save_write(); }
        CHEAT_KEY(key0);
        switch (ev.key) {
        case OS_KEY_RETURN: case OS_KEY_KP_ENTER: case OS_KEY_SPACE:
            if (m->mode == S1_MODE_NETWORK && m->screen == 1) {       /* the car, then the list */
                if (s1_link_open(&m->kept->link)) { m->page = S1_PAGE_LIST; m->link_enter = 0; }
                else { m->page = 0; m->net_msg = 1; }
            } else if (m->mode == S1_MODE_NETWORK) {                  /* 0x28f8c: the track, for all of them */
                const s1_link_word mine = menu_word(m);
                s1_link_go(&m->kept->link, &mine);
                m->result = 1;
            }
            else if (m->screen == 0) m->screen = 1;
            else if (m->mode == 2) { m->pick[0] = s1_champ_stage_at(g_ch.stage).race; g_ch.car = m->pick[1]; s1_champ_save(); m->result = 1; }  /* 0x28f22 */
            else m->result = 1;
            break;
        /* 0x2821e: back from the tracks is the name screen */
        case OS_KEY_ESCAPE: if (m->mode == S1_MODE_NETWORK) menu_link_over(m);          /* 0x281c2 */
                          else if (m->mode == 2) m->page = 6; else if (m->screen == 1) m->screen = 0;
                          else { m->page = -2; m->next_page = -1; m->next_screen = 0; } break;
        case OS_KEY_F11:
            host_full_screen();
            break;
        case OS_KEY_F12: {
            char name[64];
            snprintf(name, sizeof name, "menu_%03d.ppm", m->shots++);
            write_ppm(name);
            printf("saved %s\n", name);
            break;
        }
        default: break;
        }
    }
}

/* the menu is left: the settings kept, the order for the race or the intro */
static void s1_menu_end(s1_menu_state *m)
{
    /* the window stays: it is the program's, not the menu's */
    {
        if (!m->shotfile[0] && !getenv("OS_MENU_KEYS")) {
            g_cfg.detail = g_opt_detail;
            if (m->result == 1 && !m->rplfile[0]) { g_cfg.car = m->pick[1]; if (m->mode != 2) g_cfg.track = m->pick[0]; }
            g_cfg.diff = g_opt_diff; g_cfg.laps = g_opt_laps; g_cfg.speech = g_opt_speech; g_cfg.music = g_opt_music;
            cfg_save();
        }
        /* THE ORDER for the race, or for the intro: what the pages say */
        memset(m->order, 0, sizeof *m->order);
        m->order->track = m->pick[0] + 1;
        m->order->car = m->pick[1];
        m->order->difficulty = g_opt_diff == 3 ? 4 : g_opt_diff;                    /* 0x2a131: the fourth is file E */
        m->order->laps = g_laps_of[g_opt_laps & 3];
        m->order->speech = g_opt_speech != 0;
        m->order->music = g_opt_music != 0;
        m->order->mode = m->mode == S1_MODE_CONES || m->mode == S1_MODE_SLALOM || m->mode == S1_MODE_ATTACK ? m->mode : 1;
        m->order->ghost = m->mode == S1_MODE_ATTACK && m->resume;
        m->order->cheat = m->cheat_word | s1_race_order_turns();
        if (m->mode == 2 && m->result == 1) {          /* 0x28ef6: three laps, the league's opponents */
            static const int file[4] = { 0, 1, 2, 4 };
            m->order->difficulty = file[s1_champ_stage_at(g_ch.stage).league & 3];
            m->order->laps = 3;
            m->order->championship = 1;
        }
        if (m->mode == S1_MODE_NETWORK && m->result == 1) {          /* 0x2a460: as the one has it who chose */
            const s1_link_word *race = &m->kept->link.race;
            const char *script = getenv("OS_MENU_KEYS"), *on = script && script_at >= 0 ? strchr(script + script_at, '|') : NULL;
            m->kept->script_at = on ? (int)(on - script) + 1 : 0;      /* (a test's goes on after the race) */
            m->order->network = 1;
            m->order->track = race->track + 1;
            m->order->difficulty = race->difficulty;
            m->order->laps = race->laps;
            m->order->cheat = race->cheat | s1_race_order_turns();
        } else if (m->kept->link.open) s1_link_leave(&m->kept->link, 1);
        if (m->rplfile[0] && m->result == 1) {         /* a record's replay: the race as it was */
            m->order->difficulty = m->rplhead.diff;
            m->order->laps = m->rplhead.laps;
            m->order->cheat = m->rplhead.cheat;
            m->order->replay = 1;
            snprintf(m->order->replay_file, sizeof m->order->replay_file, "%s", m->rplfile);
        }
        /* and what the menu remembers for its next time (s1_menu_memory) */
        m->kept->menu.there = 1;
        m->kept->menu.difficulty = g_opt_diff; m->kept->menu.laps = g_opt_laps;
        m->kept->menu.speech = g_opt_speech; m->kept->menu.music = g_opt_music;
        m->kept->menu.cheat = m->cheat_word;
        memcpy(m->kept->menu.line, m->sel, sizeof m->kept->menu.line);
    }
    snd_close();
}

/*
 * THE STEP, once a picture (engine/flow.h's answers): the keys of the picture that was shown,
 * then the next turn up to its picture.  OS_STEP_OVER with what the menu ends in: 0 = the program
 * is to end, 1 = a race, 2 = the intro (nothing touched for a while); the order given to
 * s1_menu_begin says what was chosen, also for the intro.
 */
os_step_next s1_menu_step(int *result)
{
    s1_menu_state *m = &g_menu;
    if (m->after) {
        res_started();
        os_keys_begin(&m->keys);
        switch (m->after) {
        case S1_MENU_AFTER_LEAVING: s1_menu_keys_leaving(m); break;
        case S1_MENU_AFTER_NAME:    s1_menu_keys_name(m); break;
        case S1_MENU_AFTER_CHAMP:   s1_menu_keys_champ(m); break;
        case S1_MENU_AFTER_PAGE:    s1_menu_keys_page(m); break;
        case S1_MENU_AFTER_LINK:    s1_menu_keys_link(m); break;
        default:                    s1_menu_keys_pick(m); break;
        }
        menu_held(m);
        m->after = 0;
    }
    if (m->result < 0 && (m->after = s1_menu_turn(m)) != 0) {
        if (getenv("OS_MENULOG"))               /* a test: the menu as each picture shows it */
            printf("menu %u page %d screen %d shown %d line %d pick %d %d name %.3s at %d fade %.2f idle %.1f result %d\n", (unsigned)host_ms(),
                   m->page, m->screen, m->scr_shown, m->page >= 0 ? m->sel[m->page] : -1, m->pick[0], m->pick[1], g_save.name, m->name_pos, m->fade, m->idle, m->result);
        return OS_STEP_PICTURE;
    }
    s1_menu_end(m);
    *result = m->result;
    return OS_STEP_OVER;
}

/*
 * THE MENU'S STATE (engine/state.h): where it stands -- screen, page, lines, picks, the name,
 * the words typed, its fades and clocks --, the options' five lines, and the picture it showed
 * last, which a screen going dark shows again.  The pictures and texts it began with are the
 * game's files; the one that changes with the stage or the track is loaded here when the state
 * has another.
 */
void s1_menu_state_list(os_state *io)
{
    s1_menu_state *m = &g_menu;
    static const s1_menu_item *const pages[5] = { g_page_main, g_page_options, g_page_special, g_page_records, g_page_attack };
    int32_t said = !m->rpl_msg ? 0 : m->rpl_msg == menu_rpl_said(1) ? 1 : 2;
    int32_t lines = -1;                         /* which page's lines are in hand: none before the first page */
    for (int i = 0; i < 5; i++) if (m->items == pages[i]) lines = i;
    const int pic_was = m->champ_pic;
    os_state_var(io, m->after);
    os_state_var(io, m->frozen);
    os_state_var(io, m->rplhead);
    os_state_var(io, m->page_sig);
    os_state_var(io, m->typed);
    os_state_var(io, m->rplfile);
    os_state_bytes(io, m->pick, offsetof(s1_menu_state, idle) + sizeof m->idle - offsetof(s1_menu_state, pick));
    os_state_number(io, &said);
    os_state_number(io, &lines);
    os_state_var(io, g_track_max); os_state_var(io, g_car_max); os_state_var(io, g_menu_tick);
    os_state_var(io, g_opt_detail); os_state_var(io, g_opt_diff); os_state_var(io, g_opt_laps);
    os_state_var(io, g_opt_speech); os_state_var(io, g_opt_music);
    os_state_var(io, g_page_options[OPT_DIFF].max);
    os_state_var(io, script_t); os_state_var(io, script_on); os_state_var(io, script_at); os_state_var(io, script_shots);
    if (os_state_reading(io)) {
        m->rpl_msg = menu_rpl_said(said);
        m->items = lines >= 0 && lines < 5 ? pages[lines] : NULL;
        if (m->champ_pic >= 0 && m->champ_pic != pic_was && m->order) menu_champ_picture(m, m->champ_pic);
    }
}
