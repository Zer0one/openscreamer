/*
 * s2_menu_host.c - what stands under Screamer 2's own menu.  The game's routines (s2_menu.h)
 * ask here for pictures, texts, rooms, keys and time.
 */

#include <ctype.h>
#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/state.h"
#include "engine/flow.h"
#include "engine/key_state.h"
#include "engine/keys.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer2/s2_link.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_menu_host.h"
#include "screamer2/s2_sim.h"
#include "common/instruments.h"
#include "screamerrally/sr_draw_world.h"

static int g_s2m_band;                               /* (Screamer 2's menu in a taller picture: s2_menu3d) */
static int g_s2m_shown;                              /* (... and its picture is on the screen) */

/*
 * SCREAMER 2'S OWN MENU: THE SCREEN ITS ROUTINES DRAW ON.  The menu's routines are the game's
 * (s2_routines.h, from 0x38540); the engine calls they make are answered in s2_menu.h, the
 * drawing ones by these.  The game draws into a picture of palette numbers and shows it through
 * the hardware palette, which the fades change (0x512f1 -> 0x51664); the port draws into its
 * own picture of palette numbers too (fb), and shows that through the palette last set.
 * The game's palette (0x1338cc, 64 levels) is the one everything is drawn with (g_pal).
 */
static uint32_t g_s2m_hw[256];                 /* the palette as last set (0x51664): what is shown */
static uint8_t  g_s2m_base[768];               /* the game's palette as g_pal has it now */
static int g_s2m_closed;
static os_key_state g_s2m_keys;
static uint8_t g_s2m_key[128];                 /* the keys down, by the PC's scancode (0x4cc25's table) */
static uint32_t g_s2m_ticks;
static float g_s2m_hundredths;                 /* (0x4ce0a: the clock the blinking goes by) */

static uint32_t s2_menu_rgb(const uint8_t *six) { return 0xFF000000u | (uint32_t)((six[0] << 2 | six[0] >> 4) & 255) << 16 | (uint32_t)((six[1] << 2 | six[1] >> 4) & 255) << 8 | (uint32_t)((six[2] << 2 | six[2] >> 4) & 255); }

void s2_menu_base(const uint8_t *six)              /* the game's palette, 0x1338cc (768 of 0..63) */
{
    if (!memcmp(six, g_s2m_base, 768)) return;
    memcpy(g_s2m_base, six, 768);
    for (int i = 0; i < 256; i++) g_pal[i] = s2_menu_rgb(six + 3 * i);
    g_s2_dark_ok = 0;                          /* (the darkening table is the palette's) */
}
void s2_menu_palette(const uint8_t *six)           /* 0x51664: the palette shown */
{
    g_show_to_k = 0;
    for (int i = 0; i < 256; i++) g_s2m_hw[i] = s2_menu_rgb(six + 3 * i);
}
void s2_menu_fonts(void)                           /* 0x50dd3 / 0x50a9c: the menu's font and sprites */
{
    g_fnt_file = s2_screen_hi() ? "build/dec/GRAF1/MENUH.FNT" : "build/dec/GRAF1/MENUL.FNT";
    g_spr_file = s2_screen_hi() ? "build/dec/GRAF1/MENUH.SPR" : "build/dec/GRAF1/MENUL.SPR";
    hud_load();
}
void s2_menu_picture(int x, int y, int w, int h, const uint8_t *px)    /* 0x51b02 */
{
    const int sw = s2_screen_hi() ? ART_W : 320, sh = s2_screen_hi() ? ART_H : 200;
    for (int r = 0; r < h; r++) {
        const int yy = y + r;
        if (yy < 0 || yy >= sh || (yy % g_yd)) continue;          /* (a wide picture: the even rows) */
        for (int c = 0; c < w; c++) {
            const int xx = x + c;
            if (xx < 0 || xx >= sw) continue;
            fb[yy / g_yd * FB_W + xx] = px[r * w + c];
        }
    }
}
void s2_menu_picture565(int x, int y, int w, int h, const uint8_t *px, const uint8_t *palette)
{
    const int sw = s2_screen_hi() ? ART_W : 320, sh = s2_screen_hi() ? ART_H : 200;
    if (g_rally_glide_hud) {                         /* (S2_3DFX: its rows brought to 480 as a sprite's) */
        const int top = glide_hud_y(y), high = glide_hud_y(h);
        for (int r = 0; r < high; ++r) {
            const int yy = top + r;
            if (yy < 0 || yy >= FB_H) continue;
            const uint8_t *from = px + glide_sprite_row(r, h, high) * w;
            for (int c = 0; c < w; ++c)
                if (x + c >= 0 && x + c < sw) fb[yy * FB_W + x + c] = os_pixel565(os_read16(palette + from[c] * 2));
        }
        return;
    }
    for (int r = 0; r < h; ++r) {
        int yy = y + r;
        if (yy < 0 || yy >= sh || yy % g_yd) continue;
        for (int c = 0; c < w; ++c) {
            int xx = x + c;
            if (xx >= 0 && xx < sw) fb[yy / g_yd * FB_W + xx] = os_pixel565(os_read16(palette + px[r * w + c] * 2));
        }
    }
}
void s2_menu_high_fade(float f, int r, int g, int b)
{
    g_show_to = 0xff000000u | (unsigned)(r & 255) << 16 | (unsigned)(g & 255) << 8 | (unsigned)(b & 255);
    g_show_to_k = f < 0 ? 0 : f > 1 ? 1 : f;
}
/* the menu's two clip boxes (0x50d6c sprites, 0x50fb9 text; the game keeps them in its screen's
   record and the drawers copy them in): x0 <= x < x1, y0 <= y < y1, in the 320 x 200 screen */
