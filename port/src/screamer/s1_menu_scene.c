/*
 * s1_menu_scene.c - the three-dimensional room of Screamer's menu, its letters made of cubes.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer/s1_draw_transform.h"
#include "screamer/s1_draw_world.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_scene.h"
#include "screamer/s1_sim_drive.h"
#include "launcher/launcher_controls.h"
#include "launcher/launcher_pages.h"
#include "launcher/launcher_settings.h"
#include "engine/state.h"

s1_ms_cam    g_mc;
s1_ms_letter g_ml[S1_MS_LETTERS];
mesh      g_ms_cube, g_ms_car[7], g_ms_map[6];
int       g_ms_car_ok[7], g_ms_map_ok[6], g_ms_cube_ok;
int       g_ms_part;
int       g_ms_style, g_ms_shown = -1, g_ms_leaving, g_ms_ready;
float     g_ms_wave, g_ms_logo[2], g_ms_turn_car = 1.5707964f, g_ms_turn_map = 1.5707964f;

static void s1_ms_cam_set(float x, float h, float z, float pitch, float head)
{
    memset(&g_mc, 0, sizeof g_mc);
    g_mc.pitch = pitch; g_mc.head0 = g_mc.head1 = g_mc.head = head;
    g_mc.p0[0] = g_mc.p1[0] = g_mc.now[0] = x;
    g_mc.p0[1] = g_mc.p1[1] = g_mc.now[1] = h;
    g_mc.p0[2] = g_mc.p1[2] = g_mc.now[2] = z;
    g_mc.speed = 0.95f; g_mc.pow4 = 1;
}

/* a new target: the start is where the camera is now */
void s1_ms_cam_go(float x, float h, float z, float head)
{
    memcpy(g_mc.p0, g_mc.now, sizeof g_mc.p0);
    g_mc.head0 = g_mc.head;
    g_mc.p1[0] = x; g_mc.p1[1] = h; g_mc.p1[2] = z; g_mc.head1 = head;
    g_mc.f = 1.0f;
}

static float s1_ms_whole(int turn) { return (float)turn * ((float)M_PI / 1024.0f); }

/* 0x29530: the camera eases between two places and two headings, and is cut to whole numbers at each
   picture: 2048 a turn */
void s1_ms_cam_step(float dt)
{
    float f = g_mc.pow4 ? powf(g_mc.f, 4.0f) : g_mc.f;
    int from = s1_heading(g_mc.head0), to = s1_heading(g_mc.head1);
    if (to - from >= 0x400) from += 0x800;
    else if (from - to >= 0x400) to += 0x800;
    g_mc.head = s1_ms_whole((int)((float)to + (float)(from - to) * f));
    for (int i = 0; i < 3; i++) g_mc.now[i] = (float)(int)(g_mc.p1[i] + (g_mc.p0[i] - g_mc.p1[i]) * f);
    if (g_mc.f != 0.0f) {
        g_mc.f -= dt * g_mc.speed;
        if (g_mc.f < 0.0f) {
            memcpy(g_mc.p0, g_mc.p1, sizeof g_mc.p0);
            g_mc.head0 = g_mc.head1; g_mc.f = 0.0f;
        }
    }
}

/* 0x293e8: the pages are left: the camera pulls away and rolls half a turn a second (0x294ab) */
void s1_ms_cam_leave(void)
{
    memcpy(g_mc.p0, g_mc.now, sizeof g_mc.p0);
    g_mc.p1[2] = 20000.0f; g_mc.f = 1.0f; g_mc.speed = 0.6f; g_mc.roll = -4.0f * (float)M_PI;
}

void s1_ms_cam_leave_step(float dt)
{
    g_mc.roll += dt * (float)M_PI;
    s1_ms_cam_step(dt);
}

camera s1_ms_cam_port(void)
{
    const float unit = 1024.0f / (float)M_PI;            /* (cut towards 0, the pitch and the roll) */
    camera c = { g_mc.now[0], g_mc.now[2], g_mc.now[1],
                 -(float)M_PI / 2.0f + g_mc.head, s1_ms_whole((int)(g_mc.pitch * unit)), -s1_ms_whole((int)(g_mc.roll * unit)) };
    return c;
}

/* a thing of the room, for s1_draw_things */
scene_object s1_ms_thing(const mesh *m, const float at[3], float pitch, float head, int phase, const car_pose *pose)
{
    scene_object o;
    memset(&o, 0, sizeof o);
    o.m = m; o.x = at[0]; o.z = at[1]; o.y = at[2];
    o.yaw = head; o.pitch = -pitch;                    /* the port's tilt is nose-up positive */
    o.phase = phase; o.pose = pose;
    return o;
}

