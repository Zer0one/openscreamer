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
#include "host/music_disc.h"
#include "screamer/s1_menu_records.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_sound.h"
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
 * The disc's tracks listed are those it has, from its first track of sound to its last (0x216f3;
 * ten a row, a second row 7 lower): the chosen one is the track that plays (0x16636), or the
 * first when none does.  When the CD volume has faded to nothing the drive is stopped where it
 * is (0x2145d), and the card's song when the MU volume has (0x21497).  On leaving (0x21982), with
 * MUSIC on, the chosen track plays from its start if previous, next or eject was pressed, and
 * else the drive goes on from where it stopped (0x26498) -- by a flag the game only ever clears
 * (EBP+0x4a: its first value is whatever the stack held), read here as it was meant.
 *
 * Port: with the disc's tracks for music (s1_music) the screen is the game's: the tracks that are
 * there, the CD volume theirs alone.  With the sound card's songs the seven songs (MUSIC1..7.HMP)
 * stand in for the tracks 2 to 8, the CD and MU volumes both act on that one stream, and leaving
 * plays the chosen song from its start.
 *
 * NO DISC, AND EJECT (0x2162b .. 0x21832; the drive is asked at every picture, 0x25e90).  Without a track
 * to list, GAME.TXT's NO DISK stands in the numbers' place (font 5 colour 3 at (64, 70)) while the cursor
 * is on one of the first four buttons -- the volume's bar is there on the others -- and PLAY does nothing.
 * Eject lets the drive's door go and asks for the disc to be taken out by hand (PLEASE EJECT DISK, above
 * the numbers and over the volume's bar if the cursor goes there: no call of the program opens a tray);
 * with the disc out it asks for one (PLEASE INSERT DISK), and until one can be read only ESC is.  Then the
 * new disc's tracks are listed, the first is chosen, and is played from its start as the screen is left.
 *
 * Port: the drive is host/music_disc.h's, and the button opens it: PLEASE EJECT DISK stands there for as
 * long as the drawer takes to open.  While the game asks for a disc, ENTER on eject is read too: it closes
 * the drawer, on the game's own disc.
 *
 * A HELD KEY goes on by the keyboard's own repeat (common/held_key.h).  So LEFT, RIGHT and ENTER do here,
 * from the keyboard and the controller alike, and each act of - / + is 48000 a second of the
 * picture's time.
 */
static uint32_t born;           /* when the CD player was first shown: its cursor blinks from then */
struct cd g_cd;
int     g_song_now;

/* the songs the screen lists */
static void cd_list(void)
{
    g_cd.first = 1; g_cd.last = 7;
    if (os_drive_doing() != OS_DRIVE_READY) { g_cd.first = 0; g_cd.last = -1; }     /* (0x2142b: no number; the next disc's first is chosen) */
    else if (g_music_disc) {
        int first = 0, last = 0;
        if (s1_music_tracks(&first, &last)) { g_cd.first = first - 1; g_cd.last = last - 1; }
        else { g_cd.first = 0; g_cd.last = -1; }
    }
}

/* eject was pressed here.  1: the disc is still in; 2: it is out, and no other can be read yet (EBP+0x3e) */
static int cd_waits(void)
{
    const int doing = os_drive_doing();
    return !g_cd.waiting || doing == OS_DRIVE_READY ? 0 : doing == OS_DRIVE_OPENING ? 1 : 2;
}

/* another disc in the drive, or the tray open: which of the two ways the music goes now, and its songs */
void s1_cd_disc(void)
{
    if (cd_waits() == 1) return;
    if (os_drive_doing() == OS_DRIVE_READY) { g_music_disc = s1_music_disc(); g_cd.waiting = 0; }
    cd_list();
    if (g_cd.track > g_cd.last) g_cd.track = g_cd.last;
    if (g_cd.track < g_cd.first) g_cd.track = g_cd.first;
    g_cd.changed = 1;
}

void s1_cd_open(void)
{
    memset(&g_cd, 0, sizeof g_cd);
    g_cd.on = 1; g_cd.fade = 1.0f; g_cd.dt = 0.02f;
    cd_list();
    g_cd.track = (g_song_now >= g_cd.first && g_song_now <= g_cd.last) ? g_song_now : g_cd.first;
    g_cd.changed = g_cd.track != g_song_now;
}

static void s1_cd_close(void)
{
    g_cd.on = 0;
    cfg_save();
    volumes_apply(1.0f);
    if (g_cd.last >= g_cd.first) g_song_now = g_cd.track;       /* (no track to choose: the song stays what it is) */
    if (s1_race_order_now()->music) {
        if (g_music_disc && !g_cd.changed && snd_cd_track()) snd_cd_pause(0);   /* (0x26498: on from where it stopped) */
        else if (g_music_disc && s1_music_disc()) s1_music_track(g_song_now + 1);
        else if (g_music_disc) s1_music(s1_music_wished());     /* (no longer the disc: the card's, the song the game asked for) */
        else s1_music(g_song_now);
    }
    volumes_apply(1.0f);                        /* (the other way's volumes, where the choice was changed meanwhile) */
}