static int g_s2m_clip[2][4] = { { 0, 0, 320, 200 }, { 0, 0, 320, 200 } };
static void s2_menu_clip_start(void)               /* (the whole screen, as the menu starts) */
{
    for (int k = 0; k < 2; k++) { g_s2m_clip[k][0] = g_s2m_clip[k][1] = 0; g_s2m_clip[k][2] = s2_screen_hi() ? ART_W : 320; g_s2m_clip[k][3] = s2_screen_hi() ? ART_H : 200; }
}
void s2_menu_clip(int text, int x0, int y0, int x1, int y1)
{
    int *c = g_s2m_clip[text != 0];
    c[0] = x0; c[1] = y0; c[2] = x1; c[3] = y1;
}
static void s2_menu_clip_on(int text)
{
    const int *c = g_s2m_clip[text != 0];
    if (s2_screen_hi()) { g_clip[0] = c[0]; g_clip[1] = c[2]; g_clip[2] = c[1] / g_yd + g_oy; g_clip[3] = c[3] / g_yd + g_oy; }
    else { g_clip[0] = c[0] * g_s; g_clip[1] = c[2] * g_s; g_clip[2] = c[1] * SY + g_oy; g_clip[3] = c[3] * SY + g_oy; }
    if (g_rally_glide_hud) { g_clip[2] = glide_hud_y(c[1]); g_clip[3] = glide_hud_y(c[3]); }
    if (g_clip[0] < 0) g_clip[0] = 0;
    if (g_clip[1] > FB_W) g_clip[1] = FB_W;
    if (g_clip[2] < 0) g_clip[2] = 0;
    if (g_clip[3] > FB_H) g_clip[3] = FB_H;
}
/* 0x504f2 in the menu (its rooms, the attract race's return): the see-through table from the
   palette now set -- routine 208's texels 32..47, the rooms' shadows, darken to black */
void s2_menu_blend(const int smoke[3], const int dust[3])
{
    s2_blend_make(smoke, dust); g_have_smg = 1;
    if (getenv("OS_S2MLOG")) printf("menu: see-through table made (asmoke %d %d %d): colour 20 in the shadow's rows 32..47 -> %d .. %d\n", smoke[0], smoke[1], smoke[2], g_smg[32 * 256 + 20], g_smg[47 * 256 + 20]);
}
static void s2_menu_clip_off(void) { g_clip[0] = 0; g_clip[1] = FB_W; g_clip[2] = 0; g_clip[3] = FB_H; }
int s2_menu_text(int x, int y, const char *str, int font, int colour, int space)
{
    s2_menu_clip_on(1); g_hud_native = s2_screen_hi();
    const int w = s2_text(x, y, str, font, colour, space);
    g_hud_native = 0; s2_menu_clip_off();
    return w;
}
int s2_menu_text_wide(const char *str, int font, int space) { g_hud_native = s2_screen_hi(); const int w = s2_text_wide(str, font, space); g_hud_native = 0; return w; }
void s2_menu_sprite(int x, int y, int n) { s2_menu_clip_on(0); if (s2_screen_hi()) hud_sprite_px(x, y, n); else hud_sprite_draw(x, y, n); s2_menu_clip_off(); }
void s2_menu_dark(int x, int y, int w, int h)      /* 0x51698, on the colours' numbers */
{
    s2_dark_make();
    x &= ~3; w &= ~3;
    const int sw = s2_screen_hi() ? ART_W : 320;
    int sh = s2_screen_hi() ? ART_H : 200, high = y + h;
    float keep = 0.6f;                               /* (in 65K 9 fifteenths, by the race's routine: START65L 0xd2e31) */
    if (g_rally_glide_hud) {                         /* (S2_3DFX 0xc25ed, as in its race: s2_dark_box) */
        y = glide_hud_y(y); high = glide_hud_y(high); sh = FB_H;
        keep = 159.0f / 255.0f;
    }
    for (int yy = y; yy < high && yy < sh; yy++)
        for (int xx = x; xx < x + w && xx < sw; xx++) {
            if (yy < 0 || xx < 0 || (yy % g_yd)) continue;
            const int i = yy / g_yd * FB_W + xx;
            fb[i] = os_pixel_darken(fb[i], keep, g_s2_dark[0]);
        }
}
/* a row of the game's screen (320 x 200, or STARTH's 640 x 400), in the port's picture */
static int s2_menu_row(int y)
{
    y = g_rally_glide_hud ? glide_hud_y(y) : s2_screen_hi() ? y / g_yd : y * SY;
    return y < 0 ? 0 : y > FB_H ? FB_H : y;
}
void s2_menu_clear(uint8_t idx, int row, int rows)
{
    const int y = s2_menu_row(row), end = s2_menu_row(row + rows);
    os_pixels_fill(fb + y * FB_W, idx, (size_t)FB_W * (size_t)(end - y));
}
struct s2_menu_mesh g_s2m_mesh[S2_MENU_MESHES];
int g_s2m_nmesh;
/* the material libraries, by "CONTAINER/NAME" (a car's container has one for every car:
   AUTO1.MLB .. AUTO5.MLB); an object's is the one that was current when it was loaded */
struct s2_menu_mlb g_s2m_mlb[48];
int g_s2m_nmlb;
static char g_s2m_env[32];          /* "CONTAINER/NAME" of the reflections' map (0xae4e8), "" none */
/* library `i` of the list read: "CONTAINER/NAME", after the materials there are; the number its
   first material gets, or -1 */