void s1_ms_begin(const uint8_t *bg)
{
    pic_put(bg, 1);
    g_vh = FB_H; g_cy = (float)FB_H * 0.5f;
}

/* the cube alone: what the pages of letters need, the launcher's among them */
void s1_ms_load_letters(void)
{
    if (g_ms_cube_ok) return;
    g_ms_cube_ok = mesh_load_versioned(&g_ms_cube, "build/dec/MENU/ALETTER.3DX") == 0;
}

void s1_ms_load(void)
{
    if (g_ms_ready) return;
    g_ms_ready = 1;
    s1_ms_load_letters();
    for (int i = 0; i < 7; i++) {
        char file[64];
        snprintf(file, sizeof file, "build/dec/MENU/AAUTO%02d.3DX", i);
        g_ms_car_ok[i] = mesh_load_versioned(&g_ms_car[i], file) == 0;
    }
    for (int i = 0; i < 6; i++) {
        char file[64];
        snprintf(file, sizeof file, "build/dec/MENU/AMAP%d.3DX", i + 1);
        g_ms_map_ok[i] = mesh_load_versioned(&g_ms_map[i], file) == 0;
    }
}

/* ---- the letters of a page: 0x2af30 lays a line out ---- */
static const int g_ms_fly[8][5] = {              /* 0x2218: where a page's letters fly in from, and their swing */
    { 200, 200, -4500, 1000, 1000 }, { 3000, -3000, 1500, 200, 800 }, { 1000, 1000, -8000, 3000, 3000 },
    { 3000, 0, 5000, 0, 0 }, { 2000, 50, 4500, 0, 0 }, { 0, 0, -10500, 500, 800 },
    { -2000, 2000, 3500, 0, 0 }, { 50, 5000, 4500, 3000, 3000 },
};

void s1_ms_page_build(const s1_menu_item *items, int n, int sel, int fly)      /* 0x29838 */
{
    memset(g_ml, 0, sizeof g_ml);
    const int *st = g_ms_fly[g_ms_style];
    float sx = (float)st[0], sy = (float)st[1];
    int row = launcher_first_row(items, n) >= 0 ? launcher_first_row(items, n) : 8 - n, at = 0;
    for (int i = 0; i < n; i++, row += 2) {
        const char *text = g_menu_text[items[i].line + (items[i].value ? *items[i].value : 0)];
        int len = (int)strlen(text);
        int x = 0x1200 - (((len - 1) * -0x280 + 0x2400) >> 1), y = row * -0x180 + 0x820;
        /* the game's pages have six lines at most (rows 2..12) */
        y = launcher_line_y(items, n, i, y);
        for (int k = 0; k < len && at < S1_MS_LETTERS; k++) {
            unsigned char ch = (unsigned char)text[k];
            if (ch < 0x20 || ch > 0x7f) break;
            s1_ms_letter *l = &g_ml[at++];
            l->next_code=ch-0x20; l->used = 1; l->line = i; l->code = ch - 0x20; l->unsel = (i != sel);
            l->part = items == g_page_launch_controls ? launcher_line_part(PAGE_LAUNCH_CONTROLS, i, k) : 0;
            l->no_blank = items == g_page_launch_controls;
            if (l->part && g_ms_part && l->part != g_ms_part) l->unsel = 1;
            l->t[0] = (float)x; l->t[1] = (float)y; l->t[2] = 0.0f;
            l->s[0] = sx != 0.0f ? (float)(int)sx : (float)x;
            l->s[1] = sy != 0.0f ? (float)(int)sy : (float)y;
            l->s[2] = (float)st[2];
            l->a4 = l->unsel ? (float)M_PI : 0.0f;
            l->ax = (float)st[3]; l->ay = (float)st[4];
            l->p = 1.0f; l->rate = 1.0f;
            x -= 0x280;
            float c = cosf(0.09f), s = sinf(0.09f), ox = sx;
            sx = (float)(int)(ox * c + sy * s);
            sy = (float)(int)(sy * c - ox * s);
            if (!fly) {                          /* 0x2b380: a page turned to is simply there, in its first picture too */
                l->p = 0.0f;
                memcpy(l->pos, l->t, sizeof l->pos);
                if (!l->unsel) l->a4 = (float)M_PI / 2.0f;
            }
        }
    }
    g_ms_style = (g_ms_style + 1) % 8;
}

/* a page whose values change where they stand (launcher_values_turn): the letters of a part that
   says something else turn round, one after another */
