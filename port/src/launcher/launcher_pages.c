/*
 * launcher_pages.c - the launcher's pages: the choice of the game, its options, and the controls
 * (launcher_controls.c).  The port's own.  Their loop is launcher_engine.c, which shows them in the
 * room of letters of Screamer's menu: it asks here what they say, where they stand and what a
 * choice on them does.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/glide/gpu_backend.h"
#include "common/picture.h"
#include "common/sound.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_scene.h"
#include "common/detail.h"
#include "launcher/launcher_controls.h"
#include "launcher/launcher_pages.h"
#include "launcher/launcher_profile.h"
#include "launcher/launcher_settings.h"

/* the pages' lines, among the menu's texts */
void launcher_texts(void)
{
    for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)snprintf(g_menu_text[os_launch_profiles[i].label],sizeof g_menu_text[0],"%s",os_launch_profiles[i].title);
    snprintf(g_menu_text[70],sizeof g_menu_text[70],"BACKEND: %s",launcher_backend_word(os_backend()));
    strcpy(g_menu_text[79],"OPTIONS");
    strcpy(g_menu_text[83],"CONTROLS");
    strcpy(g_menu_text[LAUNCH_LINE_IMAGE],"OPEN DISC IMAGE");
    launcher_settings_load();launcher_options_text();
}

/* the page the launcher opens on, in *page, and the lines lit in sel[] */
void launcher_open(int *page, int sel[])
{
    *page=getenv("OS_BACKEND_FOCUS")?PAGE_LAUNCH_OPTIONS:PAGE_GAME;sel[PAGE_GAME]=launcher_selection(g_cfg.game);
    sel[PAGE_LAUNCH_OPTIONS]=getenv("OS_BACKEND_FOCUS")?launcher_options_row(LAUNCH_LINE_BACKEND):launcher_options_row(74);
    unsetenv("OS_BACKEND_FOCUS");
}

int launcher_is_page(int page)
{
    return page == PAGE_GAME || page == PAGE_LAUNCH_OPTIONS || page == PAGE_LAUNCH_CONTROLS;
}

/* a page's lines, and how many */
const s1_menu_item *launcher_items(int page, int *n)
{
    if (page == PAGE_GAME) { *n = launcher_entries(); return g_page_game; }
    if (page == PAGE_LAUNCH_CONTROLS) { *n = LAUNCH_CONTROLS_LINES; return g_page_launch_controls; }
    *n = launcher_options();
    return g_page_launch_options;
}

/* the options' values change where they stand: only their letters turn, the page is not built again */
int launcher_values_turn(int page)
{
    return page == PAGE_LAUNCH_OPTIONS || page == PAGE_LAUNCH_CONTROLS;
}

/* the parts of a line whose letters turn by themselves when what they say changes: 0 the words at
   the left, 1 the value (or the key), 2 the controller's */
int launcher_line_part(int page, int row, int at)
{
    (void)row;
    if (page == PAGE_LAUNCH_CONTROLS) return at < LAUNCH_KEY_AT ? 0 : at < LAUNCH_PAD_AT ? 1 : 2;
    return page == PAGE_LAUNCH_OPTIONS && at >= LAUNCH_VALUE_AT;
}

/* once a picture, before the page is drawn: which part of the line is lit */
void launcher_step(int page, int row)
{
    if (page == PAGE_LAUNCH_CONTROLS) launcher_controls_step();
    g_ms_part = page == PAGE_LAUNCH_CONTROLS ? launcher_controls_column(row) : 0;
}

/* what a disc image that could not be begun is answered with, at the foot of the games' page, for a few seconds */
static char g_image_note[80];
static uint32_t g_image_note_until;

static void image_note(const char *text)
{
    snprintf(g_image_note, sizeof g_image_note, "%s", text);
    g_image_note_until = (uint32_t)host_ms() + 6000;
}

/* the sign that the options' list has lines that are not shown, before its first line or after its last: a small
   arrowhead at the right of that line, where the picture is free, in the colour of the launcher's small words */
#define LAUNCH_VERSION_WORDS_Y 52
static void more_sign(int y, int down)
{
    for (int r = 0; r < 5; r++) {
        const int half = down ? 4 - r : r;
        for (int x = -half; x <= half; x++)
            for (int k = 0; k < g_s * g_s; k++) hud_put((311 + x) * g_s + k % g_s, (y + r) * g_s + k / g_s, 2 * 16 + (x == -half || x == half ? 8 : 14));
    }
}

