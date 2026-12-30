/*
 * s2_hud.c - Screamer 2's race screen.  Its texts, its dark boxes, the instruments and the
 * end's lists.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "engine/state.h"
#include "host/port.h"
#include "common/needle.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_cockpit.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_save.h"
#include "screamer2/s2_sim.h"
#include "common/instruments.h"

/* Screamer 2's (0x37e06): the same, but "no time yet" (3599.999, the lists' empty row) is
   "--:--:--" */
static void s2_clock(char *out, size_t n, float t)
{
    uint32_t bits;
    memcpy(&bits, &t, 4);
    if (bits == 0x4560fffcu) snprintf(out, n, "--:--:--");
    else hud_clock(out, n, t);
}

/*
 * SCREAMER 2'S RACE SCREEN (0x45882, with 0x46b76 the instrument, 0x456fb the bar of who is
 * where, 0x333c1 a sprite in the middle).  The texts are GAME.TXT's, the font and sprites
 * GAMEL / GAMEH of GAME1; places are the game's, in 320 x 200.  What it shows is read from
 * the game's memory (s2_hud).
 */
char g_s2_gt[64][40];        /* GAME.TXT's lines, the notes (*) left out: 0 1ST .. 3 4TH, 4 POSITION,
                                       5 CONGRATULATIONS !, 11 REPLAY, 12 RACE AGAIN, 13 EXIT, 20 THIS LAP ... */
#define g_s2_text (g_s2_gt + 20)    /* THIS LAP, TOTAL, BEST LAP, BEST TOTAL, BEST LAP!, WRONG WAY, POSITION, LAP */
float g_s2_dial_speed, g_s2_dial_revs;
static int   g_s2_end_first;                 /* the end's list of best times: its first row shown, and how far it has slid to the next */
static float g_s2_end_part, g_s2_wrong_on;   /* ... and the seconds WRONG WAY has been up */

void s2_hud_load(void)
{
    {
        static char str[260][40];
        const int n = text_lines("build/dec/LOCAL/STRINGS.TXT", str, 260);
        for (int i = 0; i + 3 < n; i++)
            if (!strcmp(str[i], "CONDOR")) { for (int k = 0; k < 4; k++) snprintf(g_s2_team[k], sizeof g_s2_team[k], "%s", str[i + k]); break; }
    }
    g_fnt_file = "build/dec/GAME1/GAMEL.FNT";
    g_spr_file = "build/dec/GAME1/GAMEL.SPR";
    hud_load();
    FILE *f = fopen("build/dec/LOCAL/GAME.TXT", "r");
    if (f) {
        char line[128];
        int at = 0;
        while (at < 64 && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '*') continue;
            snprintf(g_s2_gt[at++], sizeof g_s2_gt[0], "%s", line);
        }
        fclose(f);
    }
}

/*
 * A DARKENED BOX (0x51698(x, y, width, height); x and the width cut to fours): every pixel
 * goes through a table of 256 built from the palette when it is set (0x5105e) -- for each
 * colour the palette's nearest to 0.67 of it (the first of equals), and where that is the
 * colour itself, the nearest to 0.7 of that again.  (The routine builds a second table,
 * 0.6, for another use.)
 */
void s2_dark_box(int x, int y, int w, int h)
{
    const uint8_t *dark = g_s2_dark[0];
    s2_dark_make();
    x &= ~3; w &= ~3;
    int low = y * SY, high = (y + h) * SY;
    float keep = 0.6f;                                   /* (9 fifteenths: Screamer 2's START65L 0xd2e31; in 256 colours the table's 0.67) */
    if (g_rally_glide_hud) {                             /* (0xc25ed: black over it, 0x60 of 255) */
        low = glide_hud_y(low); high = glide_hud_y(high);
        keep = 159.0f / 255.0f;
    }
    for (int yy = low + g_oy; yy < high + g_oy && yy < FB_H; yy++)
        for (int xx = x * g_s; xx < (x + w) * g_s && xx < FB_W; xx++) {
            os_pixel *p = &fb[yy * FB_W + xx];
            *p = os_pixel_darken(*p, keep, dark);
        }
}