static int s2_menu_library(int i, const char *lib)
{
    char file[160];
    const int base = g_nmat;
    memset(&g_s2m_mlb[i], 0, sizeof g_s2m_mlb[i]);
    snprintf(g_s2m_mlb[i].lib, sizeof g_s2m_mlb[i].lib, "%s", lib);
    snprintf(file, sizeof file, "build/dec/%s.MLB", lib);
    g_s2m_mlb[i].base = mlb_read(file, base, &g_s2m_mlb[i].storage) ? base : -1;
    return g_s2m_mlb[i].base;
}
/* the libraries from the i-th on let go, with the objects' meshes, which stand on them */
static void s2_menu_libraries_keep(int i)
{
    for (int k = 0; k < g_s2m_nmesh; k++) { if (g_s2m_mesh[k].ok) mesh_drop(&g_s2m_mesh[k].m); }
    memset(g_s2m_mesh, 0, sizeof g_s2m_mesh);
    g_s2m_nmesh = 0;
    if (i >= g_s2m_nmlb) return;
    if (i == 0) mlb_none();
    else for (int k = i; k < g_s2m_nmlb; k++) if (g_s2m_mlb[k].base >= 0) { mlb_keep(g_s2m_mlb[k].base); break; }
    for (int k = i; k < g_s2m_nmlb; k++) {
        if (g_mlb == g_s2m_mlb[k].storage) g_mlb = NULL;
        free(g_s2m_mlb[k].storage);
        memset(&g_s2m_mlb[k], 0, sizeof g_s2m_mlb[k]);
    }
    g_s2m_nmlb = i;
}
void s2_menu_materials(const char *cont, const char *name, int flags)   /* 0x4feb4 */
{
    char lib[32];
    snprintf(lib, sizeof lib, "%s/%s", cont, name);
    if (flags & 4) snprintf(g_s2m_env, sizeof g_s2m_env, "%s", lib);
    for (int i = 0; i < g_s2m_nmlb; i++)
        if (!strcmp(g_s2m_mlb[i].lib, lib)) { if (flags & 4) g_env_mat = g_s2m_mlb[i].base; return; }
    if (g_s2m_nmlb >= 48) return;
    const int base = s2_menu_library(g_s2m_nmlb++, lib);
    if (flags & 4) g_env_mat = base;
}
void s2_menu_materials_go(const char *cont, const char *name)
{
    char lib[32];
    snprintf(lib, sizeof lib, "%s/%s", cont, name);
    if (!strcmp(lib, g_s2m_env)) { g_s2m_env[0] = 0; g_env_mat = -1; }
}
void s2_menu_materials_all_go(void) { g_s2m_env[0] = 0; g_env_mat = -1; }
const mesh *s2_menu_mesh(const char *cont, const char *name, const char *lib)
{
    char key[64], file[160];
    snprintf(key, sizeof key, "%s/%s@%s", cont, name, lib);
    int k=g_s2m_nmesh;
    for (int i=0;i<g_s2m_nmesh;i++) {
        if (!strcmp(g_s2m_mesh[i].key,key)) return g_s2m_mesh[i].ok ? &g_s2m_mesh[i].m : NULL;
        if (!g_s2m_mesh[i].key[0] && k==g_s2m_nmesh) k=i;
    }
    if (k==S2_MENU_MESHES) return NULL;
    if (k==g_s2m_nmesh) g_s2m_nmesh++;
    snprintf(g_s2m_mesh[k].key, sizeof g_s2m_mesh[k].key, "%s", key);
    snprintf(file, sizeof file, "build/dec/%s/%s.3DX", cont, name);
    for (char *c = file + 10; *c; c++) *c = (char)toupper((unsigned char)*c);
    int rally_car=os_game()==OS_GAME_RALLY && !strncmp(cont,"CARS",4) && !strncmp(name,"AUTO",4);
    g_s2m_mesh[k].ok = (rally_car ? mesh_load_rally_vehicle(&g_s2m_mesh[k].m,file)
                                  /* (with its versions for a distance, as the engine draws it: s2_menu_draw) */
                                  : os_game() == 2 && s2_draws_as_dos() ? mesh_load_versioned(&g_s2m_mesh[k].m,file)
                                  : os_game() == 2 ? mesh_load_ordered(&g_s2m_mesh[k].m,file)
                                  : mesh_load(&g_s2m_mesh[k].m,file)) == 0;
    if (!g_s2m_mesh[k].ok) { fprintf(stderr, "menu: no %s\n", file); return NULL; }
    for (int i = 0; i < g_s2m_nmlb; i++) if (!strcmp(g_s2m_mlb[i].lib, lib) && g_s2m_mlb[i].base >= 0) { mesh_rebase(&g_s2m_mesh[k].m, g_s2m_mlb[i].base); break; }
    return &g_s2m_mesh[k].m;
}
/* the engine's turn of three angles (2048ths), 0x759b8: rows of the matrix */
static void s2_menu_turn(const int a[3], float m[3][3])
{
    const float k = 3.14159265f / 1024.0f;
    const float s0 = sinf(a[0] * k), c0 = cosf(a[0] * k), s1 = sinf(a[1] * k), c1 = cosf(a[1] * k), s2 = sinf(a[2] * k), c2 = cosf(a[2] * k);
    m[0][0] = c2 * c1 - s2 * s1 * s0; m[0][1] = s2 * c0; m[0][2] = s1 * c2 + s2 * c1 * s0;
    m[1][0] = -(c2 * s1 * s0 + s2 * c1); m[1][1] = c2 * c0; m[1][2] = c2 * c1 * s0 - s1 * s2;
    m[2][0] = -c0 * s1; m[2][1] = -s0; m[2][2] = c1 * c0;
}
/* A ROOM (0x4fca9 "map1" of the container: the options room, the car's garage ...): a scene
   built like a track's (MAPn.MMP / .UNR / .MLB, its backdrop MAPn.BCK), loaded as the race
   loads its track; its library is the materials' first (base 0), the objects' come after it */
