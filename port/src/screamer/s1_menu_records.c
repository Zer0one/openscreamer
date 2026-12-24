/*
 * s1_menu_records.c - the pages with lists.  Records, the name, the championship's standings.
 */

#include <stdint.h>
#include <stdio.h>

#include "engine/render_format.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_records.h"
#include "screamer/s1_save.h"
#include "screamer/s1_save_champ.h"

/* 0x2d348: a track's records, over the track's loading picture (0x2c897: "load%d%c.pcx") */
void s1_records_draw(const uint8_t *bg, int track, int sel)
{
    const s1_track_records *r = &g_save.t[track];
    char buf[64];
    pic_put(bg, 0);
    s1_champ_darken(0x30, 0x24, 0xe2, 0xa0);
    s1_champ_darken(0x30, 0x24, 0xe2, 0xa0);
    hud_text_centred(2, g_menu_text[31 + track], 3, 0);
    hud_text_centred(0x28, g_menu_text[42], 0, 0);
    hud_text_centred(0x78, g_menu_text[43], 0, 0);
    for (int i = 0; i < 5; i++) {
        float t = r->total[i];
        snprintf(buf, sizeof buf, "\x01%d. %3s %02d.%02d.%02d %c", i + 1, r->total_name[i],
                 (int)t / 60, (int)t % 60, (int)((t - (float)(int)t) * 100.0f), r->rpl[i] ? 'R' : ' ');
        hud_text_centred(0x3c + 10 * i, buf, 1, sel == i);
        t = r->lap[i];
        snprintf(buf, sizeof buf, "\x01%d. %3s %02d.%02d.%02d  ", i + 1, r->lap_name[i],
                 (int)t / 60, (int)t % 60, (int)((t - (float)(int)t) * 100.0f));
        hud_text_centred(0x8c + 10 * i, buf, 1, 0);
    }
}

/* 0x2e4f8: ENTER YOUR NAME, the three letters and a dash under the one being set */
void s1_name_draw(const uint8_t *bg, int pos)
{
    char buf[16];
    if (bg) pic_put(bg, 0);
    hud_text_centred(2, g_menu_text[46], 3, 2);
    snprintf(buf, sizeof buf, "\x01%s", g_save.name);
    hud_text(0x83, 0x4c, buf, 2, 2, 1);
    hud_text(0x83 + pos * 0x15, 0x58, "\x01-", 2, 2, 1);
}

void s1_champ_darken(int x0, int y0, int w, int h)           /* 0x25cc8: to 75% */
{
    x0 *= g_s; y0 = y0 * SY + g_oy; w *= g_s; h *= SY;
    for (int y = y0; y < y0 + h && y < FB_H; y++)
        for (int x = x0; x < x0 + w && x < FB_W; x++) {
            fb[y * FB_W + x] = os_pixel_darken(fb[y * FB_W + x], 0.75f, pal_darker(0.75f));
        }
}

static const char *s1_champ_line(int block, int line)
{
    if (block < 0 || block >= g_champ_blocks) return "";
    int at = g_champ_block[block] + line;
    return at < g_champ_block[block + 1] - 1 ? g_champ_text[at] : "";
}

void s1_champ_draw(const uint8_t *bg, int tick)
{
    s1_champ_stage st = s1_champ_stage_at(g_ch.stage);
    char buf[64];
    pic_put(bg, 0);
    if (st.kind == 3) {                                           /* 0x2ce58 */
        s1_champ_darken(0x10, 0x24, 0x120, 0x88);
        s1_champ_darken(0x10, 0x24, 0x120, 0x88);
        hud_text_centred(2, s1_champ_line(st.text, 0), 2, 2);
        hud_text(0x1c, 0x30, s1_champ_line(1, 0), 0, 0xf, 1);
        hud_text(0x58, 0x30, s1_champ_line(0, 0), 0, 0xf, 1);
        hud_text(0xaa, 0x30, s1_champ_line(2, 0), 0, 0xf, 1);
        hud_text(0xf6, 0x30, s1_champ_line(3, 0), 0, 0xf, 1);
        int y = 0x3e;
        for (int i = 0; i < 6; i++, y += 0xe) {
            snprintf(buf, sizeof buf, "-%d-", i + 1);
            hud_text(0x26, y, buf, 0, 0xf, 1);
            if (g_ch.pos[i] == -1) {
                hud_text(0x58, y, "\x01-", 0, 0xf, 1);
                hud_text(0x8c, y, "\x01--.--.--", 0, 0xf, 1);
                hud_text(0x10a, y, "\x01-", 0, 0xf, 1);
            } else if (g_ch.failed == 1 && st.race == i) {
                hud_text(0x58, y, "\x01" "10", 0, 0xf, 1);
                hud_text(0x8c, y, "\x01" "00.00.00", 0, 0xf, 1);
                hud_text(0x10a, y, "\x01" "0", 0, 0xf, 1);
            } else {
                float t = g_ch.time[i];
                snprintf(buf, sizeof buf, "\x01%d", g_ch.pos[i]);
                hud_text(0x58, y, buf, 0, 0xf, 1);
                snprintf(buf, sizeof buf, "\x01%02d.%02d.%02d", (int)t / 60, (int)t % 60, (int)((t - (float)(int)t) * 100.0f));
                hud_text(0x8c, y, buf, 0, 0xf, 1);
                snprintf(buf, sizeof buf, "\x01%d", g_ch.pts[i]);
                hud_text(0x10a, y, buf, 0, 0xf, 1);
            }
        }
        y += 4;
        snprintf(buf, sizeof buf, "%s:\x01%02d", s1_champ_line(5, 0), s1_champ_total());
        hud_text(0x114 - hud_text(0, 0, buf, 0, 0xf, 0), y, buf, 0, 0xf, 1);
        y += 0x18;
        snprintf(buf, sizeof buf, "%s:%d", s1_champ_line(4, 0), st.need);
        hud_text((320 - hud_text(0, 0, buf, 0, 0xf, 0)) / 2, y, buf, 0, 0xf, 1);
    } else {
        int y = 0x20, n = g_champ_block[st.text + 1] - 1 - g_champ_block[st.text];
        for (int i = 0; i < n; i++, y += g_font[st.font].height)
            hud_text_centred(y, s1_champ_line(st.text, i), st.font, 2);
    }
    if ((tick & 0x7f) < 0x48) hud_text_centred(0xbe, g_menu_text[56], 0, 2);
}