/* and over it, the words at the foot of the picture */
void launcher_words(int page, int row)
{
    if (page == PAGE_LAUNCH_CONTROLS) hud_text_centred(0xbe, launcher_controls_hint(row), 0, 2);
    if (page == PAGE_LAUNCH_OPTIONS) {
        /* a game's version, whole: the line itself has a short form of the name.  Said between the title and the
           list -- the page's seven lines reach the foot of the picture */
        int n;
        const s1_menu_item *items = launcher_items(page, &n);
        const int game = row >= 0 && row < n ? launcher_line_version(items[row].line) : 0;
        int above, below;
        launcher_options_more(&above, &below);
        if (above) more_sign(72, 0);
        if (below) more_sign(184, 1);
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_FRAMES) {
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, g_launch.frames == HOST_RATE_FAST ? "60HZ (INTERPOLATED)"
                             : g_launch.frames == HOST_RATE_SLOW ? "30HZ - THE SAME SPEED" : "50HZ - THE SPEED OF THE ORIGINAL", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_NETWORK) {
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, g_cfg.network_fixes ? "NETWORK GAME - FAULTS CORRECTED" : "NETWORK GAME - AS THE ORIGINAL", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_DETAIL) {
            static const char *const said[DETAIL_LEVELS] = { "ALL GAMES - LESS SCENERY", "ALL GAMES - A SHORTER VIEW", "ALL GAMES - AS THE ORIGINAL",
                                                             "ALL GAMES - A LONGER VIEW", "SOME BUILDINGS MAY LOOK WRONG" };
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, said[g_launch.detail], 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_VIEW) {
            static const char *const said[5] = { "RACES START IN THE VIEW USED LAST", "RACES START IN THE ROAD VIEW", "IN SCREAMER RALLY THE BONNET VIEW",
                                                 "IN SCREAMER 2 THE BONNET VIEW", "RACES START IN THE FAR VIEW" };
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, said[g_launch.view], 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_RUMBLE) {
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, g_launch.rumble ? "CONTROLLERS VIBRATE IN RACES" : "CONTROLLERS DO NOT VIBRATE", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_CARFIX) {
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, g_launch.car_fix ? "SCR 2 RALLY - FAULT CORRECTED" : "SCR 2 RALLY - AS THE ORIGINAL", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_PHYSICS) {
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, screamer_physics_of(g_launch.physics) == 30 ? "SCREAMER - AS ON A PENTIUM 133" : "SCREAMER - AS ON A PENTIUM II", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_PHYSICS_2) {
            const int steps = screamer2_physics_of(g_launch.physics_2);
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, steps == 20 ? "SCREAMER 2 - AS ON A PENTIUM 100" : steps == 40 ? "PENTIUM 200 - SOME SLOW STARTS"
                             : "SCREAMER 2 - AS ON A PENTIUM 166", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_PHYSICS + 1) {
            const int steps = rally_physics_of(g_launch.rally_physics);
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, steps == 30 ? "RALLY - AS ON A PENTIUM 166" : steps == 40 ? "RALLY - AS ON A PENTIUM MMX 233"
                             : "RALLY - AS ON A PENTIUM II", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_LOGO) {
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, g_cfg.logo ? "3DFX LOGO - WITH VOODOO.OVL" : "3DFX LOGO - NOT SHOWN", 0, 2);
            return;
        }
        if (row >= 0 && row < n && items[row].line == LAUNCH_LINE_MUSIC) {
            /* what the three values are (the font has no apostrophe) */
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, g_cfg.music_from == MUSIC_FROM_FM ? "SCREAMER - THE SOUND CARD MUSIC"
                             : g_cfg.music_from == MUSIC_FROM_CD ? "SCREAMER - THE CD AUDIO TRACKS" : "SCREAMER - THE CD OR ELSE FM", 0, 2);
            return;
        }
        if (row >= 0 && row < n && launcher_mixer(items[row].line)) {
            static const char *const says[3] = { "DOS MIXER - VOLUME OF THE CD MUSIC", "DOS MIXER - VOLUME OF THE EFFECTS", "DOS MIXER - SCREAMER FM MUSIC" };
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, says[items[row].line - LAUNCH_LINE_MIXER], 0, 2);
            return;
        }
        if (!game) return;
        static const char *const called[4] = { "", "SCREAMER", "SCREAMER 2", "SCREAMER RALLY" };
        char name[160], text[260];
        if (!os_game_available(game)) {
            snprintf(text, sizeof text, "%s WAS NOT FOUND", called[game]);
            hud_text_centred(LAUNCH_VERSION_WORDS_Y, text, 0, 2);
            return;
        }
        launcher_version_text(game, name, sizeof name);
        /* (a name too long by itself is without its last word: "... SOLD OUT)" of "... SOLD OUT SOFTWARE)") */
        char *const last = hud_text(0, 0, name, 0, 2, 0) > 316 ? strrchr(name, ' ') : NULL;
        if (last) strcpy(last, ")");
        /* (one line, as long as the picture is wide: with fewer words where the name is long) */
        const int at = os_game_version(game) + 1, of = os_game_versions(game);
        snprintf(text, sizeof text, "%s - VERSION %d OF %d: %s", called[game], at, of, name);
        if (hud_text(0, 0, text, 0, 2, 0) > 316) snprintf(text, sizeof text, "%s %d/%d: %s", called[game], at, of, name);
        if (hud_text(0, 0, text, 0, 2, 0) > 316) snprintf(text, sizeof text, "%s: %s", called[game], name);
        if (hud_text(0, 0, text, 0, 2, 0) > 316) snprintf(text, sizeof text, "%s", name);
        hud_text_centred(LAUNCH_VERSION_WORDS_Y, text, 0, 2);
        return;
    }
    if (page != PAGE_GAME) return;
    if (g_image_note[0] && (int32_t)(g_image_note_until - (uint32_t)host_ms()) > 0) hud_text_centred(0xbd, g_image_note, 0, 2);
    else g_image_note[0] = 0;
}