scene g_s2m_scene;
sky   g_s2m_sky;
int   g_s2m_have_scene, g_s2m_have_sky;
static char g_s2m_room[32];         /* "CONTAINER/NAME" of the room loaded last, "" none: the materials' first library is its */
/* the room's files: its library first of the materials, its scene, its backdrop */
static void s2_menu_room_load(const char *cont, const char *name)
{
    char dir[64], file[160];
    const int n = atoi(name + 3) > 0 ? atoi(name + 3) : 1;
    snprintf(dir, sizeof dir, "build/dec/%s", cont);
    s2_menu_libraries_keep(0);                               /* (the objects' meshes again, on their libraries) */
    mlb_none();
    memset(g_s2m_room, 0, sizeof g_s2m_room);
    snprintf(g_s2m_room, sizeof g_s2m_room, "%s/%s", cont, name);
    snprintf(file, sizeof file, "%s/MAP%d", cont, n);
    if (s2_menu_library(0, file) < 0) g_s2m_mlb[0].base = 0;     /* (the room's is the first, there or not) */
    g_s2m_nmlb = 1;
    draw_scene_forget();
    scene_release(&g_s2m_scene);                             /* (the room before this one) */
    g_s2m_have_scene = scene_load(&g_s2m_scene, dir, n) > 0;
    snprintf(file, sizeof file, "%s/MAP%d.BCK", dir, n);
    if (g_s2m_have_sky) { free(g_s2m_sky.pix); g_s2m_sky.pix = NULL; }
    g_s2m_have_sky = sky_load(&g_s2m_sky, file) == 0;
}
void s2_menu_scene_load(const char *cont, const char *name)
{
    s2_menu_room_load(cont, name);
    if (g_s2m_env[0]) {                                      /* (the reflections' map stays what it was: again after the room's) */
        char c2[32], *slash;
        snprintf(c2, sizeof c2, "%s", g_s2m_env);
        if ((slash = strchr(c2, '/')) != NULL) { *slash = 0; s2_menu_materials(c2, slash + 1, 4); }
    }
    if (getenv("OS_S2MLOG")) {                               /* (a test: which of the engine's routines the room's materials are) */
        int count[256] = { 0 };
        for (int i = 0; i < g_nmat; i++) count[g_mat[i].type & 255]++;
        printf("menu: room's materials %d:", g_nmat);
        for (int t = 0; t < 256; t++) if (count[t]) printf(" routine %d x%d", t, count[t]);
        printf("\n");
    }
    if (getenv("OS_S2MLOG")) printf("menu: room %s/%s: %d objects, backdrop %s\n", cont, name, g_s2m_have_scene ? g_s2m_scene.count : 0, g_s2m_have_sky ? "yes" : "no");
}
/* the rooms' animated textures and moving pieces (the arcade machine's screen, the time attack's
   clock, the door of the last room), by the pages' own clock, as a race's by its own */
void s2_menu_anim_clock(int clock16) { g_anim_clock = clock16; mesh_animate_all(clock16); }
void s2_menu_scene_free(void) { g_s2m_have_scene = 0; }

/*
 * THE MENU'S STATE (engine/state.h).
 *
 * What it has read of the game's files -- the room, the material libraries in the order they
 * came -- is in a state by name: s2_menu_things_state_list, ahead of the materials' own list.
 * Read where other things are in hand, the libraries the two have in common stay and the rest
 * are read again in that order, so that every material has its number again; the objects'
 * meshes are found again as they are drawn.
 *
 * The rest is the screen under the routines: the palette shown and the game's, the keys held,
 * the clocks, the clip boxes, the reflections' map by its name.
 */
typedef struct { char room[32]; int32_t count, have_scene; struct { char lib[32]; int32_t base; } mlb[48]; } s2_menu_things;
static void s2_menu_things_now(s2_menu_things *t)
{
    memset(t, 0, sizeof *t);
    strncpy(t->room, g_s2m_room, sizeof t->room - 1);
    t->count = g_s2m_nmlb; t->have_scene = g_s2m_have_scene;
    for (int i = 0; i < g_s2m_nmlb && i < 48; i++) { strncpy(t->mlb[i].lib, g_s2m_mlb[i].lib, sizeof t->mlb[i].lib - 1); t->mlb[i].base = g_s2m_mlb[i].base; }
}
void s2_menu_things_state_list(os_state *io)
{
    s2_menu_things now, is;
    s2_menu_things_now(&now);
    is = now;
    os_state_var(io, is);
    if (!os_state_reading(io) || os_game() != OS_GAME_SCREAMER2) return;
    if (is.count < 0 || is.count > 48) return;
    is.room[sizeof is.room - 1] = 0;
    const int have_scene = is.have_scene;
    is.have_scene = now.have_scene;
    if (memcmp(&is, &now, sizeof is)) {
        char both[32], *slash;
        int same = strcmp(is.room, now.room) ? -1 : 0;       /* how many libraries the two begin with alike (-1: another room) */
        while (same >= 0 && same < is.count && same < now.count && !memcmp(&is.mlb[same], &now.mlb[same], sizeof is.mlb[0])) same++;
        snprintf(both, sizeof both, "%s", is.room);
        if (same > 0 || (same == 0 && !is.room[0])) s2_menu_libraries_keep(same);
        else if ((slash = strchr(both, '/')) != NULL) { *slash = 0; s2_menu_room_load(both, slash + 1); }
        else { s2_menu_libraries_keep(0); memset(g_s2m_room, 0, sizeof g_s2m_room); }
        for (int i = g_s2m_nmlb; i < is.count; i++) {
            is.mlb[i].lib[sizeof is.mlb[i].lib - 1] = 0;
            s2_menu_library(i, is.mlb[i].lib);
            g_s2m_nmlb = i + 1;
        }
    }
    g_s2m_have_scene = have_scene;
}
void s2_menu_host_state_list(os_state *io)
{
    os_state_var(io, g_s2m_hw); os_state_var(io, g_s2m_base);
    os_state_var(io, g_s2m_keys); os_state_var(io, g_s2m_key);
    os_state_var(io, g_s2m_ticks); os_state_var(io, g_s2m_hundredths);
    os_state_var(io, g_s2m_clip); os_state_var(io, g_s2m_env);
    os_state_var(io, g_s2m_frames);
    if (os_state_reading(io)) mesh_animate_all(g_anim_clock);    /* (the room's moving pieces stay as the last picture of it left them) */
    os_state_var(io, g_have_smg); os_state_var(io, g_smg_rows); os_state_var(io, g_smg);       /* (0x504f2: made from the palette a room had) */
    os_state_var(io, g_high565_to); os_state_var(io, g_high565_amount);
}

