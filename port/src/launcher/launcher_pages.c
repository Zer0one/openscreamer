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

/* the section whose page this is, -1 for any other page */
static int section_of(int page) { return page >= PAGE_LAUNCH_SECTION && page < LAUNCH_PAGES ? page - PAGE_LAUNCH_SECTION : -1; }
static const char *const g_section_title[LAUNCH_SECTIONS] = { "SYSTEM OPTIONS", "VIDEO OPTIONS", "AUDIO OPTIONS", "INPUT OPTIONS" };

/* the pages' lines, among the menu's texts */
void launcher_texts(void)
{
    for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)snprintf(g_menu_text[os_launch_profiles[i].label],sizeof g_menu_text[0],"%s",os_launch_profiles[i].title);
    snprintf(g_menu_text[70],sizeof g_menu_text[70],"BACKEND: %s",launcher_backend_word(os_backend()));
    strcpy(g_menu_text[79],"OPTIONS");
    strcpy(g_menu_text[83],"CONTROLS");
    strcpy(g_menu_text[LAUNCH_LINE_IMAGE],"OPEN DISC IMAGE");
    for(int i=0;i<LAUNCH_SECTIONS;i++)strcpy(g_menu_text[LAUNCH_LINE_SECTION+i],g_section_title[i]);
    launcher_settings_load();launcher_options_text();
}

/* the page the launcher opens on, in *page, and the lines lit in sel[] */
void launcher_open(int *page, int sel[])
{
    *page=PAGE_GAME;sel[PAGE_GAME]=launcher_selection(g_cfg.game);
    if(getenv("OS_BACKEND_FOCUS")) {
        *page=PAGE_LAUNCH_SECTION+SECTION_VIDEO;
        sel[PAGE_LAUNCH_OPTIONS]=SECTION_VIDEO;sel[*page]=launcher_options_row(SECTION_VIDEO,LAUNCH_LINE_BACKEND);
    }
    unsetenv("OS_BACKEND_FOCUS");
}

int launcher_is_page(int page)
{
    return page >= PAGE_GAME && page < LAUNCH_PAGES;
}

/* a page's lines, and how many */
const s1_menu_item *launcher_items(int page, int *n)
{
    if (page == PAGE_GAME) { *n = launcher_entries(); return g_page_game; }
    if (page == PAGE_LAUNCH_CONTROLS) { *n = LAUNCH_CONTROLS_LINES; return g_page_launch_controls; }
    if (page == PAGE_LAUNCH_OPTIONS) { *n = LAUNCH_SECTIONS + 1; return g_page_launch_options; }
    *n = launcher_options(section_of(page));
    return g_page_launch_section;
}

/* the options' values change where they stand: only their letters turn, the page is not built again */
int launcher_values_turn(int page)
{
    return section_of(page) >= 0 || page == PAGE_LAUNCH_CONTROLS;
}

/* the parts of a line whose letters turn by themselves when what they say changes: 0 the words at
   the left, 1 the value (or the key), 2 the controller's */
int launcher_line_part(int page, int row, int at)
{
    (void)row;
    if (page == PAGE_LAUNCH_CONTROLS) return at < LAUNCH_KEY_AT ? 0 : at < LAUNCH_PAD_AT ? 1 : 2;
    return section_of(page) >= 0 && at >= LAUNCH_VALUE_AT;
}

/* once a picture, before the page is drawn: which part of the line is lit */
void launcher_step(int page, int row)
{
    if (page == PAGE_LAUNCH_CONTROLS) launcher_controls_step();
    g_ms_part = page == PAGE_LAUNCH_CONTROLS ? launcher_controls_column(row) : 0;
}

/* what a disc image that could not be begun is answered with, in the games' page's words, for a few seconds */
static char g_image_note[80];
static uint32_t g_image_note_until;

static void image_note(const char *text)
{
    snprintf(g_image_note, sizeof g_image_note, "%s", text);
    g_image_note_until = (uint32_t)host_ms() + 6000;
}

/* the sign that the options' list has lines that are not shown, before its first line or after its last: a small
   arrowhead at the right of that line, where the picture is free, in the colour of the launcher's small words */