/* the next version of a game, or the one before, chosen and kept */
static void version_turn(int game, int by)
{
    const int n = os_game_versions(game);
    if (n < 2) return;
    os_game_version_choose(game, (os_game_version(game) + n + by) % n);
    launcher_settings_save(); launcher_options_text();
}

/* a volume of the mixer's: the value before or after, heard at once (the settings file's, as MUSIC is) */
static void mixer_turn(int line, int by)
{
    int *const percent = launcher_mixer(line);
    *percent = mixer_step(*percent, by);
    mixer_apply(); cfg_save(); launcher_options_text();
}

/* a page that takes its keys itself; 1: this one was its own */
int launcher_event(int *page, int *row, const os_event *ev)
{
    if (*page == PAGE_LAUNCH_OPTIONS && (ev->key == OS_KEY_UP || ev->key == OS_KEY_DOWN)) {
        /* the lit line at the first or last place shown, and more lines beyond: the list moves under it, and
           is simply there, as a page turned to is */
        const int down = ev->key == OS_KEY_DOWN;
        if (*row != (down ? LAUNCH_OPTIONS_SHOWN - 1 : 0) || !launcher_options_move(down ? 1 : -1)) return 0;
        int n;
        const s1_menu_item *items = launcher_items(*page, &n);
        launcher_options_text();
        s1_ms_page_build(items, n, *row, 0);
        snd_play(1);
        return 1;
    }
    if (*page == PAGE_LAUNCH_OPTIONS && ev->key == OS_KEY_LEFT) {
        /* a game's version, a volume: the one before (ENTER and RIGHT, the menu's own, take the next) */
        int n;
        const s1_menu_item *items = launcher_items(*page, &n);
        const int line = *row >= 0 && *row < n ? items[*row].line : 0, game = launcher_line_version(line);
        if (launcher_mixer(line)) mixer_turn(line, -1);
        else if (game) version_turn(game, -1);
        else return 0;
        snd_play(1);
        return 1;
    }
    if (*page != PAGE_LAUNCH_CONTROLS) return 0;
    const int what = launcher_controls_event(ev, row);
    if (what == 2) *page = PAGE_GAME;
    return what != 0;
}

/* the room's row the first line of the games' page is on; -1 for any other page */
int launcher_first_row(const s1_menu_item *items, int n)
{
    return items == g_page_game ? (n==6?3:4) : -1;
}

/* how high line i of a page is, y where the menu would have it: the launcher's pages have their
   own places when there are more lines than the game's pages have (six at most, rows 2..12).
   The options' seven: the first where a page of five has its first (row 3, clear of the title),
   the last where the menu would put a seventh (row 13), the lines one cube's width apart --
   the letters keep their size.  The games' page with six lines (three games, OPEN DISC IMAGE,
   OPTIONS, CONTROLS) has them at the first six of those places, so that the foot of the picture
   stays free for what an image that cannot be begun is answered with */
int launcher_line_y(const s1_menu_item *items, int n, int i, int y)
{
    if (items==g_page_launch_controls) return 1330 - i*0x2a8;
    if ((items==g_page_launch_options && n>6) || (items==g_page_game && n==6)) return 3*-0x180+0x820 - i*0x280;
    return items==g_page_game && n>6 ? 600-i*520 : y;
}