/*
 * IN SOFTWARE the menu's pages go through the race's own way (NOTES2 S2-13): the engine's list
 * alone (STARTL 0x753a0) or the room's backdrop and pieces with it (0x753e8, the routine the race
 * calls at 0x2b7d6), sorted together far to near, in whole numbers, without a depth test.
 */
#define S2_MENU_FAR 0xab20                       /* (0x7f504, as each page's beginning sets it) */
static void s2_menu_draw_as_dos(const camera *cam, const scene_object *actors, int n, int room)
{
    const scene *const scene_was = g_scene;
    const int projection = g_rally_race_projection, centre = g_rally_projection_centre, rows = g_rally_backdrop_rows, track_far = g_rally_track_far;
    const int height = g_rally_projection_rows;
    const float far_z = g_far_z;
    g_rally_race_projection = os_renderer() ? RALLY_PROJECT_GLIDE : RALLY_PROJECT_SOFTWARE;
    /* (3Dfx: 400 rows for the engine, 480 on the screen, as in the race: s2_render_view) */
    const int seen = os_renderer() ? g_vh * 200 * g_s / FB_H : g_vh;
    g_rally_projection_centre = os_renderer() ? (int)(g_cy * 200.0f * (float)g_s / (float)FB_H) : (int)g_cy;
    g_rally_projection_rows = FB_H;
    g_rally_backdrop_rows = seen < 200 * g_s ? seen : 400;
    g_rally_track_far = S2_MENU_FAR; g_far_z = (float)S2_MENU_FAR;
    g_lanes = 4;
    if (room && g_s2m_have_sky) sky_paint(cam->yaw, cam->pitch, cam->roll, &g_s2m_sky, g_focal_x, g_focal_y);
    view_setup(cam);
    g_scene = room && g_s2m_have_scene ? &g_s2m_scene : NULL;
    g_tri_listing = 1;
    g_rally_paint_world = 1; g_vehicle_reach = 3;    /* (0x38540: the versions' distances three times a race's) */
    sr_draw_world(cam, actors, n);
    raster_flush();
    g_rally_paint_world = 0; g_vehicle_reach = 1;
    g_tri_listing = 0;
    if (room && os_renderer())                           /* (the last column stays black with a room, as in the race) */
        for (int y = 0; y < g_vh; y++) fb[y * FB_W + FB_W - 1] = os_pixel565(0);
    g_scene = scene_was;
    g_rally_race_projection = projection; g_rally_projection_centre = centre; g_rally_backdrop_rows = rows; g_rally_track_far = track_far; g_rally_projection_rows = height;
    g_far_z = far_z;
}

