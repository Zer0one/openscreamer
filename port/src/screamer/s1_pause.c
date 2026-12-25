/*
 * s1_pause.c - Screamer's CD player and its question at the end of a race.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/keys.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/art.h"
#include "common/picture.h"
#include "common/sound.h"
#include "common/text.h"
#include "screamer/s1_menu_records.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race_order.h"
#include "engine/state.h"

int   g_dialog_sel, g_rpl_view = -1;


/*
 * THE CD PLAYER (0x21328; P in a race, not in the network game).
 *
 * A screen over the stopped, twice-darkened race: the picture CDFRONTL.PKC, a
 * row of the disc's track numbers (font 5 colour 9, 13 apart from (64, 78),
 * the chosen one blinking), and seven buttons along y 97 -- a sprite drawn
 * over the one the cursor is on, its "pressed" twin for half a second after
 * ENTER (table at 0x1f1c: x, sprite, pressed sprite):
 *     0 play: leave, and the chosen track plays     1 eject (to change the disc)
 *     2 / 3 previous / next track
 *     4 / 5 the chosen volume down / up             6 which volume: CD, FX, MU
 * For 4..6 the volume is shown: its name at (64, 69) and a bar of value /
 * 1024 strokes 3 apart from x 85, coloured in tens (0x1fa0).  The three are
 * the game's master volumes (0x1d2bc CD audio, 0x1d2b8 digital effects,
 * 0x1d2c0 MIDI music; all start at 0x6000 of 0x7fff, saved with the options).
 * While the screen is up all three fade to nothing at 16384 a second and the
 * music stops; leaving puts them back.  LEFT / RIGHT move, ENTER presses,
 * ESC leaves.
 *
 * Port: there is no disc.  The seven songs (MUSIC1..7.HMP) stand in for its
 * tracks, and since the port's music is that one stream, the CD and MU
 * volumes both act on it.  Eject does nothing.  A press of - / + is one
 * stroke of the bar (the game's is 48000 a second of key).
 */
static uint32_t born;           /* when the CD player was first shown: its cursor blinks from then */
struct cd g_cd;
int     g_song_now;

void s1_cd_open(void)
{
    memset(&g_cd, 0, sizeof g_cd);
    g_cd.on = 1; g_cd.fade = 1.0f;
    g_cd.track = (g_song_now >= 1 && g_song_now <= 7) ? g_song_now : 1;
}

static void s1_cd_close(void)
{
    g_cd.on = 0;
    cfg_save();
    volumes_apply(1.0f);
    g_song_now = g_cd.track;
    if (s1_race_order_now()->music) snd_music("build/dec/MUSIC", g_song_now);
}

void s1_cd_key(int key)
{
    static int *const vol[3] = { &g_cfg.vol_cd, &g_cfg.vol_fx, &g_cfg.vol_mu };
    if (key == OS_KEY_LEFT && g_cd.sel > 0)  { g_cd.sel--; g_cd.press = 0.0f; }
    if (key == OS_KEY_RIGHT && g_cd.sel < 6) { g_cd.sel++; g_cd.press = 0.0f; }
    if (key == OS_KEY_ESCAPE || key == OS_KEY_PAUSE) { s1_cd_close(); return; }      /* (PAUSE: START, out of it again) */
    if (key != OS_KEY_RETURN && key != OS_KEY_KP_ENTER) return;
    g_cd.press = 0.01f;
    switch (g_cd.sel) {
    case 0: s1_cd_close(); break;
    case 2: if (g_cd.track > 1) g_cd.track--; break;
    case 3: if (g_cd.track < 7) g_cd.track++; break;
    case 4: *vol[g_cd.chan] -= 1024; if (*vol[g_cd.chan] < 0) *vol[g_cd.chan] = 0; break;
    case 5: *vol[g_cd.chan] += 1024; if (*vol[g_cd.chan] > 0x7fff) *vol[g_cd.chan] = 0x7fff; break;
    case 6: g_cd.chan = (g_cd.chan + 1) % 3; break;
    default: break;
    }
}

