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
#include "screamer/s1_hud.h"
#include "screamer/s1_hud_cockpit.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_player.h"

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

static void s1_hud_radar(void)
{
    if (!g_radar_zoom) return;
    const s1_car_state *c = &g_pc;
    g_clip[0] = 4 * g_s; g_clip[1] = 0x4c * g_s; g_clip[2] = 0x7c * SY + g_oy; g_clip[3] = 0xc4 * SY + g_oy;
    /* every pixel of the window to the palette's nearest of three quarters of it: the game's
       table, built once a palette (0x25870) */
    const uint8_t *const dark = pal_darker(0.75f);
    for (int y = g_clip[2]; y < g_clip[3]; y++)
        for (int x = g_clip[0]; x < g_clip[1]; x++) fb[y * FB_W + x] = os_pixel_darken(fb[y * FB_W + x], 0.75f, dark);
    float s = (float)(g_radar_zoom * g_s) / 32768.0f, cs = cosf(c->yaw), sn = sinf(c->yaw);
    for (int i = 0; g_scene && i < g_scene->nwall; i++) {
        const scene_wall *w = &g_scene->wall[i];
        float ax = w->x1 - c->x, ay = w->y1 - c->y, bx = w->x2 - c->x, by = w->y2 - c->y;
        if (fabsf(ax) > 70000.0f || fabsf(ay) > 70000.0f) continue;
        int x0 = 40 * g_s - (int)floorf((ax * cs + ay * sn) * s), y0 = 160 * g_s + (int)floorf((ay * cs - ax * sn) * s);
        int x1 = 40 * g_s - (int)floorf((bx * cs + by * sn) * s), y1 = 160 * g_s + (int)floorf((by * cs - bx * sn) * s);
        int dx = abs(x1 - x0), dy = abs(y1 - y0), n = dx > dy ? dx : dy;
        for (int k = 0; k <= n; k++)
            hud_put(n ? x0 + (x1 - x0) * k / n : x0, n ? y0 + (y1 - y0) * k / n : y0, 255);
    }
    for (int k = 0; k < g_nopp; k++) {
        float dx = g_opp[k].x - c->x, dy = g_opp[k].y - c->y;
        hud_sprite_px((int)(39.0f * (float)g_s - (dy * sn + dx * cs) * s),
                      (int)(159.0f * (float)g_s + (dy * cs - dx * sn) * s), 5);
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
    hud_text_centred(8, buf, 6, 2);
    int lap = g_laps < g_total_laps ? g_laps + 1 : g_laps;
    snprintf(buf, sizeof buf, "%d:", lap);
    int w = hud_text(8, 0xb, buf, 1, 5, 1);
    snprintf(buf, sizeof buf, "%d", g_total_laps);
    hud_text(w + 5, 0x14, buf, 4, 5, 1);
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