void launcher_camera(int page, camera *c)
{
    /* Centre the launcher below the original logos without shrinking its rows. */
    if(page==PAGE_GAME)c->z=0.0f;
    if(page==PAGE_LAUNCH_OPTIONS){c->y=LAUNCH_OPTIONS_DEPTH;c->z=0.0f;}
    if(page==PAGE_LAUNCH_CONTROLS){c->y=LAUNCH_CONTROLS_DEPTH;c->z=0.0f;}
}

/* OS_MENU_TRACE: said once, when the games' page has been shown */
void launcher_shown(int page, int row, int n)
{
    static int traced;
    if (page == PAGE_GAME && !traced && getenv("OS_MENU_TRACE")) {
        fprintf(stderr, "launcher displayed: selected=%d rows=%d\n", row, n);
        traced = 1;
    }
}

/* a click at mx, my: the line under it, -1 for none, and which of its letters is the nearest */
int launcher_mouse_row(int page, float mx, float my, int *at)
{
    float best=32.0f,across=1e9f;int row=-1;
    *at=0;
    for(int k=0;k<S1_MS_LETTERS;k++)if(g_ml[k].used) {
        const s1_ms_letter *letter=&g_ml[k];
        float depth=(page==PAGE_LAUNCH_OPTIONS?LAUNCH_OPTIONS_DEPTH:page==PAGE_LAUNCH_CONTROLS?LAUNCH_CONTROLS_DEPTH:4100.0f)-letter->pos[2];
        if(depth<=0)continue;
        float y=(0.5f-letter->pos[1]*GAME_FOCAL/(200.0f*depth))*(float)HOST_SCREEN_H;
        float distance=fabsf(my-y);
        if(distance<best){best=distance;row=g_ml[k].line;}
    }
    for(int k=0,n=0,line=-1;k<S1_MS_LETTERS && row>=0;k++)if(g_ml[k].used) {
        n=g_ml[k].line==line?n+1:0;line=g_ml[k].line;
        float depth=(page==PAGE_LAUNCH_CONTROLS?LAUNCH_CONTROLS_DEPTH:LAUNCH_OPTIONS_DEPTH)-g_ml[k].pos[2];
        float distance=fabsf(mx-(0.5f-g_ml[k].pos[0]*GAME_FOCAL/(320.0f*depth))*(float)HOST_SCREEN_W);
        if(line==row && distance<across){across=distance;*at=n;}
    }
    return row;
}

/* a click on letter `at` of a line, on a page that takes it itself */
int launcher_click(int *page, int row, int at)
{
    if (*page != PAGE_LAUNCH_CONTROLS) return 0;
    if (launcher_controls_click(row, at) == 2) *page = PAGE_GAME;
    return 1;
}