static int s2_text_run(int x, int y, const char *str, int font, int colour, int space, int draw)
{
    /* One text routine in both games (Rally's STARTL 0xc5040, S2_3DFX 0xdd5e0): the space comes
       before each letter but the first, and a fixed cell takes it from the second on. */
    const int keep = g_rally_race_text;
    if (os_game() != 1) g_rally_race_text = 1;
    g_hud_space = space;
    const int w = hud_text(x, y, str, font, colour, draw);
    g_hud_space = NO_SPACE;
    g_rally_race_text = keep;
    return w;
}
/* the race screens of Screamer 2 in the screen's own pixels: its high-resolution programs double
   the places and the space of 2, and keep the spaces of 1 and -1 (S2_3DFX 0x4c57d, 0x4d825,
   0x4c831) */
static int s2_text_px(int x, int y, const char *str, int font, int colour, int space, int draw)
{
    const int native = g_hud_native;
    g_hud_native = 1;
    const int w = s2_text_run(x, y, str, font, colour, s2_screen_hi() && space > 1 ? space * 2 : space, draw);
    g_hud_native = native;
    return w;
}
int s2_text(int x, int y, const char *str, int font, int colour, int space)      /* 0x50f45 */
{
    if (os_game() == 2 && s2_screen_hi() && !g_hud_native) return s2_text_px(x * 2, y * 2, str, font, colour, space, 1) / 2;
    return s2_text_run(x, y, str, font, colour, space, 1);
}
int s2_text_wide(const char *str, int font, int space)                           /* 0x51020 */
{
    if (os_game() == 2 && s2_screen_hi() && !g_hud_native) return s2_text_px(0, 0, str, font, 0, space, 0) / 2;
    return s2_text_run(0, 0, str, font, 0, space, 0);
}
void s2_text_centred(int y, const char *str, int font, int colour, int space)   /* 0x3327c */
{
    if (os_game() == OS_GAME_RALLY) {
        /* STARTL 0x2a990. The high-resolution programs (STARTH 0x2aa20) halve the width, double
           the place and leave the space as it is: 2 pixels here, 4 in their boxes and tables. */
        const int native = g_hud_native;
        g_hud_native = 1;
        const int x = (320 - s2_text_wide(str, font, space) / g_s) >> 1;
        s2_text(x * g_s, y * g_s, str, font, colour, space);
        g_hud_native = native;
        return;
    }
    s2_text((320 - s2_text_wide(str, font, space)) >> 1, y, str, font, colour, space);
}

void s2_hud_bend_draw(float dt)
{
    s2_hud_state h;
    (void)dt;
    if (!g_nfont || !g_nspr) return;
    if (s2_two_players()) {                              /* (each player's, in his half) */
        LAY_TOP();
        for (int p = 0; p < 2; p++) { s2_hud_of(p, &h); if (h.bend >= 0 && !h.finished) s2_sprite_centred(p * 100 + 10, h.bend); }
        return;
    }
    s2_hud(&h);
    LAY_TOP();
    if (h.bend >= 0) s2_sprite_centred(0x32, h.bend);
}

void s2_sprite_centred(int y, int n)              /* 0x333c1 */
{
    if (n < 0 || n >= g_nspr) return;
    /* (640 wide: the two together halved, as every program of the two sequels does; each by itself is a
       place too far to the right where both are odd) */
    hud_sprite_draw((320 - (g_spr[n].w + g_spr[n].ox) / g_s) / 2 - g_spr[n].ox / g_s / 2, y, n);
}