static int g_s2m_view_h; static float g_s2m_view_cy;   /* (a two-player half's rows and eye line: s2_menu_draw_view) */
void s2_menu_draw(s2_menu_item *it, int n, const s2_menu_cam *cm, int room)
{
    static scene_object obj[S2_MENU_MESHES];
    static float mat[S2_MENU_MESHES][9];
    const int as_dos = os_game() == OS_GAME_SCREAMER2 && s2_draws_as_dos();
    camera cam;
    memset(&cam, 0, sizeof cam);
    /* the camera as the race's (s2_camera_show): the engine's (x, y up, z) is the port's (x, z, y) */
    const float k = 3.14159265f / 1024.0f, h = (float)cm->a[1] * k;
    cam.x = (float)cm->x; cam.y = (float)cm->z; cam.z = (float)cm->y;
    cam.yaw = atan2f(-cosf(h), sinf(h));
    cam.pitch = half_turn((float)cm->a[0] * k);
    cam.roll = -half_turn((float)cm->a[2] * k);
    if (getenv("OS_S2MCAM")) { float d[3] = { 0 }; sscanf(getenv("OS_S2MCAM"), "%f,%f,%f", &d[0], &d[1], &d[2]); cam.yaw += d[0]; cam.pitch += d[1]; cam.roll += d[2]; }  /* a test */
    /* the engine's matrix by its ROWS: with a heading alone an object's x goes to (cos h, sin h)
       and its z to (-sin h, cos h) of the port's world, as the race turns its cars (o->yaw = the
       heading); by its columns everything turned the other way and showed mirrored.
       OS_S2MTRANS=1: the columns, a test */
    const int tr = getenv("OS_S2MTRANS") == NULL;
    int m = 0;
    for (int i = 0; i < n && m < S2_MENU_MESHES; i++) {
        const mesh *me = s2_menu_mesh(it[i].cont, it[i].name, it[i].lib);
        if (!me) continue;
        float r[3][3];
        s2_menu_turn(it[i].a, r);
        scene_object *o = &obj[m];
        memset(o, 0, sizeof *o);
        o->m = me; o->phase = it[i].frame; o->radius = me->bound_r + 100.0f;
        o->x = (float)it[i].x; o->y = (float)it[i].z; o->z = (float)it[i].y;
        if (os_game() == OS_GAME_RALLY && it[i].lift && cm->y > it[i].y + it[i].lift)
            o->zbias = (float)(cm->y - it[i].y) / (float)(cm->y - it[i].y - it[i].lift);
        /* the world directions of the object's own x, y (up), z, each swapped as the places are */
        for (int ax = 0; ax < 3; ax++) {
            const float e[3] = { tr ? r[ax][0] : r[0][ax], tr ? r[ax][1] : r[1][ax], tr ? r[ax][2] : r[2][ax] };
            mat[m][ax * 3 + 0] = e[0]; mat[m][ax * 3 + 1] = e[2]; mat[m][ax * 3 + 2] = e[1];
        }
        o->mat = mat[m];
        if((os_game()==OS_GAME_RALLY || as_dos) && me->face_rows)o->rally_menu_angles=it[i].a;
        if (as_dos) { o->rally_reflection = &it[i].slide; o->block_record = it[i].block; o->nblock_record = it[i].nblock; }
        m++;
    }
    /* drawn over the picture as it is: the depth cleared, the colours kept */
    const float keep_cy = g_cy; const int keep_vh = g_vh;
    g_vh = g_rally_race_projection == RALLY_PROJECT_GLIDE || os_game() == 2 ? FB_H : 200 * SY;
    g_cy = 0.5f * (float)g_vh;
    if (g_s2m_view_h) { g_vh = g_s2m_view_h; g_cy = g_s2m_view_cy; }
    if (as_dos) {
        s2_menu_draw_as_dos(&cam, obj, m, room);
        g_cy = keep_cy; g_vh = keep_vh;
        return;
    }
    for (int i = 0; i < FB_W * FB_H; i++) { zb[i] = 0.0f; idb[i] = -1; }
    g_lanes = 4; g_tie_rule = 1;
    /* with the room (0x753e8): its backdrop, then it, then the objects */
    const scene *keep_scene = g_scene;
    if (room && g_s2m_have_sky) {
        sky_paint(cam.yaw, cam.pitch, cam.roll, &g_s2m_sky, g_focal_x, g_focal_y);
    }
    view_setup(&cam);
    g_tri_listing = 1;
    g_rally_menu_depth = os_game()==OS_GAME_RALLY;
    if (room && g_s2m_have_scene) {
        g_scene = &g_s2m_scene;
        for (int pass = 0; pass < 2; pass++)
            for (int o = 0; o < g_s2m_scene.count; o++) {
                const scene_object *so = &g_s2m_scene.obj[o];
                g_ground_now = (so->layer == 0);
                if (so->m) draw_object(so, o, pass, &cam);
                g_ground_now = 0;
            }
    }
    g_s2m_objects = os_game() == 2;                  /* (their faces in the authored order: the maps' houses over the ground) */
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < m; i++) draw_object(&obj[i], (room && g_s2m_have_scene ? g_s2m_scene.count : 0) + i, pass, &cam);
    g_scene = keep_scene;
    raster_flush();
    g_tri_listing = 0;
    g_s2m_objects = 0;
    if (room && g_rally_race_projection == RALLY_PROJECT_GLIDE)
        for (int y = 0; y < FB_H; y++) fb[y * FB_W + FB_W - 1] = os_pixel565(0);
    g_rally_menu_depth = 0;
    g_cy = keep_cy; g_vh = keep_vh;
}

/* the objects in a view of its own (0x4f6c4: so many rows, the eye's line in them) from a row of
   the screen on: the two-player pages, a half each.  The renderer's picture starts at its first
   row: a half is drawn there and put in its place. */
void s2_menu_draw_view(s2_menu_item *it, int n, const s2_menu_cam *cm, int room, int row, int rows, int eye)
{
    const int full = s2_screen_hi() ? ART_H : 200;
    if (rows <= 0 || rows >= full) { s2_menu_draw(it, n, cm, room); return; }
    static os_pixel kept[FB_MAXW * FB_MAXH];
    const int y = s2_menu_row(row), high = s2_menu_row(row + rows) - y;
    const size_t half = (size_t)(high * FB_W) * sizeof *fb;
    memcpy(kept, fb, FB_BYTES);
    memmove(fb, fb + y * FB_W, half);
    g_s2m_view_h = high; g_s2m_view_cy = (float)eye * (float)FB_H / (float)full;
    s2_menu_draw(it, n, cm, room);
    g_s2m_view_h = 0;
    memcpy(kept + y * FB_W, fb, half);
    memcpy(fb, kept, FB_BYTES);
}

/* 0x7f5a2: the picture shown -- through the palette last set -- and the keys and the clock read.
   In two halves, for the menu by steps (s2_menu.h): the first makes the picture ready and says
   whether there is one to show (1; 0 with no screen), the host shows it, and the second reads
   the keys that came meanwhile and says whether the menu goes on (0: the window was closed) */