static void more_sign(int y, int down)
{
    for (int r = 0; r < 5; r++) {
        const int half = down ? 4 - r : r;
        for (int x = -half; x <= half; x++)
            for (int k = 0; k < g_s * g_s; k++) hud_put((311 + x) * g_s + k % g_s, (y + r) * g_s + k / g_s, 2 * 16 + (x == -half || x == half ? 8 : 14));
    }
}

/* THE WORDS OF THE PAGES, in the letters of Screamer's menu, and where they stand on every one of them: the page's
   name between the logo and its first line, what the lit line means at the foot, under the last.  What the foot
   says is in the menu's smaller letters, without the room the game leaves between two (the byte 3, common/text.h), and
   in the light blue of its palette, so that the lit line stays the brightest;
   it always has this form: whom it is for, a dash, what the value does. */
enum { TITLE_Y = 47, WORDS_Y = 190 };
static void page_title(const char *text) { hud_text_centred(TITLE_Y, text, 0, 2); }
static void page_words(const char *text)
{
    char line[200];
    snprintf(line, sizeof line, "\003%s", text);
    for (size_t n = strlen(line); n && hud_text(0, 0, line, 1, 10, 0) > 316; ) line[--n] = 0;      /* (files of no known release: their folder's name) */
    hud_text_centred(WORDS_Y, line, 1, 10);
}

/* a game's version, whole (the line itself has a short form of the name), and which it is of those found, where
   there are more.  One form for every version of the three games: the longest of them fits the picture without the
   publisher's last word ("SOLD OUT" for "SOLD OUT SOFTWARE") */
static void version_words(int game, char *out, size_t size)
{
    char name[160], *const word = name;
    if (!os_game_available(game)) { snprintf(out, size, "%s - NOT FOUND", game == 1 ? "SCREAMER" : game == 2 ? "SCREAMER 2" : "SCREAMER RALLY"); return; }
    launcher_version_text(game, name, sizeof name);
    char *const last = strstr(word, " SOFTWARE)");
    if (last) strcpy(last, ")");
    const int of = os_game_versions(game);
    if (of > 1) snprintf(out, size, "%s - %d OF %d", name, os_game_version(game) + 1, of);
    else snprintf(out, size, "%s", name);
}