/*
 * TWO PLAYERS: THE RACE SCREEN IN TWO HALVES (0x457d6's branch for the mode's 0x40, the
 * instruments 0x46aca, the end 0x4707c).  Everything of a player is a hundred rows down for the
 * second.  The instruments always: the dial (sprite 0x1a) at (0xee, 0x87 less a hundred for the
 * first), the speed at (0x10b, 0x50) and the gear at (0x12b, 0x50), the needle from (0x10f, 0xab
 * less a hundred).  While his car has not finished: the bend's arrow at row 10 (0x45450), the
 * bar of the two cars at row 3 (0x4564f), the gap's message at row 0x23 for the one who is
 * second, the lap at (8, 7) with the laps after it at row 0x10, the laurel at (0x10e, 0) for
 * the one who is first and the place at (0x11e, 7).  No "LAP", no "POSITION", no times.  WRONG
 * WAY at row 10 of a car's half, on in every other second it has gone so (car +0x20c) -- not
 * while the first player's camera is a trackside one.  The start's lights once, at row 0x3c: in
 * the upper half only.  A car that has finished: "1ST POSITION" at row 0x28 of its half and its
 * time at 0x3a; both: the darkened band at the bottom with RACE AGAIN and EXIT in its two halves,
 * left and right to choose, ENTER to take (s2_race.c).
 */
static float g_s2_two_speed[2], g_s2_two_revs[2];
static void s2_hud_two_draw(float dt)
{
    s2_hud_state h[2];
    char buf[64];
    const int px = s2_screen_hi() ? 2 : 1;
    s2_hud_of(0, &h[0]); s2_hud_of(1, &h[1]);
    LAY_TOP();
    for (int p = 0; p < 2; p++) {
        const float k = powf(0.75f, 50.0f * dt);
        const float ws = h[p].speed * 1.513f, wr = h[p].revs;
        g_s2_two_speed[p] = ws + (g_s2_two_speed[p] - ws) * k;
        g_s2_two_revs[p] = wr + (g_s2_two_revs[p] - wr) * k;
        hud_sprite_draw(0xee, 0x87 - (1 - p) * 100, 0x1a);
        snprintf(buf, sizeof buf, "%03d", (int)((g_s2_gt[28][0] | 0x20) == 'm' ? g_s2_two_speed[p] / 1.6f : g_s2_two_speed[p]));
        s2_text(0x10b, p * 100 + 0x50, buf, 2, 5, 1);
        snprintf(buf, sizeof buf, "%d", h[p].gear);
        s2_text(0x12b, p * 100 + 0x50, buf, 2, 4, 2);
        dash_needle(0x10f, 0xab - (1 - p) * 100, 0x1e, g_s2_two_revs[p] * 3.1415927f, 0x5b);
    }
    *h[0].message_left -= dt; if (*h[0].message_left < 0.0f) *h[0].message_left = 0.0f;
    for (int p = 0; p < 2; p++) {
        const int y = p * 100;
        if (h[p].finished) continue;
        if (h[p].bend >= 0 && !(s2_race_turns() & 0x10)) s2_sprite_centred(y + 10, h[p].bend);
        s2_dark_box(0x6c, y + 4, 0x68, 7);
        hud_sprite_draw(0x6c, y + 2, 0x25);
        for (int i = 0; i < h[p].ncars && i < 4; i++)
            if (h[p].car[i] != p) hud_sprite_draw((int)(160.0f - h[p].ahead[i] * 50.0f - 4.0f), y + 3, h[p].team[i] + 4);
        hud_sprite_draw(0x9c, y + 3, 9);
        if (*h[p].message_left > 0.0f && h[p].position == 2) {
            if (h[p].message[1] == '+') s2_text_centred(y + 0x23, h[p].message, 8, 3, -1);
            else s2_text_centred(y + 0x23, h[p].message, 7, 1, -1);
        }
        snprintf(buf, sizeof buf, "%d:", h[p].lap);
        const int w = s2_text_px(0, 0, buf, 1, 1, 2, 0);
        s2_text(8, y + 7, buf, 1, 1, 2);
        snprintf(buf, sizeof buf, "%d", h[p].laps);
        s2_text_px(w + 5 * px, (y + 0x10) * px, buf, 4, 1, 2, 1);
        if (h[p].position == 1) hud_sprite_draw(0x10e, y, 0x72);
        snprintf(buf, sizeof buf, "%d", h[p].position);
        s2_text(0x11e, y + 7, buf, 1, 1, 2);
    }
    if (h[0].human_view != 1)
        for (int p = 0; p < 2; p++) {
            if (h[p].wrong_way) *h[p].wrong_time += dt; else *h[p].wrong_time = 0.0f;
            if (((int)*h[p].wrong_time & 1) == 1) s2_text_centred(p * 100 + 10, g_s2_text[5], 0, 1, 2);
        }
    if (h[0].clock < 4.0f && !h[0].finished) s2_sprite_centred(0x3c, 0x42 + (int)h[0].clock);
    /* the end (0x4707c) */
    for (int p = 0; p < 2; p++) {
        const int place = h[p].place_text;
        if (!h[p].finished) continue;
        snprintf(buf, sizeof buf, "%s %s", g_s2_gt[place >= 1 && place <= 4 ? place - 1 : 3], g_s2_gt[4]);
        s2_text_centred(p * 100 + 0x28, buf, 0, 1, 2);
        s2_clock(buf, sizeof buf, h[p].total);
        s2_text_centred(p * 100 + 0x3a, buf, 0, 1, 2);
    }
    if (h[0].finished && h[1].finished) {
        s2_dark_box(0, 0xb4, 0x140, 0x14);
        for (int k = 0; k < 2; k++) {
            const int lit = (k == g_s2_end_sel) && ((int)g_s2_end_blink & 0x20);
            const char *t = g_s2_gt[12 + k];
            s2_text(k * 0xa0 + ((0xa0 - s2_text_wide(t, lit ? 8 : 7, 2)) >> 1), 0xb8, t, lit ? 8 : 7, lit ? 3 : 1, 2);
        }
        if (g_s2_end_t <= 0.0f) g_s2_end_sel = 0;
        s2_sound_end(dt * S2_STEP_RATE);
        g_s2_end_t += dt > 0.0f ? dt * S2_STEP_RATE : 0.0001f;
        g_s2_end_blink += dt * 100.0f;
    }
}