void s1_ms_values_update(int page, const s1_menu_item *items, int n)
{
    int first=0;
    for(int row=0;row<n;row++) {
        const char *text=g_menu_text[items[row].line];
        int length=(int)strlen(text);
        for(int from=0,to;from<length;from=to) {
            int changed=0,part=launcher_line_part(page,row,from);
            for(to=from;to<length && launcher_line_part(page,row,to)==part;to++)
                if(g_ml[first+to].next_code!=(unsigned char)text[to]-0x20)changed=1;
            if(!changed)continue;
            int order=0;
            for(int k=from;k<to;k++) {
                s1_ms_letter *letter=&g_ml[first+k];
                int code=(unsigned char)text[k]-0x20;
                if(code || letter->next_code) {
                    letter->next_code=code;
                    letter->flipping=1;
                    letter->flip_time=-0.045f*order++;
                }
            }
            if(getenv("OS_MENU_TRACE"))fprintf(stderr,"launcher value animation: row=%d cubes=%d delay=0.045\n",row,order);
        }
        first+=length;
    }
}

/* 0x2b8b8: one frame of the page's letters.  Returns 1 when a page that is
   being left has turned far enough for the next one to take its place. */
int s1_ms_page_step(float dt, int sel)
{
    int turned = 0;
    g_ms_wave += dt * 9.424778f;
    if (g_ms_wave > 25.132742f) g_ms_wave = 0.0f;
    for (int i = 0; i < S1_MS_LETTERS; i++) {
        s1_ms_letter *l = &g_ml[i];
        if (!l->used) continue;
        if(l->flipping) {
            l->flip_time+=dt;
            if(l->flip_time>=0.14f)l->code=l->next_code;
            if(l->flip_time>=0.28f)l->flipping=0;
        }
        l->unsel = (l->line != sel) || (l->part && g_ms_part && l->part != g_ms_part);     /* 0x2b1f4 */
        float e = 1.0f - cosf(l->p * 1.5707964f), w = l->p * 6.2831855f;
        l->pos[0] = cosf(w) * l->ax * l->p + l->t[0] + e * (l->s[0] - l->t[0]);
        l->pos[1] = sinf(w) * l->ay * l->p + l->t[1] + e * (l->s[1] - l->t[1]);
        l->pos[2] = l->t[2] + e * (l->s[2] - l->t[2]);
        float fx = l->unsel ? (l->pos[0] + 4608.0f) * 0.0001085069f : 0.5f;
        float fy = (l->pos[1] + 2080.0f) * 0.0002403846f;
        l->pos[2] += sinf(fx * 6.2831855f + fy * 3.1415927f + g_ms_wave * (l->unsel ? 1.0f : 0.25f)) * 150.0f;
        if (l->p != 0.0f) { l->p -= dt * l->rate; if (l->p < 0.0f) l->p = 0.0f; }
        if (!l->unsel && !g_ms_leaving) {
            if (l->a4 != 0.0f) { l->a4 -= dt * 12.566371f; if (l->a4 < 0.0f) l->a4 = 0.0f; }
        } else if (l->a4 != (float)M_PI) {
            if (g_ms_leaving && l->a4 > 1.5707964f) turned = 1;
            l->a4 += dt * 12.566371f;
            if (l->a4 > (float)M_PI) l->a4 = (float)M_PI;
        }
    }
    return turned;
}

/* ---- the alphabet ring of the name screen: 0x2c320 sets it up ---- */
static void s1_ms_ring_build(void)
{
    memset(g_ml, 0, sizeof g_ml);
    for (int k = 0; k < 26; k++) {
        s1_ms_letter *l = &g_ml[k];
        float a = (float)k * -0.24166098f;
        l->used = 1; l->ring = 1; l->line = k; l->code = k + 0x21; l->unsel = 1;
        l->pos[0] = sinf(a) * 3500.0f; l->pos[2] = cosf(a) * 3500.0f;
        l->t[1] = 160.0f;                                    /* where it comes to rest */
        l->top = 16.0f * 160.0f + (float)((k & 1) * 500);    /* where it drops from */
        l->delay = (float)k * 0.04f;
        l->a4 = 2.1991148f; l->head = (float)k * 0.24166098f;
        l->p = 0.0f; l->bounce = 1;
    }
}