int g_s2m_frames;                                    /* the menu's pictures shown (tests: OS_S2MPAD) */
static os_pixel g_s2m_all[FB_MAXW * (FB_MAXH + TALL_ROWS)];   /* the picture with its black rows, as it is shown */
static os_key_state g_s2m_late;                      /* the keys that came while a network game waited: the next picture's */
int s2_menu_show_first(void)
{
    os_pixel *const all = g_s2m_all;
    g_s2m_frames++;
    if (getenv("OS_SNDWAV")) snd_render(1.0f / 30.0f);  /* (a test: the menu's sound into the file, a frame's worth a frame) */
    fps_draw();                                         /* (the frames a second, F5: the game draws its whole screen again each frame) */
    /* (a taller picture: the menu's 200 rows in the middle, black rows above and below them) --
       shown through the hardware palette as last set (g_s2m_hw), which the fades change */
    g_show_src = g_s2m_hw;
    {
        const uint32_t *const was = g_show_src;
        uint8_t black = 0; long least = INT32_MAX;
        for (int i = 0; i < 256; i++) {
            const long d = (long)(was[i] >> 16 & 255) * (was[i] >> 16 & 255) + (long)(was[i] >> 8 & 255) * (was[i] >> 8 & 255) + (long)(was[i] & 255) * (was[i] & 255);
            if (d < least) { least = d; black = (uint8_t)i; }
        }
        os_pixels_fill(all, black, (size_t)(g_s2m_band * FB_W));
        memcpy(all + g_s2m_band * FB_W, fb, FB_BYTES);
        os_pixels_fill(all + g_s2m_band * FB_W + FB_W * FB_H, black, (size_t)(g_s2m_band * FB_W));
    }
    if (g_s2m_shown) {
        show_pixels(all, FB_H + 2 * g_s2m_band);
        g_show_src = g_s2m_hw;
    }
    return g_s2m_shown;
}
/* the window's events: the keys, and that it was closed (`late`: a network game waits, s2_menu_again_second) */
static void menu_key(unsigned key, int down, int late)
{
    os_keys_event(&g_s2m_keys, key, down);
    if (late) os_keys_event(&g_s2m_late, key, down);
}
static void menu_events(int late)
{
    static const struct { int place; uint8_t pc; } map[] = {
        { OS_KEY_ESCAPE, 0x01 }, { OS_KEY_RETURN, 0x1c }, { OS_KEY_KP_ENTER, 0x1c }, { OS_KEY_SPACE, 0x39 },
        { OS_KEY_BACKSPACE, 0x0e }, { OS_KEY_TAB, 0x0f }, { OS_KEY_UP, 0x48 }, { OS_KEY_DOWN, 0x50 },
        { OS_KEY_LEFT, 0x4b }, { OS_KEY_RIGHT, 0x4d }, { OS_KEY_LSHIFT, 0x2a }, { OS_KEY_RSHIFT, 0x36 },
        { OS_KEY_LCTRL, 0x1d }, { OS_KEY_RCTRL, 0x1d }, { OS_KEY_LALT, 0x38 },
        { OS_KEY_F1, 0x3b }, { OS_KEY_F2, 0x3c }, { OS_KEY_F3, 0x3d }, { OS_KEY_F4, 0x3e }, { OS_KEY_F5, 0x3f },
        { OS_KEY_F6, 0x40 }, { OS_KEY_F7, 0x41 }, { OS_KEY_F8, 0x42 }, { OS_KEY_F9, 0x43 }, { OS_KEY_F10, 0x44 },
        { OS_KEY_F11, 0x57 }, { OS_KEY_F12, 0x58 },
    };
    static const char rows[3][11] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
    static const uint8_t row_at[3] = { 0x10, 0x1e, 0x2c };
    os_event ev;
    while (host_poll(&ev)) {
        if (ev.type == OS_EVENT_FOCUS_LOST)
            memset(&g_s2m_keys, 0, sizeof g_s2m_keys);
        if (ev.type == OS_EVENT_QUIT) { g_s2m_closed = 1; g_window_closed = 1; }
        /* (the controller's START / BACK come as ENTER and ESC, down and up: controls_poll) */
        if (ev.type != OS_EVENT_KEY_DOWN && ev.type != OS_EVENT_KEY_UP) continue;
        const int down = ev.type == OS_EVENT_KEY_DOWN;
        const int at = ev.place;
        if (down && at == OS_KEY_F12) { write_ppm("menu_shot.ppm"); printf("saved menu_shot.ppm\n"); }
        for (unsigned k = 0; k < sizeof map / sizeof map[0]; k++) if (map[k].place == at) menu_key(map[k].pc, down, late);
        if (at >= 'a' && at <= 'z') {
            const char c = (char)('A' + (at - 'a'));
            for (int r = 0; r < 3; r++) { const char *p = strchr(rows[r], c); if (p) menu_key(row_at[r] + (unsigned)(p - rows[r]), down, late); }
        }
        if (at >= '1' && at <= '9') menu_key(2 + (unsigned)(at - '1'), down, late);
        if (at == '0') menu_key(0x0b, down, late);
    }
}
/* tests: after a race of a network game the menu's pictures are counted from 10000, for their keys and their files */
static int menu_test_first(void) { return s2_link_now()->players ? 10000 : 0; }
int s2_menu_show_second(void)
{
    os_pixel *const all = g_s2m_all;
    if (g_s2m_shown) res_started();          /* (a picture shown: this size starts -- the mark for the next start goes) */
    if (getenv("OS_S2MSHOT")) {                       /* a test: OS_S2MSHOT=<frame>,<file>: that frame written, and the end */
        static int f;
        int at = 0; char name[256] = "menu.ppm";
        sscanf(getenv("OS_S2MSHOT"), "%d,%255s", &at, name);
        if (++f >= at) { write_ppm_of(name, all, FB_H + 2 * g_s2m_band); g_s2m_closed = 1; }
    }
    if (getenv("OS_S2MPICS")) {                       /* a test: OS_S2MPICS=<n>,<name with @>: every nth frame written, the menu goes on */
        static int f;
        if (!f) f = menu_test_first();
        int every = 0; char form[256] = "", name[300];
        const char *n = NULL;
        if (sscanf(getenv("OS_S2MPICS"), "%d,%255s", &every, form) == 2 && every > 0 && ++f % every == 0 && (n = strstr(form, "@"))) {
            snprintf(name, sizeof name, "%.*s%05d%s", (int)(n - form), form, f, n + 1);
            write_ppm_of(name, all, FB_H + 2 * g_s2m_band);
        }
    }
    /* Preserve a tap even when down and up are both waiting at this poll. */
    os_keys_begin(&g_s2m_keys);
    for (unsigned k = 0; k < 128; k++) g_s2m_keys.pressed[k] = g_s2m_late.pressed[k];
    os_keys_begin(&g_s2m_late);
    menu_events(0);
    os_keys_read(&g_s2m_keys, g_s2m_key);
    if (getenv("OS_S2MKEYS")) {                       /* a test: OS_S2MKEYS="frame:key,frame:key..." -- a scancode pressed for a frame */
        static int f;
        if (!f) f = menu_test_first();
        f++;
        const char *p = getenv("OS_S2MKEYS");
        memset(g_s2m_key, 0, sizeof g_s2m_key);
        while (p && *p) { int at = 0, key = 0; if (sscanf(p, "%d:%x", &at, &key) == 2 && at == f && key > 0 && key < 128) g_s2m_key[key] = 1; p = strchr(p, ','); if (p) p++; }
    }
    return !g_s2m_closed;
}
/* THE LAST PICTURE ONCE MORE, while a network game waits for the others (S2M_AGAIN): it is not
   counted as one of the menu's, its clocks stand, and what is pressed is kept for the next real
   one; the waiting itself looks only at ESC. */
