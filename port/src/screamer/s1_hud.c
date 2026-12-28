/*
 * s1_hud.c - Screamer's race screen.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "engine/render_format.h"
#include "host/clock.h"
#include "common/art.h"
#include "common/draw_frame.h"
#include "common/needle.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/text.h"
#include "screamer/s1_draw_transform.h"
#include "screamer/s1_hud.h"
#include "screamer/s1_hud_cockpit.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"
#include "engine/state.h"

/*
 * The radar (0x23a68; the lines are 0x1057c): a 72 x 72 window at (4, 124),
 * the picture under it darkened to three quarters (each pixel becomes the
 * palette's nearest colour to 0.75 of itself -- the table built at 0x25870),
 * the track's WALL SEGMENTS drawn as lines in colour 255 turned so that the
 * car's nose is up, every opponent a dot (sprite 5) and the player the arrow
 * (sprite 4) in the middle.  One pixel is 32768 / zoom units, zoom = 24, 48
 * or 72 from the game's options (0x1d2a0; 0 there = no radar).
 */
int g_radar_zoom = 24;       /* 0x20810 starts at 1 = the widest of the three (0x23a85); M steps on */

/* 0x102e4: a line cut to the window (left, right, top, bottom) in whole numbers, the row under the
   window still drawn, then the needles' own line. */
static void s1_radar_line(const int window[4], int x0, int y0, int x1, int y1)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    const int left = window[0], right = window[1], top = window[2], bottom = window[3];
    if (y0 < top) {
        if (y1 < top) return;
        x0 += (x0 - x1) * (top - y0) / (y0 - y1); y0 = top;
    }
    if (y1 < top) { x1 += (x1 - x0) * (top - y1) / (y1 - y0); y1 = top; }
    if (y0 >= bottom) {
        if (y1 >= bottom) return;
        x0 += (x0 - x1) * (bottom - y0) / (y0 - y1); y0 = bottom;
    }
    if (y1 >= bottom) { x1 += (x1 - x0) * (bottom - y1) / (y1 - y0); y1 = bottom; }
    if (x1 <= left) return;
    if (x0 < left) { y0 += (y0 - y1) * (left - x0) / (x0 - x1); x0 = left; }
    if (x0 >= right) return;
    if (x1 >= right) { y1 += (y1 - y0) * (right - x1) / (x1 - x0); x1 = right - 1; }
    dash_line(x0, y0, x1, y1, 255);
}

/* a product of 14 bits (0x1057c): cut downwards, and one more below zero */
static int s1_radar_part(int64_t product) { const int v = (int)(product >> 14); return v - (v < 0); }

static void s1_hud_radar(void)
{
    if (!g_radar_zoom) return;
    const s1_car_state *c = &g_pc;
    const int window[4] = { 4 * g_s, 0x4c * g_s, 0x7c * g_s, 0xc4 * g_s };
    g_clip[0] = window[0]; g_clip[1] = window[1]; g_clip[2] = 0x7c * SY + g_oy; g_clip[3] = 0xc4 * SY + g_oy;
    /* every pixel of the window to the palette's nearest of three quarters of it: the game's
       table, built once a palette (0x25870) */
    const uint8_t *const dark = pal_darker(0.75f);
    for (int y = g_clip[2]; y < g_clip[3]; y++)
        for (int x = g_clip[0]; x < g_clip[1]; x++) fb[y * FB_W + x] = os_pixel_darken(fb[y * FB_W + x], 0.75f, dark);
    /* the car's place in whole units and its heading in 2048ths of a turn; the table (0x30190) has 15 bits */
    const int zoom = g_radar_zoom * g_s, cx = (int)c->x, cy = (int)c->y;
    const double turn = s1_heading(c->yaw) * (3.141592 / 1024.0);
    const int sine = (int)(sin(turn) * 32767.0), cosine = (int)(cos(turn) * 32767.0);
    for (int i = 0; g_scene && i < g_scene->nwall; i++) {
        const scene_wall *w = &g_scene->wall[i];
        const int end[2][2] = { { (int)w->x1 - cx, (int)w->y1 - cy }, { (int)w->x2 - cx, (int)w->y2 - cy } };
        if (abs(end[0][0]) > 70000 || abs(end[0][1]) > 70000) continue;
        int at[2][2];
        for (int k = 0; k < 2; k++) {
            const int64_t ax = end[k][0] >> 2, ay = end[k][1] >> 2;
            const int across = s1_radar_part(ax * cosine) + s1_radar_part(ay * sine);
            const int along = s1_radar_part(ay * cosine - ax * sine);
            at[k][0] = 40 * g_s - s1_radar_part((int64_t)zoom * across);
            at[k][1] = 160 * g_s + s1_radar_part((int64_t)zoom * along);
        }
        s1_radar_line(window, at[0][0], at[0][1], at[1][0], at[1][1]);
    }
    const float s = (float)g_radar_zoom / 32768.0f, cs = cosf(c->yaw), sn = sinf(c->yaw);
    for (int k = 0; k < g_nopp; k++) {
        if (s1_race_linked() && !s1_race_link_other(k)) continue;       /* 0x23b53 */
        const float dx = (float)((int)g_opp[k].x - cx), dy = (float)((int)g_opp[k].y - cy);
        hud_sprite_px((int)((39.0f - (float)(int)(dy * sn + dx * cs) * s) * (float)g_s),
                      (int)((159.0f + (float)(int)(dy * cs - dx * sn) * s) * (float)g_s), 5);
    }
    hud_sprite_draw(0x26, 0x9e, 4);
    g_clip[0] = 0; g_clip[1] = FB_W; g_clip[2] = 0; g_clip[3] = FB_H;
}

