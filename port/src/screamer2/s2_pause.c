/*
 * s2_pause.c - Screamer 2's pause screen, with its CD player.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/keys.h"
#include "engine/render_format.h"
#include "engine/state.h"
#include "host/host.h"
#include "common/picture.h"
#include "common/sound.h"
#include "common/text.h"
#include "host/music_disc.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_pause.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_sim.h"
#include "common/instruments.h"

/*
 * THE RACE'S PAUSE SCREEN (0x49f8e; ESC in a race while the player's car has not finished --
 * not in the attract race, nor in a replay: 0x2d7c0).  The items are GAME.TXT's RESUME,
 * RESTART (not in the championship), CD PLAYER (when there is a drive: here, when there is a
 * song file) and EXIT; n of them centred at y 0x66 - 11 n + 22 i (font 0 colour 1, spaced 2)
 * over the race's picture, standing, darkened (0x51698), and a box of it darkened again over
 * them (0x50, 0x5e - 11 n, 0xa0, 22 n + 12); the chosen one is drawn over that box, or under it
 * while bit 0x20 of the hundredths' clock is set.  UP / DOWN round, ENTER, ESC = RESUME.  The
 * effects die away at 32767 a second while it is up.  RESTART: the race again (0x11f0a8 |= 1);
 * EXIT: the race over (|= 3); CD PLAYER (0x49aaf), then the race goes on.
 *
 * THE CD PLAYER (0x49aaf): the picture darkened twice more, sprite 10 at (0x1c, 0x28); the
 * disc's tracks "\3%d" 13 apart from (0x40, 0x4e), the tenth and on 7 lower from the start
 * again (font 5 colour 4, spaced 2), the one chosen blinking; seven buttons, the one under the
 * cursor drawn at (x, 0x61) -- for 0.2 s after ENTER its pressed sprite (0x113480: x, pressed,
 * plain); LEFT / RIGHT; ENTER: 0 play / pause, 1 eject (below), 2 / 3 the track before /
 * after (playing on if it was playing, else only chosen), 4 / 5 the chosen volume down / up by
 * 480 a hundredth of the picture's time, 6 which volume, CD (0x130d5c) or FX (0x130d58); for 4..6 its
 * name at (0x40, 0x45) (font 5 colour 2) and a stroke of colour 66 / 33 / 12 every 1024, 3
 * apart from x 0x55, y 0x45..0x4a.  A key held acts again at the keyboard's pace.  ESC leaves it.
 *
 * EJECT (0x4d3c4, 0x4d444) opens the tray, which stops the song and takes the numbers away; pressed
 * again it closes it.  The drive is asked at every picture, and when it can read the disc its tracks are
 * listed, the first one is chosen, and PLAY plays it; until then PLAY and the track buttons do nothing.  The
 * game has no words for any of it.  Here the drive is host/music_disc.h's: once the tray is open the player
 * picks a disc image, and the tray closes on it.
 */
struct s2_pz g_s2_pz;

/* the tracks of the disc in the drive; none: no number is drawn */
static void s2_tracks_read(void)
{
    g_s2_pz.first = g_s2_pz.last = 0;
    if (!cd_audio_tracks(&g_s2_pz.first, &g_s2_pz.last)) { g_s2_pz.first = 1; g_s2_pz.last = 0; }
}

static void s2_eject(void)
{
    snd_cd_song(0, 0);                      /* (0x4d98e: no song is asked for any more, until PLAY or the next race's) */
    os_drive_eject();
    snd_cd_changed();                       /* (the change is this screen's own: nobody else is told) */
    s2_tracks_read();
    g_s2_pz.track = g_s2_pz.last ? g_s2_pz.first : 0;
}

/* the disc was changed by other means than this screen: the song the game wants, from its start */
void s2_music_changed(void)
{
    if (!snd_cd_track() && snd_cd_asked()) snd_cd_song(snd_cd_asked(), 1);
    if (!g_s2_pz.on) return;
    s2_tracks_read();
    g_s2_pz.track = snd_cd_track() ? snd_cd_track() : g_s2_pz.last ? g_s2_pz.first : 0;
}