int s2_menu_again_first(void) { return g_s2m_shown; }      /* (nothing is put: the host shows the last one) */
int s2_menu_again_second(void)
{
    menu_events(1);
    if (!getenv("OS_S2MKEYS")) os_keys_read(&g_s2m_keys, g_s2m_key);
    else {                                            /* a test: OS_S2MKEYS's entry "-n:1": ESC at the nth picture shown again */
        static int f; f++;
        for (const char *p = getenv("OS_S2MKEYS"); p && *p; p = strchr(p, ','), p = p ? p + 1 : p) {
            int at = 0, key = 0;
            if (sscanf(p, "%d:%x", &at, &key) == 2 && at == -f && key > 0 && key < 128) os_keys_event(&g_s2m_late, (unsigned)key, 1);
        }
    }
    return !g_s2m_closed;
}
int s2_menu_again_escape(void) { return g_s2m_late.pressed[1]; }
const uint8_t *s2_menu_keys(void) { return g_s2m_key; }
/* the frame's time (0x4adf8 reads the 1/100 s clock): seconds since the last asking; with
   OS_S2MSHOT or OS_S2MKEYS a fixed 1/30 (the same pictures every time) */
float s2_menu_elapsed(void)
{
    const uint32_t now = (uint32_t)host_ms();
    float d = g_s2m_ticks ? (float)(now - g_s2m_ticks) / 1000.0f : 0.02f;
    g_s2m_ticks = now;
    if (getenv("OS_S2MSHOT") || getenv("OS_S2MKEYS")) d = getenv("OS_S2MSTEP") ? (float)atof(getenv("OS_S2MSTEP")) : 1.0f / 30.0f;
    if (d > 0.25f) d = 0.25f;
    g_s2m_hundredths += d * 100.0f;
    return d;
}
int s2_menu_hundredths(void) { return (int)g_s2m_hundredths; }

/* the menu's race (s2_menu.h s2_menu_race, which has given the order): the race part, as the
   plain menu starts it, and back to the menu when it is left */
void s2_menu_race_go(int track)
{
    char dir[64], num[16];
    if (track < 1 || track > 7) track = 1;
    snprintf(dir, sizeof dir, "build/dec/MAP%d", track);
    snprintf(num, sizeof num, "%d", track);
    os_go(3, dir, num);
}

/* the game's own menu, from its loop (0x38540) -- the port's first steps with it: OS_S2MENU3D=1 */
int s2_menu3d(void)
{
    g_focal_x = GAME_FOCAL * (float)g_s; g_focal_y = GAME_FOCAL * (float)SY;
    if (!fb) fb = malloc(sizeof *fb * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (!zb) zb = malloc(sizeof(float) * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (!idb) idb = malloc(sizeof(int16_t) * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (!fb || !zb || !idb) return 0;
    static scene empty;                      /* (draw_object looks at the scene's count) */
    g_scene = &empty;
    if (!host_window()) os_fail(NULL);
    if (!host_window_there()) return 0;
    host_title("OpenScreamer");
    /* A TALLER PICTURE (240 rows): the menu is the game's 200 rows (400 in the H set), drawn as
       they are, and shown in the middle of the screen with black rows above and below (s2_menu_show_frame;
       tall_follow changes only those) */
    g_s2m_band = g_tall / 2; FB_H -= g_tall; g_tall = 0; LAY_MID();
    /* S2_3DFX's menu fills 480 rows as its race does: places, sprites, pictures and the rooms are
       stretched from 400, the letters keep their own height */
    if (os_renderer() && FB_W == 640 && FB_H == 400) { FB_H = 480; g_rally_glide_hud = 1; g_focal_y *= 1.2f; }
    g_clip[3] = FB_H;
    g_s2m_shown = host_picture(FB_W, FB_H + 2 * g_s2m_band);
    g_s2m_closed = 0; g_s2m_ticks = 0; g_s2m_nmesh = 0; g_s2m_nmlb = 0;
    if (getenv("OS_CULL")) g_cull = atoi(getenv("OS_CULL"));     /* (a test, as in a race) */
    memset(g_s2m_base, 0xff, sizeof g_s2m_base);
    s2_menu_clip_start();
    os_pixels_fill(fb, 0, (size_t)FB_W * FB_H);
    picture_stands();                        /* (a page shows its last picture again as it fades: the picture is a state's) */
    return s2_menu_run();
}