void s1_hud_draw(int instruments)
{
    char buf[64];
    if (g_replay) {                                          /* 0x23475: the blinking R, the lights and nothing else */
        if (((uint32_t)host_ms() / 10) & 0x80)                    /* (its clock: 1/100 s) */
            { LAY_BOT(); hud_text(8, 0xaa, "R", 0, 6, 1); }
        LAY_TOP();
        if (g_race_clock < 8.0f) hud_sprite_draw(0x78, 0x36, (int)(g_race_clock) / 2);
        LAY_MID();
        return;
    }
    /* (a taller picture: the labels and what goes with them at the top, the
       instruments and the radar at the bottom, the end's words in the middle) */
    LAY_TOP();
    if (g_have_implet) pkc_draw(g_implet);
    LAY_BOT();
    if (instruments == 1 && g_views[g_view].cockpit) {
        s1_cockpit_draw();
        if (g_have_dash) {
            dash_needle(g_dash[2], g_dash[3], g_dash[0], g_needle_speed, 255);
            dash_needle(g_dash[5], g_dash[6], g_dash[0], g_needle_rpm, 255);
            int gear = g_pc.gear;
            if (gear >= 0 && gear <= 6)
                /* the lamps' places ARE in the picture's own pixels (the H section's are doubled) */
                hud_sprite_px(g_dash[8 + gear * 3], g_dash[9 + gear * 3], g_dash[1] + gear);
        }
    } else if (instruments) {
        if (g_have_impres) pkc_draw(g_impres);
        snprintf(buf, sizeof buf, "\001%03d", (int)(g_pc.speed * 0.017f));
        hud_text(0x10f, 0xbb, buf, 2, 7, 1);
        snprintf(buf, sizeof buf, "\001%d", g_pc.gear);
        hud_text(0x130, 0xbb, buf, 2, 1, 1);
        dash_needle(0x10f, 0xa8, 0x1e, g_needle_rpm, 0x75);
    }

    LAY_TOP();
    snprintf(buf, sizeof buf, "%d", (int)(g_timer));
    hud_text_centred(8 * g_s, buf, 6, 2);           /* (STARTH, 0x234ed, gives 16 to a routine that doubles it again) */
    int lap = g_laps < g_total_laps ? g_laps + 1 : g_laps;
    snprintf(buf, sizeof buf, "%d:", lap);
    g_hud_native = 1;                                /* (the width is not halved: STARTH 0x23597) */
    int w = hud_text(8 * g_s, 0xb * g_s, buf, 1, 5, 1);
    snprintf(buf, sizeof buf, "%d", g_total_laps);
    hud_text(w + 5 * g_s, 0x14 * g_s, buf, 4, 5, 1);
    g_hud_native = 0;
    snprintf(buf, sizeof buf, "%d", g_player_rank);
    hud_text(0x114, 0xb, buf, 1, 5, 1);
    hud_clock(buf, sizeof buf, g_total_time);
    hud_text(8, 0x38, buf, 3, 2, 1);
    hud_clock(buf, sizeof buf, g_lap_time);
    hud_text(8, 0x48, buf, 3, 2, 1);
    hud_clock(buf, sizeof buf, g_record_shown);     /* 0x23658: the record, not this race's best */
    hud_text(8, 0x58, buf, 3, 2, 1);
    LAY_BOT();
    s1_hud_radar();
    LAY_TOP();

    if (g_race_clock < 8.0f) hud_sprite_draw(0x78, 0x36, (int)(g_race_clock) / 2);
    LAY_MID();

    /*
     * THE END OF THE RACE (0x20eb8 finished, 0x20f88 out of time, 0x21048 draws
     * it; build/decomp/race_end.c).  Finished: "GREAT!" at y 62 if you won,
     * "<n>TH POSITION" at y 90 and the total time at y 120, all centred in
     * font 0 colour 2.  Out of time, once the car has rolled to a stop:
     * "TIME OVER" at y 90.  The game holds that for five seconds (and the
     * voice), on its trackside camera, and leaves the race; the port keeps it
     * on screen until ENTER starts the race again.
     */
    if (g_finished && g_mode == S1_MODE_ATTACK) {
        hud_text_centred(0x5a, g_text[g_attack_won ? 14 : 13], 0, 2);
    } else if (g_finished && g_mode != 1) {
        hud_text_centred(0x5a, g_text[14], 0, 2);
        if (g_perfect) hud_text_centred(0x78, g_text[15], 0, 2);
    } else if (g_finished && s1_race_linked()) {            /* 0x18fec: until the others are in */
        hud_text_centred(0x5a, g_text[23], 0, 2);
    } else if (g_finished) {
        if (!g_final_rank) g_final_rank = g_player_rank;
        if (g_final_rank == 1) hud_text_centred(0x3e, g_text[11], 0, 2);
        snprintf(buf, sizeof buf, "%s %s", g_text[g_final_rank >= 1 && g_final_rank <= 10 ? g_final_rank : 10],
                 g_text[0]);
        hud_text_centred(0x5a, buf, 0, 2);
        hud_clock(buf, sizeof buf, g_total_time);
        hud_text_centred(0x78, buf, 0, 2);
    } else if (g_game_over) {
        hud_text_centred(0x5a, g_text[22], 0, 2);
    }
}

/* THE RACE SCREEN'S STATE (engine/state.h): the radar's zoom and the needles, which ease */
void s1_hud_state_list(os_state *io)
{
    os_state_var(io, g_radar_zoom); os_state_var(io, g_needle_speed); os_state_var(io, g_needle_rpm);
}