void s2_pause_open(void)
{
    const int chosen=g_s2_pz.track;
    memset(&g_s2_pz,0,sizeof g_s2_pz);
    s2_tracks_read();
    /* (the track chosen last, brought within the disc that is there: 0x49b48.  With no song playing the buttons act on it) */
    if (g_s2_pz.last) g_s2_pz.track=chosen<g_s2_pz.first ? g_s2_pz.first : chosen>g_s2_pz.last ? g_s2_pz.last : chosen;
    const int has[4]={1,!(s2_mode & 2),1,1};        /* (the CD player where there is a drive: always, a disc may be put in) */
    for (int i=0;i<4;i++) if(has[i]) g_s2_pz.item[g_s2_pz.n++]=i;
    g_s2_pz.on=1;
}

static void s2_pause_line(int x0, int y0, int y1, int colour)
{
    int low = y0 * SY, high = (y1 + 1) * SY;
    if (g_rally_glide_hud) { low = glide_hud_y(low); high = glide_hud_y(high); }
    for (int y = low + g_oy; y < high + g_oy && y < FB_H; y++)
        for (int x = x0 * g_s; x < x0 * g_s + g_s && x < FB_W; x++) fb[y * FB_W + x] = (uint8_t)colour;
}

/* a make code in the CD player */
static void s2_cd_act(int k)
{
    if (k == OS_KEY_LEFT && g_s2_pz.cd_sel > 0) { g_s2_pz.cd_sel--; g_s2_pz.pressed = 0.0f; }
    if (k == OS_KEY_RIGHT && g_s2_pz.cd_sel < 6) { g_s2_pz.cd_sel++; g_s2_pz.pressed = 0.0f; }
    if (k != OS_KEY_RETURN && k != OS_KEY_KP_ENTER) return;
    g_s2_pz.pressed = g_s2_pz.clock + 0x14;
    const int playing = snd_cd_track() && !snd_cd_paused();
    switch (g_s2_pz.cd_sel) {
    case 0:
        if (playing) snd_cd_pause(1);
        else if (snd_cd_track() == g_s2_pz.track && snd_cd_paused()) snd_cd_pause(0);
        else if (g_s2_pz.track && snd_cd(g_s2_pz.track, 1) && !snd_cd_asked()) snd_cd_ask(2, 1);
        break;
    case 1: s2_eject(); break;
    case 2: case 3: {
        const int t = g_s2_pz.track + (g_s2_pz.cd_sel == 2 ? -1 : 1);
        if (!g_s2_pz.track || t < g_s2_pz.first || t > g_s2_pz.last) break;
        g_s2_pz.track = t;
        if (playing) snd_cd(t, 1); else snd_cd(0, 0);
        break;
    }
    case 4: case 5:
        s2_volume_set(g_s2_pz.chan, s2_volume(g_s2_pz.chan) + (g_s2_pz.cd_sel == 4 ? -480 : 480) * (g_s2_pz.dt < 0.01f ? 1 : (int)(g_s2_pz.dt * 100.0f + 0.5f)));
        if (g_s2_pz.chan == 0) s2_cd_volume();
        break;
    case 6: g_s2_pz.chan ^= 1; break;
    }
}