/* ENTER on line `row` (the item `it`); returns the page that is shown next */
int launcher_enter(int page, int row, const s1_menu_item *it)
{
    if(page==PAGE_LAUNCH_CONTROLS)return page;          /* (launcher_event and the click take them all) */
    if(page==PAGE_LAUNCH_OPTIONS) {
        (void)row;
        if(it->line==78)return PAGE_GAME;
        if(it->line==74 && g_launch.renderer)return page;   /* (3Dfx: one size, launcher_options_text) */
        if(it->line==74)g_launch.res=!g_launch.res;
        if(it->line==75)g_launch.colors=!g_launch.colors;
        if(it->line==76 && os_3dfx_available())g_launch.renderer=!g_launch.renderer;
        if(it->line==LAUNCH_LINE_FRAMES){      /* 30, 50, 60 and round */
            g_launch.frames=g_launch.frames==HOST_RATE_SLOW?HOST_RATE:g_launch.frames==HOST_RATE?HOST_RATE_FAST:HOST_RATE_SLOW;
            host_frame_rate(g_launch.frames);
        }
        if(it->line==81)g_launch.mirror=!g_launch.mirror;
        if(it->line==82)g_launch.updown=!g_launch.updown;
        if(it->line==LAUNCH_LINE_MUSIC){g_cfg.music_from=(g_cfg.music_from+1)%MUSIC_FROMS;cfg_save();}      /* (the settings file's, as the volumes are) */
        if(it->line==LAUNCH_LINE_NETWORK){g_cfg.network_fixes=!g_cfg.network_fixes;cfg_save();}
        if(it->line==LAUNCH_LINE_DETAIL)g_launch.detail=(g_launch.detail+1)%DETAIL_LEVELS;
        if(it->line==LAUNCH_LINE_VIEW)g_launch.view=(g_launch.view+1)%5;
        if(it->line==LAUNCH_LINE_RUMBLE)g_launch.rumble=!g_launch.rumble;
        if(it->line==LAUNCH_LINE_CARFIX)g_launch.car_fix=!g_launch.car_fix;
        if(it->line==LAUNCH_LINE_PHYSICS)g_launch.physics=screamer_physics_of(g_launch.physics)==30?50:30;
        if(it->line==LAUNCH_LINE_PHYSICS_2){      /* 30, 40, 20 and round */
            const int steps=screamer2_physics_of(g_launch.physics_2);
            g_launch.physics_2=steps==40?20:steps+10;
        }
        if(it->line==LAUNCH_LINE_PHYSICS+1){      /* 30, 40, 50 and round */
            const int steps=rally_physics_of(g_launch.rally_physics);
            g_launch.rally_physics=steps==50?30:steps+10;
        }
        if(it->line==LAUNCH_LINE_LOGO){g_cfg.logo=!g_cfg.logo;cfg_save();}
        if(launcher_mixer(it->line)){mixer_turn(it->line,1);return page;}
        if(launcher_line_version(it->line)){version_turn(launcher_line_version(it->line),1);return page;}
        if(it->line==LAUNCH_LINE_BACKEND) {
            int next=g_launch.backend==OS_BACKEND_METAL?OS_BACKEND_OPENGL:g_launch.backend==OS_BACKEND_OPENGL?OS_BACKEND_CPU:OS_BACKEND_METAL;
            if(!os_gpu_backend_available(next))return page;
            g_launch.backend=next;
        }
        launcher_settings_save();launcher_options_text();
        return page;
    }
    if(it->line==79)return PAGE_LAUNCH_OPTIONS;
    if(it->line==83){launcher_controls_open();return PAGE_LAUNCH_CONTROLS;}
    int line=it->line;
    if(line==LAUNCH_LINE_IMAGE) {
        /* OPEN DISC IMAGE, picked in the system's window: the game on it is begun as from its own line; one that cannot be
           read or holds none of the three is said at the foot of the page, and the page stays */
        static const char *const endings[] = { "cue", "chd", NULL };
        char path[1024], why[400] = "";
        if (host_file_pick("A disc image of Screamer, Screamer 2 or Screamer Rally: a .cue file with its .bin files, or a .chd",
                           endings, g_launch.image_folder, path, sizeof path) <= 0) return page;
        snprintf(g_launch.image_folder, sizeof g_launch.image_folder, "%s", path);
        char *slash = strrchr(g_launch.image_folder, '/');
#ifdef _WIN32
        if (strrchr(g_launch.image_folder, '\\') > slash) slash = strrchr(g_launch.image_folder, '\\');
#endif
        if (slash) *slash = 0;
        launcher_settings_save();
        const int game = os_game_image(path, why, sizeof why);
        if (!game) {
            fprintf(stderr, "launcher: \"%s\" is not begun: %s\n", path, why);
            image_note(strstr(why, "none of the three") ? "THIS DISC HOLDS NONE OF THE THREE GAMES" : "THIS DISC IMAGE CANNOT BE READ");
            return page;
        }
        line = game == OS_GAME_SCREAMER ? 66 : game == OS_GAME_SCREAMER2 ? 67 : 71;
    }
    /* the port's: the game chosen, kept, and begun */
    const os_launch_profile*profile=NULL;
    for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)if(os_launch_profiles[i].label==line){profile=os_launch_profiles+i;break;}
    if(!profile)return page;
    g_cfg.game = profile->saved_id;
    cfg_save();
    setenv("OS_GAME_CHOSEN", "1", 1);
    unsetenv("OS_INTRO_DONE");
    unsetenv("OS_LOGO_DONE");
    launcher_settings_save();
    launcher_picture_options();
    if(g_launch.backend!=os_backend())host_window_close();
    os_select_backend(g_launch.backend);
    os_select_backend(os_backend()); /* launcher selection survives each game's defaults */
    os_select_renderer(profile->game==OS_GAME_SCREAMER?0:g_launch.renderer,
                       profile->game==OS_GAME_SCREAMER?0:g_launch.colors);
    if (!os_select_game_fit(profile->game)) os_fail(NULL);
    setenv("OS_RES",g_launch.res || os_renderer()?"high":"low",1);
    res_started();
    os_go(1, NULL, NULL);
    return page;
}

/* ESC: 1 with the page before in *page; 0 when it leaves the launcher, and the program */
int launcher_back(int *page)
{
    if (*page == PAGE_LAUNCH_OPTIONS || *page == PAGE_LAUNCH_CONTROLS) { *page = PAGE_GAME; return 1; }
    return 0;
}