/* what the lit line of a section's page means as it stands (the letters have no apostrophe and no comma) */
#define TWO_GAMES "SCREAMER 2 / RALLY - "
static const char *option_words(int line)
{
    static char text[200];
    const int game = launcher_line_version(line), steps_2 = screamer2_physics_of(g_launch.physics_2), steps_r = rally_physics_of(g_launch.rally_physics);
    if (game) { version_words(game, text, sizeof text); return text; }
    switch (line) {
    case LAUNCH_LINE_NETWORK:   return g_cfg.network_fixes ? "ALL GAMES - NETWORK FAULTS CORRECTED" : "ALL GAMES - AS THE ORIGINAL";
    case LAUNCH_LINE_PHYSICS:   return screamer_physics_of(g_launch.physics) == 30 ? "SCREAMER - AS ON A PENTIUM 133" : "SCREAMER - AS ON A PENTIUM II";
    case LAUNCH_LINE_PHYSICS_2: return steps_2 == 20 ? "SCREAMER 2 - AS ON A PENTIUM 100" : steps_2 == 40 ? "SCREAMER 2 - SOME STARTS MAY BE SLOW" : "SCREAMER 2 - AS ON A PENTIUM 166";
    case LAUNCH_LINE_PHYSICS + 1:
        return steps_r == 30 ? "SCREAMER RALLY - AS ON A PENTIUM 166" : steps_r == 40 ? "SCREAMER RALLY - AS ON A PENTIUM MMX 233" : "SCREAMER RALLY - AS ON A PENTIUM II";
    case LAUNCH_LINE_CARFIX:    return g_launch.car_fix ? TWO_GAMES "FAULT CORRECTED" : TWO_GAMES "AS THE ORIGINAL";
    case 74:                    return g_launch.renderer ? "3DFX - ALWAYS 640X480" : "ALL GAMES - SIZE OF THE PICTURE";
    case LAUNCH_LINE_FRAMES:    return g_launch.frames == HOST_RATE_FAST ? "ALL GAMES - SMOOTHER AT THE SAME SPEED"
                                     : g_launch.frames == HOST_RATE_SLOW ? "ALL GAMES - LESS SMOOTH AT THE SAME SPEED" : "ALL GAMES - AS THE ORIGINAL";
    case LAUNCH_LINE_DETAIL: {
        static const char *const said[DETAIL_LEVELS] = { "ALL GAMES - THE LEAST SCENERY", "ALL GAMES - LESS SCENERY", "ALL GAMES - AS THE ORIGINAL",
                                                         "ALL GAMES - MORE SCENERY", "ALL GAMES - SOME BUILDINGS MAY LOOK WRONG" };
        return said[g_launch.detail]; }
    case LAUNCH_LINE_VIEW: {
        static const char *const said[5] = { "ALL GAMES - THE VIEW USED LAST", "ALL GAMES - THE ROAD VIEW", "SCREAMER RALLY - THE BONNET VIEW",
                                             "SCREAMER 2 - THE BONNET VIEW", "ALL GAMES - THE FAR VIEW" };
        return said[g_launch.view]; }
    case 81:                    return g_launch.mirror ? "ALL GAMES - LEFT AND RIGHT SWAPPED" : "ALL GAMES - AS THE ORIGINAL";
    case 82:                    return g_launch.updown ? "ALL GAMES - UPSIDE DOWN" : "ALL GAMES - AS THE ORIGINAL";
    case 75:                    return g_launch.renderer ? "3DFX - ALWAYS 65K COLORS" : g_launch.colors ? TWO_GAMES "MORE COLORS" : TWO_GAMES "FEWER COLORS";
    case 76:                    return g_launch.renderer ? TWO_GAMES "3DFX GRAPHICS" : TWO_GAMES "SOFTWARE GRAPHICS";
    case LAUNCH_LINE_BACKEND:   return g_launch.backend == OS_BACKEND_CPU ? "3DFX - DRAWN BY THE PROCESSOR" : "3DFX - DRAWN BY THE GRAPHICS CARD";
    case LAUNCH_LINE_LOGO:      return g_cfg.logo ? TWO_GAMES "WITH VOODOO.OVL" : TWO_GAMES "NOT SHOWN";
    case LAUNCH_LINE_MUSIC:     return g_cfg.music_from == MUSIC_FROM_FM ? "SCREAMER - FM MUSIC" : g_cfg.music_from == MUSIC_FROM_CD ? "SCREAMER - CD MUSIC" : "SCREAMER - CD MUSIC OR ELSE FM";
    case LAUNCH_LINE_MIXER:     return "ALL GAMES - CD MUSIC ON THE DOS MIXER";
    case LAUNCH_LINE_MIXER + 1: return "ALL GAMES - EFFECTS ON THE DOS MIXER";
    case LAUNCH_LINE_MIXER + 2: return "SCREAMER - FM MUSIC ON THE DOS MIXER";
    case 83:                    return "ALL GAMES - KEYS AND CONTROLLERS";
    case LAUNCH_LINE_RUMBLE:    return g_launch.rumble ? "ALL GAMES - CONTROLLERS VIBRATE" : "ALL GAMES - NO VIBRATION";
    default:                    return "";
    }
}