void s1_ms_ring_step(float dt, int letter)                    /* 0x2cd74, 0x2b54c */
{
    for (int k = 0; k < 26; k++) {
        s1_ms_letter *l = &g_ml[k];
        l->unsel = (k != letter);
        l->delay -= dt;
        if (l->delay >= 0.0f) continue;
        l->delay = 0.0f;
        l->pos[1] = l->top + l->p * l->p * (l->t[1] - l->top);
        if (l->bounce > 0) {                     /* falling */
            l->p += dt * 2.5f;
            if (l->p > 1.0f) {
                l->p = 1.0f; l->bounce = 0;
                l->top = (float)(int)(l->top * 0.4f);
                if (l->top - l->t[1] < 0.0f) { l->bounce = -1; l->top = l->t[1]; }
            }
        } else if (l->bounce == 0) {             /* up again, less high */
            l->p -= dt * 2.0f;
            if (l->p < 0.0f) { l->p = 0.0f; l->bounce = 1; }
        }
        if (!l->unsel) {
            if (l->a4 != -0.6283185f) { l->a4 -= dt * 12.566371f; if (l->a4 < -0.6283185f) l->a4 = -0.6283185f; }
        } else if (l->a4 != 2.1991148f) {
            l->a4 += dt * 12.566371f;
            if (l->a4 > 2.1991148f) l->a4 = 2.1991148f;
        }
    }
}

void s1_ms_letters_draw(const camera *cam)
{
    static scene_object cube[S1_MS_LETTERS];
    int n = 0;
    if (!g_ms_cube_ok) return;
    for (int i = 0; i < S1_MS_LETTERS; i++) {
        const s1_ms_letter *l = &g_ml[i];
        if (!l->used || (l->ring && l->delay > 0.0f)) continue;
        if (l->no_blank && !l->code) continue;
        const float flip = l->flipping && l->flip_time > 0 ? l->flip_time / 0.28f * 6.2831853f : 0;
        cube[n++] = s1_ms_thing(&g_ms_cube, l->pos, l->a4 + flip, l->head, 0x35e * l->code + 0x226, NULL);
    }
    s1_draw_things(cam, cube, n);
}

/* the two SCREAMER logos sliding in (0x2df38: sprites 15 and 14) */
void s1_ms_logos(float dt)
{
    if (g_nspr <= 15) return;
    float to0 = (float)((320 - g_spr[15].w / g_s) / 2), to1 = (float)((320 - g_spr[14].w / g_s) / 2);
    if (g_ms_logo[0] < to0) g_ms_logo[0] += dt * 350.0f;
    if (g_ms_logo[0] > to0) g_ms_logo[0] = to0;
    if (g_ms_logo[1] < to1) g_ms_logo[1] += dt * 700.0f;
    if (g_ms_logo[1] > to1) g_ms_logo[1] = to1;
    hud_sprite_draw((int)(g_ms_logo[0] + 4.0f), 0, 15);
    hud_sprite_draw((int)g_ms_logo[1], 0x10, 14);
}

/* entering a screen: its camera, as the game's set-up routines leave it */
void s1_ms_enter(int scr, int pick_car, int pick_track, int letter)
{
    if (scr == 0) {                              /* 0x29ea0 */
        s1_ms_cam_set(0.0f, 0.0f, 4100.0f, 0.0f, 0.0f);
        g_mc.speed = 0.6f;
        g_ms_shown = -1; g_ms_leaving = 0;
        if (g_nspr > 15) {
            g_ms_logo[0] = (float)((320 - g_spr[15].w / g_s) / 2 - 400);
            g_ms_logo[1] = (float)((320 - g_spr[14].w / g_s) / 2 - 800);
        }
    } else if (scr == 2) {                       /* 0x2bdcc */
        s1_ms_cam_set((float)pick_car * -4000.0f, 500.0f, 4100.0f, -0.3926991f, 0.0f);
    } else if (scr == 3) {                       /* 0x2c078 */
        s1_ms_cam_set((float)pick_track * -40000.0f, 4800.0f, 13000.0f, -0.6283185f, 0.0f);
    } else if (scr == 4) {                       /* 0x2c320 */
        float a = (float)letter * -0.24166098f;
        s1_ms_cam_set(sinf(a) * 4500.0f, 1800.0f, cosf(a) * 4500.0f, -0.6283185f, (float)letter * 0.24166098f);
        g_mc.speed = 8.0f; g_mc.pow4 = 0;
        s1_ms_ring_build();
    }
}

/* THE ROOM'S STATE (engine/state.h): its camera, the letters as they stand and turn, and the
   turns of the cars and the tracks.  The models are the game's files. */
void s1_ms_state_list(os_state *io)
{
    os_state_var(io, g_mc); os_state_var(io, g_ml);
    os_state_var(io, g_ms_part); os_state_var(io, g_ms_style); os_state_var(io, g_ms_shown);
    os_state_var(io, g_ms_leaving); os_state_var(io, g_ms_ready);
    os_state_var(io, g_ms_wave); os_state_var(io, g_ms_logo); os_state_var(io, g_ms_turn_car); os_state_var(io, g_ms_turn_map);
}