void s2_hud_draw(float dt)
{
    s2_hud_state h;
    char buf[64];
    if (!g_nfont || !g_nspr) return;
    if (s2_two_players()) { s2_hud_two_draw(dt); return; }
    s2_hud(&h);
    if (getenv("OS_S2ENDTEST")) { h.finished = 1; g_s2_end_t = (float)atof(getenv("OS_S2ENDTEST")); }   /* a test: the end's screen, so many seconds in */
    /*
     * "1ST" OVER THE LEADING CAR (0x4962c, called after the scene is drawn and before the
     * race screen, in every view): for the car that is first, when it is not the player's
     * (mode bit 1 set, bits 0x30 clear), the point 500 above its place is put through the
     * camera (0x492d1) and sprite 0x26 drawn 10 to the left of it and 12 above -- no further
     * than 20000 away, and within the scene's rows.  (The game's own sum divides by the depth
     * + 128; the port uses its own lens, so that the mark sits over the car as drawn.)
     */
    if (h.leader >= 0 && h.leader < S2_CARS && g_s2_obj[h.leader]) {
        const scene_object *o = g_s2_obj[h.leader];
        const float w[3] = { o->x, o->y, o->z + 500.0f };
        vtx v;
        to_view(w, &v);
        if (s2_race_turns() & 0x10) v.x = -v.x;         /* (a mirrored picture: the car is on the other side) */
        if (v.z > 1.0f && v.z <= 20000.0f) {
            const float f = g_focal_x / (float)g_s / (v.z + g_lens_back);
            const float eye = g_cy / (float)SY / (g_rally_glide_hud ? 1.2f : 1.0f);
            /* (the high-resolution programs double the sum before they cut it to a whole number) */
            const float k = s2_screen_hi() ? 2.0f : 1.0f;
            /* (an upside-down picture: the mark's place swapped top to bottom with the scene's rows) */
            const float row = eye - v.y * f - 12.0f, rows = (float)(g_vh / SY) / (g_rally_glide_hud ? 1.2f : 1.0f), high = (float)(g_spr[0x26].h / g_s);
            const int lx = (int)((150.0f + v.x * f) * k), ly = (int)((s2_race_turns() & 0x20 ? rows - row - high : row) * k), u = g_s / (int)k;
            if (lx * u > -20 * g_s && lx * u < 320 * g_s && ly * u > -16 * g_s && ly * u < g_vh / SY * g_s) { LAY_TOP(); hud_sprite_px(lx * u, ly * u, 0x26); }
        }
    }
    LAY_TOP();
    /* the instrument (0x46b76): the dial, the speed, the gear, the rev needle -- both eased
       by table entry 0x32, 0.75 to the power of fiftieths of a second */
    {
        const float k = powf(0.75f, 50.0f * dt);
        const float ws = h.speed * 1.513f, wr = h.revs;
        g_s2_dial_speed = ws + (g_s2_dial_speed - ws) * k;
        g_s2_dial_revs = wr + (g_s2_dial_revs - wr) * k;
    }
    /* (0x45882: the instrument every frame but the attract race's, the race over too; the
       texts below only while the player's car has not finished, car +0x4c bit 0) */
    {
        LAY_BOT();
        if (h.view == 6) s2_dash_draw(&h);                /* (0x46b76: view 6 the dashboard, view 1 nothing, else the dial) */
        else if (h.view != 1) {
        hud_sprite_draw(0xee, 0x84, 0x1a);
        /* in miles (/ 1.6) when GAME.TXT's word for the unit begins with an M (0x2ef4e sets
           0x124654 so; the English file's is MPH) */
        snprintf(buf, sizeof buf, "%03d", (int)((g_s2_gt[28][0] | 0x20) == 'm' ? g_s2_dial_speed / 1.6f : g_s2_dial_speed));
        s2_text(0x10b, 0xb1, buf, 2, 5, 1);
        snprintf(buf, sizeof buf, "%d", h.gear);
        s2_text(299, 0xb1, buf, 2, 4, 2);
        dash_needle(0x10f, 0xa8, 0x1e, g_s2_dial_revs * 3.1415927f, 0x5b);
        }
    }
    if (!h.finished && h.view != 1) {                    /* (0x45882: not over the trackside cameras) */
        const int px = s2_screen_hi() ? 2 : 1;
        LAY_TOP();
        if (h.ncars > 1 && (!(h.mode & 4) || h.ghost)) {
            if (h.position == 1) hud_sprite_draw(0x10e, 4, 0x72);
            s2_text_px(0x138 * px - s2_text_px(0, 0, g_s2_text[6], 3, 3, -1, 0), 2 * px, g_s2_text[6], 3, 3, -1, 1);
            snprintf(buf, sizeof buf, "%d", h.position);
            s2_text(0x11e, 0xb, buf, 1, 1, 2);
        }
        if (*h.message_left > 0.0f) {
            if (h.message[1] == '+') s2_text_centred(0x23, h.message, 8, 3, -1);
            else s2_text_centred(0x23, h.message, 7, 1, -1);
        }
        if (!(h.mode & 8)) {
        s2_text(8, 2, g_s2_text[7], 3, 3, -1);
        snprintf(buf, sizeof buf, "%d:", h.lap);         /* ("%d%c": the figures' font has ':' after '9' and nothing else) */
        const int w = s2_text_px(0, 0, buf, 1, 1, 2, 0);
        s2_text(8, 0xb, buf, 1, 1, 2);
        snprintf(buf, sizeof buf, "%d", h.laps);
        s2_text_px(w + 5 * px, 0x14 * px, buf, 4, 1, 2, 1);
        buf[0] = 1; s2_clock(buf + 1, sizeof buf - 1, h.this_lap);
        s2_text(8, 0x38, g_s2_text[0], 3, 3, -1);
        s2_text(8, 0x40, buf, 3, 1, -1);
        buf[0] = 1; s2_clock(buf + 1, sizeof buf - 1, h.total);
        s2_text(8, 0x48, g_s2_text[1], 3, 3, -1);
        s2_text(8, 0x50, buf, 3, 1, -1);
        s2_text(0x10e, 0x38, g_s2_text[2], 3, 3, -1);
        s2_text(0x10e, 0x40, h.best_lap, 3, 1, -1);
        s2_text(0x10e, 0x48, g_s2_text[3], 3, 3, -1);
        s2_text(0x10e, 0x50, h.best_total, 3, 1, -1);
        }
        if (*h.best_lap_left > 0.0f && ((int)(*h.best_lap_left * 2.0f) & 1)) s2_text_centred(0xf, g_s2_text[4], 0, 1, 2);
        if (h.mode & 8) {
            /* a free run: the lap's five times, A to E, and against the best lap's; this
               lap's clock and the best lap above them */
            for (int k = 0; k < 5; k++) {
                const char letter[2] = { (char)('A' + k), 0 };
                s2_text(8, k * 8 + 0x38, letter, 3, 3, -1);
                s2_text(0x105, k * 8 + 0x38, letter, 3, 3, -1);
                s2_text(0x12, k * 8 + 0x38, h.split_now + k * 0xb, 3, 1, -1);
                s2_text(0x10a, k * 8 + 0x38, h.split_best + k * 0xb, 3, 1, -1);
            }
            buf[0] = 1; s2_clock(buf + 1, sizeof buf - 1, h.this_lap);
            s2_text(8, 0x10, g_s2_text[0], 3, 3, -1);
            s2_text(8, 0x18, buf, 3, 1, -1);
            s2_text(0x10e, 0x10, g_s2_text[2], 3, 3, -1);
            s2_text(0x10e, 0x18, h.best_lap, 3, 1, -1);
        }
        /* who is where (0x456fb): the bar, every other car's mark 50 pixels a 200000 of the
           track ahead of or behind the middle, the player's in the middle */
        if (h.ncars > 1 && (!(h.mode & 4) || h.ghost)) {
            s2_dark_box(0x6c, 4, 0x68, 7);
            hud_sprite_draw(0x6c, 2, 0x25);
            for (int i = 0; i < h.ncars && i < 4; i++)
                if (i != s2_player()) hud_sprite_draw((int)(160.0f - h.ahead[i] * 50.0f - 4.0f), 3, h.team[i] + 4);
            hud_sprite_draw(0x9c, 3, 9);
        }
    }
    /*
     * A REPLAY'S BAND (0x463c0, while the player's car runs): a darkened band along the
     * bottom and on it, in the big letters, the team of the car the cameras follow and the
     * view -- "CONDOR - EXTERNAL" (the team's name from STRINGS.TXT, the view's from GAME.TXT:
     * 1 EXTERNAL, 2 INCAR, 3 BACK, 4 NEAR, 6 INSIDE; no text for another view).
     */
    {
        int team, view;
        if (s2_replay_band(&team, &view)) {
            static const int word[7] = { -1, 29, 30, 31, 32, -1, 33 };
            LAY_BOT();
            s2_dark_box(0, 0xb4, 0x140, 0x14);
            if (view >= 0 && view < 7 && word[view] >= 0 && team >= 0 && team < 4) {
                snprintf(buf, sizeof buf, "%s - %s", g_s2_team[team], g_s2_gt[word[view]]);
                s2_text(10, 0xb4, buf, 0, 1, 2);
            }
        }
    }
    /*
     * THE END (0x4746a, a race's; the car is the trackside cameras' now, 0x201ee).  Four
     * seconds of where the player came and the time, then the track's name, and the choices
     * on a darkened band -- left and right choose, ENTER takes -- and the track's best times.
     */
    if (h.finished) {
        LAY_MID();                                       /* (a taller picture: the end's screen in the middle) */
        if (g_s2_end_t >= 4.0f) s2_sound_end(dt * S2_STEP_RATE);
        if (g_s2_end_t < 4.0f && (h.mode & 4)) {
            /* time attack's (0x48980): the total and the best lap */
            s2_text_centred(0x3c, g_s2_text[1], 0, 1, 2);
            s2_clock(buf, sizeof buf, h.total);
            s2_text_centred(0x50, buf, 0, 1, 2);
            s2_text_centred(100, g_s2_text[18], 0, 1, 2);
            s2_clock(buf, sizeof buf, h.lap_best);
            s2_text_centred(0x78, buf, 0, 1, 2);
        } else if (g_s2_end_t < 4.0f) {
            if (h.position == 1) s2_text_centred(0x46, g_s2_gt[5], 0, 1, 2);
            snprintf(buf, sizeof buf, "%s %s", g_s2_gt[h.position >= 1 && h.position <= 4 ? h.position - 1 : 3], g_s2_gt[4]);
            s2_text_centred(100, buf, 0, 1, 2);
            s2_clock(buf, sizeof buf, h.total);
            s2_text_centred(0x82, buf, 0, 1, 2);
        } else if (h.mode & 2) {
            /* the championship's (0x47e75): CONTINUE -- REPLAY and CONTINUE in halves when there
               is a replay -- and the cars that have done their laps by their places: name, car,
               time and the points for the place (in a replay, the race's own: 0x132384) */
            static const int points_of[4] = { 10, 6, 3, 0 };
            s2_result r[4];
            const int lit = ((int)g_s2_end_blink & 0x20) != 0, nr = s2_replaying() ? s2_champ_kept(r) : s2_results(r);
            int done = 0;
            for (int k = 0; k < nr; k++) done += r[k].done != 0;
            s2_records_enter();
            s2_sprite_centred(4, 0x27 + g_s2_track - 1);
            if (s2_race_board_open()) s2_dark_box(0, 0xb4, 0x140, 0x14);
            if (!s2_race_board_open()) { }               /* (a network game's: when all are in) */
            else if (!s2_replay_offered())
                s2_text_centred(0xb8, g_s2_gt[15], lit ? 8 : 7, lit ? 3 : 1, 2);
            else
                for (int k = 0; k < 2; k++) {
                    const int on = lit && k == g_s2_end_sel;
                    const char *t = g_s2_gt[k ? 15 : 11];
                    s2_text(k * 0xa0 + ((0xa0 - s2_text_wide(t, on ? 8 : 7, 2)) >> 1), 0xb8, t, on ? 8 : 7, on ? 3 : 1, 2);
                }
            s2_dark_box(6, (done - 1) * -5 + 0x4f, 0x138, done * 0xd + 0xe);
            s2_text(0x26, (done - 1) * -5 + 0x51, g_s2_gt[16], 7, 1, 2);
            for (int k = 0; k < nr; k++) {
                char clock[24];
                const int y = (done - 1) * -5 + 0x5f + k * 0xc;
                if (!r[k].done) continue;
                s2_clock(clock, sizeof clock, r[k].time);
                snprintf(buf, sizeof buf, "\001%c. %s        %s %s%d", '1' + k, r[k].car == s2_player() ? s2_name : s2_entry_name(r[k].car), clock, points_of[k] < 10 ? " " : "", points_of[k]);
                s2_text(0x26, y, buf, 7, 1, 2);
                hud_sprite_draw(0x71, y - 1, r[k].team * 5 + 0x2e + r[k].model);
            }
        } else {
            /* REPLAY / RACE AGAIN / EXIT in thirds, or RACE AGAIN / EXIT in halves when there
               is no replay (0x4746a) */
            const int three = s2_replay_offered(), wide = three ? 0x6a : 0xa0;
            s2_sprite_centred(4, 0x27 + g_s2_track - 1);
            s2_dark_box(0, 0xb4, 0x140, 0x14);
            if (s2_race_linked())                        /* (a network game's: EXIT alone, 0x473be) */
                s2_text_centred(0xb8, g_s2_gt[13], (int)g_s2_end_blink & 0x20 ? 8 : 7, (int)g_s2_end_blink & 0x20 ? 3 : 1, 2);
            else for (int k = 0; k < 2 + three; k++) {
                const int lit = (k == g_s2_end_sel) && ((int)g_s2_end_blink & 0x20);
                const char *t = g_s2_gt[11 + !three + k];
                s2_text(k * wide + ((wide - s2_text_wide(t, lit ? 8 : 7, 2)) >> 1), 0xb8, t, lit ? 8 : 7, lit ? 3 : 1, 2);
            }
            /*
             * The track's fifteen best times of this kind of race (0x4746a, 0x48980): the
             * race is put into them as this screen comes up (0x353b3) and its row is lit.
             * Six rows 12 apart from row 80 on a darkened band, "n. NAME      time" and the
             * car's picture (sprite 0x2e + 5 * team + model); after a second the list moves
             * up a row at a time, four rows a second, until the player's is the third.
             * (The game cuts the rows off at the band's edges as they move; here a row
             * is shown whole or not at all.)
             */
            {
#define first g_s2_end_first
#define part g_s2_end_part
                const int mine = s2_records_enter();
                const uint8_t *list = s2_records_list();
                int want = mine < 0 ? 0 : mine - 2;
                if (want < 0) want = 0; else if (want > 14) want = 10;
                if (g_s2_end_t - dt * S2_STEP_RATE < 4.0f) { first = 0; part = 0.0f; }
                s2_dark_box(0x1e, 0x4e, 0x104, 0x40);
                for (int k = first, y = (int)(80.0f - part * 12.0f); list && k < first + 6 && k < 15; k++, y += 12) {
                    float time; int team, model;
                    char name[5] = { 0 }, clock[24];
                    memcpy(&time, list + k * 4, 4); memcpy(name, list + 0x3c + k * 4, 4);
                    memcpy(&team, list + 0xb4 + k * 4, 4); memcpy(&model, list + 0xf0 + k * 4, 4);
                    if (y < 0x4f || y > 0x84) continue;
                    s2_clock(clock, sizeof clock, time);
                    snprintf(buf, sizeof buf, "\001%s%d. %s      %s", k < 9 ? " " : "", k + 1, name, clock);
                    s2_text(0x32, y, buf, k == mine ? 8 : 7, k == mine ? 3 : 1, 2);
                    if (team >= 0 && team < 4 && model >= 0 && model < 5) hud_sprite_draw(0x86, y - 1, model + team * 5 + 0x2e);   /* (every row: an untouched one is "MIL", team row & 3, model 0) */
                }
                if (first < want && g_s2_end_t >= 4.5f && (part += dt * S2_STEP_RATE * 4.0f) > 1.0f) { part = 0.0f; first++; }
#undef first
#undef part
            }
        }
        g_s2_end_t += dt * S2_STEP_RATE;                 /* (0x133050 goes on by the race's step: 4 of it are 3.6 seconds) */
        g_s2_end_blink += dt * 100.0f;
    }
    LAY_TOP();
    /* the timers the screen itself runs down (0x45882) */
    *h.message_left -= dt; if (*h.message_left < 0.0f) *h.message_left = 0.0f;
    *h.best_lap_left -= dt; if (*h.best_lap_left < 0.0f) *h.best_lap_left = 0.0f;
    if (h.wrong_way) {
        g_s2_wrong_on += dt;
        if ((int)g_s2_wrong_on & 1) s2_text_centred(0xf, g_s2_text[5], 0, 1, 2);
    }
    /* the start (0x45882's end): a sprite for each of the first four seconds */
    if (h.bend >= 0 && !(s2_race_turns() & 0x10)) s2_sprite_centred(0x32, h.bend);          /* the bend's arrow (0x454fc) */
    if (h.clock < 4.0f && !h.finished) s2_sprite_centred(0x3c, 0x42 + (int)h.clock);
}

/* THE RACE SCREEN'S STATE (engine/state.h): where the dials' needles have got to, the end's list
   and how long WRONG WAY has been shown. */
void s2_hud_state_list(os_state *io)
{
    os_state_var(io, g_s2_dial_speed); os_state_var(io, g_s2_dial_revs);
    os_state_var(io, g_s2_two_speed); os_state_var(io, g_s2_two_revs);
    os_state_var(io, g_s2_end_first); os_state_var(io, g_s2_end_part); os_state_var(io, g_s2_wrong_on);
}