void s1_cd_draw(float dt)
{
    static const int button[7][3] = { { 59, 7, 11 }, { 83, 8, 12 }, { 113, 9, 13 }, { 137, 10, 14 },
                                      { 167, 57, 59 }, { 167, 58, 60 }, { 217, 61, 62 } };
    static const char *name[3] = { "CD", "FX", "MU" };
    static const int *const vol[3] = { &g_cfg.vol_cd, &g_cfg.vol_fx, &g_cfg.vol_mu };
    static const int bar_colour[4] = { 22, 214, 208, 208 };
    if (!born) born = (uint32_t)host_ms();
    /* the race's sound dies away (0xd11: 16384 a second of 0x6000) and the music stops */
    if (g_cd.fade > 0.0f) {
        g_cd.fade -= dt * (16384.0f / 24576.0f);
        if (g_cd.fade <= 0.0f) { g_cd.fade = 0.0f; snd_music("build/dec/MUSIC", 0); }
        volumes_apply(g_cd.fade);
    }
    g_oy = 0;
    s1_champ_darken(0, 0, 320, FB_H / SY);
    s1_champ_darken(0, 0, 320, FB_H / SY);
    LAY_MID();
    if (g_have_cdfront) pkc_draw(g_cdfront);
    char buf[8];
    int blink = (((uint32_t)host_ms() - born) / 320) & 1;
    for (int i = 0; i < 7; i++) {
        if (i + 1 == g_cd.track && blink) continue;
        snprintf(buf, sizeof buf, "%d", i + 2);          /* (the disc's track 1 is the game itself) */
        hud_text(0x40 + 13 * i, 0x4e, buf, 5, 9, 1);
    }
    if (g_cd.press != 0.0f) { g_cd.press += dt; if (g_cd.press > 0.5f) g_cd.press = 0.0f; }
    hud_sprite_draw(button[g_cd.sel][0], 0x61, button[g_cd.sel][g_cd.press != 0.0f ? 2 : 1]);
    if (g_cd.sel >= 4) {                                         /* 0x23dac */
        hud_text(0x40, 0x45, name[g_cd.chan], 5, 3, 1);
        for (int i = 0; i < *vol[g_cd.chan] / 1024; i++)
            for (int y = 0x45 * SY + g_oy; y <= 0x4a * SY + SY - 1 + g_oy; y++)
                for (int x = (0x55 + i * 3) * g_s; x < (0x55 + i * 3) * g_s + g_s; x++)
                    if (x < FB_W && y < FB_H) fb[y * FB_W + x] = (uint8_t)bar_colour[(i / 10) & 3];
    }
}

/* 0x219d0: the picture darkened three times, the question, YES and NO */
void s1_dialog_draw(int tick)
{
    {   /* (three times the game's table of three quarters) */
        const uint8_t *const d = pal_darker(0.75f);
        for (int i = 0; i < FB_W * FB_H; i++) fb[i] = os_pixel_darken(os_pixel_darken(os_pixel_darken(fb[i], 0.75f, d), 0.75f, d), 0.75f, d);
    }
    int blink = tick & 0x10;
    hud_text_centred(0x34, g_text[19], 0, 2);
    hud_text_centred(0x5c, g_text[20], 0, (g_dialog_sel == 0 && blink) ? 2 : 0xe);
    hud_text_centred(0x7a, g_text[21], 0, (g_dialog_sel == 1 && blink) ? 2 : 0xe);
}

/* THE PAUSE'S AND THE CD PLAYER'S STATE (engine/state.h) */
void s1_pause_state_list(os_state *io)
{
    os_state_var(io, g_dialog_sel); os_state_var(io, g_rpl_view);
    os_state_var(io, g_cd); os_state_var(io, g_song_now); os_state_var(io, born);
}