void s2_pause_draw(float dt)
{
    static const int button[7][3] = { { 59, 15, 11 }, { 83, 16, 12 }, { 113, 17, 13 }, { 137, 18, 14 }, { 167, 22, 20 }, { 167, 23, 21 }, { 217, 25, 24 } };
    static const char *name[2] = { "CD", "FX" };
    static const int bar[4] = { 66, 33, 12, 12 };
    char buf[16];
    g_s2_pz.clock += dt * 100.0f;
    if (!g_s2_pz.cd) s2_sound_pause(dt, 1);
    const int blink = ((int)g_s2_pz.clock & 0x20) != 0, n = g_s2_pz.n;
    g_oy = 0;
    s2_dark_box(0, 0, 320, FB_H / SY);
    if (g_s2_pz.cd) s2_dark_box(0, 0, 320, FB_H / SY);       /* (the CD player has the screen to itself, twice as dark) */
    else {
        const int label=34;
        for(int i=0;i<n;i++)
            if(i!=g_s2_pz.sel || blink)s2_text_centred(i*22-n*11+102,g_s2_gt[label+g_s2_pz.item[i]],0,1,2);
        s2_dark_box(80,94-n*11,160,n*22+12);
        if(!blink)s2_text_centred(g_s2_pz.sel*22-n*11+102,g_s2_gt[label+g_s2_pz.item[g_s2_pz.sel]],0,1,2);
    }
    if (!g_s2_pz.cd) return;
    g_s2_pz.dt = dt;
    const int again = held_key_due(&g_s2_pz.held, dt);
    if (again) s2_cd_act(again);
    os_drive_pick();
    hud_sprite_draw(0x1c, 0x28, 10);
    const int now = snd_cd_track() ? snd_cd_track() : g_s2_pz.track;
    if (now) g_s2_pz.track = now;
    for (int k = 0, x = 0, y = 0; k <= g_s2_pz.last - g_s2_pz.first; k++, x += 0xd) {
        if (k == 10 && y == 0) { y = 7; x = 0; }
        if (k + g_s2_pz.first == g_s2_pz.track && !blink) continue;
        snprintf(buf, sizeof buf, "\3%d", k + g_s2_pz.first);
        s2_text(x + 0x40, y + 0x4e, buf, 5, 4, 2);
    }
    const int sel = g_s2_pz.cd_sel;
    hud_sprite_draw(button[sel][0], 0x61, (g_s2_pz.pressed > g_s2_pz.clock ? button[sel][1] : button[sel][2]));
    if (sel > 3) {
        s2_text(0x40, 0x45, name[g_s2_pz.chan], 5, 2, 2);
        for (int k = 0; k < s2_volume(g_s2_pz.chan) / 1024; k++) s2_pause_line(k * 3 + 0x55, 0x45, 0x4a, bar[(k / 10) & 3]);
    }
}

static void s2_pause_close(int pick)
{
    g_s2_pz.on = 0;
    s2_sound_pause(0.0f, 0);
    if (pick == 1) s2_race_again();                    /* RESTART */
}

/* a key on the pause screen: 1 = the race is to end (EXIT) */
int s2_pause_key(int k)
{
    if (k == OS_KEY_PAUSE) { g_s2_pz.cd = 0; s2_pause_close(0); return 0; }      /* (START: resume, wherever the cursor is) */
    if (g_s2_pz.cd) {
        if (k == OS_KEY_ESCAPE) { g_s2_pz.cd = 0; s2_pause_close(0); return 0; }
        held_key_down(&g_s2_pz.held, k);
        s2_cd_act(k);
        return 0;
    }
    const int n = g_s2_pz.n;
    if (k == OS_KEY_ESCAPE) { s2_pause_close(0); return 0; }
    if (k == OS_KEY_UP) g_s2_pz.sel = (g_s2_pz.sel + n - 1) % n;
    if (k == OS_KEY_DOWN) g_s2_pz.sel = (g_s2_pz.sel + 1) % n;
    if (k == OS_KEY_RETURN || k == OS_KEY_KP_ENTER) {
        const int pick = g_s2_pz.item[g_s2_pz.sel];
        if (pick == 2) { g_s2_pz.cd = 1; g_s2_pz.cd_sel = 0; g_s2_pz.clock = 0.0f; return 0; }
        s2_pause_close(pick);
        return pick == 3 || pick == 1;
    }
    return 0;
}

/* THE PAUSE SCREEN'S STATE (engine/state.h) */
void s2_pause_state_list(os_state *io)
{
    os_state_var(io, g_s2_pz);
}