/* and over the page, its words */
void launcher_words(int page, int row)
{
    const int section = section_of(page);
    if (page == PAGE_GAME) {
        if (g_image_note[0] && (int32_t)(g_image_note_until - (uint32_t)host_ms()) > 0) page_words(g_image_note);
        else g_image_note[0] = 0;
    }
    if (page == PAGE_LAUNCH_OPTIONS) page_title("OPTIONS");
    if (page == PAGE_LAUNCH_CONTROLS) { page_title("CONTROLS"); page_words(launcher_controls_hint(row)); }
    if (section >= 0) {
        int n, above, below;
        const s1_menu_item *items = launcher_items(page, &n);
        page_title(g_section_title[section]);
        if (row >= 0 && row < n) page_words(option_words(items[row].line));
        launcher_options_more(section, &above, &below);
        if (above) more_sign(65, 0);
        if (below) more_sign(175, 1);
    }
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
    const int section = section_of(*page);
    if (section >= 0 && (ev->key == OS_KEY_UP || ev->key == OS_KEY_DOWN)) {
        /* the lit line at the first or last place shown, and more lines beyond: the list moves under it, and
           is simply there, as a page turned to is */
        const int down = ev->key == OS_KEY_DOWN;
        if (*row != (down ? LAUNCH_OPTIONS_SHOWN - 1 : 0) || !launcher_options_move(section, down ? 1 : -1)) return 0;
        int n;
        const s1_menu_item *items = launcher_items(*page, &n);
        launcher_options_text();
        s1_ms_page_build(items, n, *row, 0);
        snd_play(1);
        return 1;
    }
    if (section >= 0 && ev->key == OS_KEY_LEFT) {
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
    if (what == 2) launcher_back(page);
    return what != 0;
}

/* how high line i of a page is, y where the menu would have it: the launcher's pages have places of their own, the
   first line clear of the page's name and the last of the words at the foot, the lines one cube's width apart (the
   CONTROLS page's, whose cubes are the smallest, a little more) */
int launcher_line_y(const s1_menu_item *items, int i, int y)
{
    if (items==g_page_game || items==g_page_launch_options) return 928 - i*0x280;
    if (items==g_page_launch_section) return 1440 - i*0x280;
    return items==g_page_launch_controls ? 1840 - i*0x2a8 : y;
}

/* how far the camera is from a page's letters, 0: where the room has it */
static float page_depth(int page)
{
    return section_of(page)>=0 ? LAUNCH_OPTIONS_DEPTH : page==PAGE_LAUNCH_CONTROLS ? LAUNCH_CONTROLS_DEPTH : 0.0f;
}

void launcher_camera(int page, camera *c)
{
    /* Centre the launcher below the original logos without shrinking its rows. */
    c->z=0.0f;
    if(page_depth(page)>0.0f)c->y=page_depth(page);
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
    const float from=page_depth(page)>0.0f?page_depth(page):4100.0f;
    float best=32.0f,across=1e9f;int row=-1;
    *at=0;
    for(int k=0;k<S1_MS_LETTERS;k++)if(g_ml[k].used) {
        const s1_ms_letter *letter=&g_ml[k];
        float depth=from-letter->pos[2];
        if(depth<=0)continue;
        float y=(0.5f-letter->pos[1]*GAME_FOCAL/(200.0f*depth))*(float)HOST_SCREEN_H;
        float distance=fabsf(my-y);
        if(distance<best){best=distance;row=g_ml[k].line;}
    }
    for(int k=0,n=0,line=-1;k<S1_MS_LETTERS && row>=0;k++)if(g_ml[k].used) {
        n=g_ml[k].line==line?n+1:0;line=g_ml[k].line;
        float depth=from-g_ml[k].pos[2];
        float distance=fabsf(mx-(0.5f-g_ml[k].pos[0]*GAME_FOCAL/(320.0f*depth))*(float)HOST_SCREEN_W);
        if(line==row && distance<across){across=distance;*at=n;}
    }
    return row;
}

/* a click on letter `at` of a line, on a page that takes it itself */
int launcher_click(int *page, int row, int at)
{
    if (*page != PAGE_LAUNCH_CONTROLS) return 0;
    if (launcher_controls_click(row, at) == 2) launcher_back(page);
    return 1;
}

/* ENTER on line `row` (the item `it`); returns the page that is shown next */
int launcher_enter(int page, int row, const s1_menu_item *it)
{
    if(page==PAGE_LAUNCH_CONTROLS)return page;          /* (launcher_event and the click take them all) */
    if(it->line==78 || it->line==83) {                  /* BACK; CONTROLS */
        if(it->line==78)launcher_back(&page);else{launcher_controls_open();page=PAGE_LAUNCH_CONTROLS;}
        return page;
    }
    if(page==PAGE_LAUNCH_OPTIONS)return PAGE_LAUNCH_SECTION+row;
    if(section_of(page)>=0) {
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
    int line=it->line;
    if(line==LAUNCH_LINE_IMAGE) {
        /* OPEN DISC IMAGE, picked in the system's window: the game on it is begun as from its own line; one that cannot be
           read or holds none of the three is said in the page's words, and the page stays */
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
            image_note(strstr(why, "none of the three") ? "DISC IMAGE - NONE OF THE THREE GAMES" : "DISC IMAGE - NOT READABLE");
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
    if (*page == PAGE_GAME) return 0;
    *page = section_of(*page) >= 0 ? PAGE_LAUNCH_OPTIONS : *page == PAGE_LAUNCH_CONTROLS ? PAGE_LAUNCH_SECTION + SECTION_INPUT : PAGE_GAME;
    return 1;
}