static void s1_cd_act(int key)
{
    static int *const vol[3] = { &g_cfg.vol_cd, &g_cfg.vol_fx, &g_cfg.vol_mu };
    if (cd_waits() == 2 && !((key == OS_KEY_RETURN || key == OS_KEY_KP_ENTER) && g_cd.sel == 1)) return;       /* (0x21450, 0x2147b, 0x214be) */
    if (key == OS_KEY_LEFT && g_cd.sel > 0)  { g_cd.sel--; g_cd.press = 0.0f; }
    if (key == OS_KEY_RIGHT && g_cd.sel < 6) { g_cd.sel++; g_cd.press = 0.0f; }
    if (key != OS_KEY_RETURN && key != OS_KEY_KP_ENTER) return;
    const int stroke = (int)(48000.0f * (g_cd.dt < 0.01f ? 0.01f : g_cd.dt));
    g_cd.press = 0.01f;
    switch (g_cd.sel) {
    case 0: if (g_cd.last >= g_cd.first) s1_cd_close(); break;           /* (0x21514) */
    case 1:
        if (cd_waits() == 1) break;
        if (g_music_disc) snd_cd(0, 0);
        os_drive_eject();
        g_cd.waiting = 1;
        snd_cd_changed();                       /* (the change is this screen's own: nobody else is told) */
        s1_cd_disc();
        break;
    case 2: if (g_cd.track > g_cd.first) { g_cd.track--; g_cd.changed = 1; } break;
    case 3: if (g_cd.track < g_cd.last) { g_cd.track++; g_cd.changed = 1; } break;
    case 4: *vol[g_cd.chan] -= stroke; if (*vol[g_cd.chan] < 0) *vol[g_cd.chan] = 0; break;
    case 5: *vol[g_cd.chan] += stroke; if (*vol[g_cd.chan] > 0x7fff) *vol[g_cd.chan] = 0x7fff; break;
    case 6: g_cd.chan = (g_cd.chan + 1) % 3; break;
    default: break;
    }
}

void s1_cd_key(int key)
{
    if (key == OS_KEY_ESCAPE || key == OS_KEY_PAUSE || key == 'p') { s1_cd_close(); return; }      /* (PAUSE: START, out of it again) */
    held_key_down(&g_cd.held, key);
    s1_cd_act(key);
}

void s1_cd_draw(float dt)
{
    static const int button[7][3] = { { 59, 7, 11 }, { 83, 8, 12 }, { 113, 9, 13 }, { 137, 10, 14 },
                                      { 167, 57, 59 }, { 167, 58, 60 }, { 217, 61, 62 } };
    static const char *name[3] = { "CD", "FX", "MU" };
    static const int *const vol[3] = { &g_cfg.vol_cd, &g_cfg.vol_fx, &g_cfg.vol_mu };
    static const int bar_colour[4] = { 22, 214, 208, 208 };
    if (!born) born = (uint32_t)host_ms();
    g_cd.dt = dt;
    const int again = held_key_due(&g_cd.held, dt);
    if (again) s1_cd_act(again);
    if (getenv("OS_MENULOG"))                   /* a test: the player as each picture shows it */
        printf("cd %u button %d of %d track %d volumes %d %d %d press %.2f\n", (unsigned)host_ms(), g_cd.sel, g_cd.chan, g_cd.track, g_cfg.vol_cd, g_cfg.vol_fx, g_cfg.vol_mu, g_cd.press);
    /* the race's sound dies away (0xd11: 16384 a second of 0x6000) and the music stops */
    if (g_cd.fade > 0.0f) {
        g_cd.fade -= dt * (16384.0f / 24576.0f);
        if (g_cd.fade <= 0.0f) {
            g_cd.fade = 0.0f;
            if (g_music_disc) snd_cd_pause(1);                  /* (the drive stopped where it is) */
            else snd_music("build/dec/MUSIC", 0);
        }
        volumes_apply(g_cd.fade);
    }
    const int waits = cd_waits();
    if (waits == 2 && g_cd.last >= g_cd.first) s1_cd_disc();    /* (the disc is out now) */
    g_oy = 0;
    s1_champ_darken(0, 0, 320, FB_H / SY);
    s1_champ_darken(0, 0, 320, FB_H / SY);
    LAY_MID();
    if (g_have_cdfront) pkc_draw(g_cdfront);
    char buf[8];
    int blink = (((uint32_t)host_ms() - born) / 320) & 1;
    for (int i = 0; g_cd.first + i <= g_cd.last; i++) {
        if (g_cd.first + i == g_cd.track && blink) continue;
        snprintf(buf, sizeof buf, "%d", g_cd.first + i + 1);     /* (the disc's track 1 is the game itself) */
        hud_text(0x40 + 13 * (i % 10), 0x4e + 7 * (i / 10), buf, 5, 9, 1);       /* (0x21715: the eleventh begins a second row) */
    }
    os_drive_pick();
    if (waits == 1) hud_text(0x40, 0x46, g_text[17], 5, 3, 1);
    else if (g_cd.last < g_cd.first && g_cd.sel < 4) hud_text(0x40, 0x46, g_text[waits ? 18 : 16], 5, 3, 1);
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
