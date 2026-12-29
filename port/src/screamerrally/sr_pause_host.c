#include <stdint.h>
#include <stdio.h>

#include "engine/keys.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "host/music_disc.h"
#include "common/picture.h"
#include "common/sound.h"
#include "common/text.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_pause.h"
#include "screamerrally/sr_pause_host.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_save_host.h"

void sr_pause_begin(sr_pause_screen *screen, int championship, uint32_t ticks)
{
    rally_cd_toc toc=sr_ui->cd_toc;
    int selected = snd_cd_track();
    if (!selected) selected = screen->track;
    int tray_open = sr_ui->cd_tray_open;
    *screen = (sr_pause_screen){.active=1, .first_track=toc.first,.last_track=toc.last,
                                   .track=selected, .tray_open=tray_open, .opened=ticks};
    sr_pause_list(&screen->menu, championship, toc.enabled);
}

/* a make code in the CD player */
static void sr_player_key(sr_pause_screen *s, int key, uint32_t ticks, int volumes[2])
{
    if (key == OS_KEY_LEFT || key == OS_KEY_RIGHT) {
        int button = s->button + (key == OS_KEY_RIGHT ? 1 : -1);
        if (button >= 0 && button <= 6) {
            s->button = button;
            s->pressed = 0;
        }
    }
    if (key != OS_KEY_RETURN && key != OS_KEY_KP_ENTER) return;
    s->pressed_at = ticks;
    s->pressed = 1;
    int playing = snd_cd_track() && !snd_cd_paused();
    switch (s->button) {
    case 0:
        if (!s->tray_open) {
            if (playing) snd_cd_pause(1);
            else if (snd_cd_track()==s->track && snd_cd_paused()) snd_cd_pause(0);
            else if (sr_cd_request(s->track,1) && !snd_cd_asked()) snd_cd_ask(2,1);
        }
        break;
    case 1: {
        /* The tray opens, and once it is open the player picks the disc to put in (host/music_disc.h); pressed
         * again it closes. A disc without audio leaves it open, as in the original. */
        sr_cd_song(0,0);                        /* (0x404f7: no song is asked for any more, until PLAY or the next race's) */
        os_drive_eject();
        snd_cd_changed();                       /* (the change is this screen's own: nobody else is told) */
        rally_cd_toc disc=cd_audio_rally_toc(sr_ui->cd_toc);
        sr_ui->cd_toc=disc;
        s->first_track=disc.first;
        s->last_track=disc.last;
        s->tray_open=disc.status==RALLY_CD_DATA_ONLY || disc.status==RALLY_CD_ABSENT;
        if (!s->tray_open) s->track=s->first_track;
        sr_ui->cd_tray_open=s->tray_open;
        break;
    }
    case 2: case 3: {
        int track = s->track + (s->button==2 ? -1 : 1);
        if (!s->tray_open && track>=s->first_track && track<=s->last_track) {
            s->track = track;
            sr_cd_request(playing ? track : 0,playing);
        }
        break;
    }
    case 4: case 5: {
        /* One make code (including the held key's) consumes this frame's
         * 100 Hz delta. Further frames without a make leave the gain alone. */
        uint32_t elapsed = ticks - s->last_tick;
        int change = 480 * (int)(elapsed > 69 ? 69 : elapsed);
        int value = volumes[s->channel] + (s->button == 5 ? change : -change);
        volumes[s->channel] = value < 0 ? 0 : value > 32767 ? 32767 : value;
        if (!s->channel) sr_cd_volume(volumes[0]);
        s->last_tick = ticks;
        break;
    }
    case 6:
        s->channel ^= 1;
        break;
    }
}

int sr_pause_input(sr_pause_screen *s, int key, uint32_t ticks, int volumes[2])
{
    int enter = key == OS_KEY_RETURN || key == OS_KEY_KP_ENTER;
    int escape = key == OS_KEY_ESCAPE || key == OS_KEY_PAUSE || key == OS_KEY_SPACE;
    if (!s->player) {
        int action = sr_pause_select(&s->menu, (key==OS_KEY_DOWN)-(key==OS_KEY_UP), enter, escape);
        if (action == SR_CD_PLAYER) {
            s->player = 1;
            s->opened = ticks;
            s->last_tick = ticks;
            if (!s->tray_open && s->track < s->first_track) s->track = s->first_track;
            if (!s->tray_open && s->track > s->last_track) s->track = s->last_track;
            return SR_STAY_PAUSED;
        }
        if (action != SR_STAY_PAUSED) s->active = 0;
        return action;
    }
    if (escape) {
        s->active = 0;
        return SR_RESUME;
    }
    held_key_down(&s->held, key);
    sr_player_key(s, key, ticks, volumes);
    return SR_STAY_PAUSED;
}

void sr_pause_held(sr_pause_screen *s, uint32_t ticks, int volumes[2])
{
    /* (the disc was changed by other means than the player's own button: sr_cd_changed) */
    const rally_cd_toc *disc = &sr_ui->cd_toc;
    if (s->tray_open != sr_ui->cd_tray_open || s->first_track != disc->first || s->last_track != disc->last) {
        s->tray_open = sr_ui->cd_tray_open;
        s->first_track = disc->first;
        s->last_track = disc->last;
        s->track = snd_cd_track() ? snd_cd_track() : disc->first;
    } else if (snd_cd_track()) s->track = snd_cd_track();
    if (s->player) os_drive_pick();
    const int again = s->player ? held_key_due(&s->held, (float)(ticks - s->last_tick) * .01f) : 0;
    if (again) sr_player_key(s, again, ticks, volumes);
}

/* A bar is one pixel wide in every edition. The RGB565 programs use plain
 * green, yellow and red; the indexed ones take three palette colours. */
static void sr_pause_bar(int x,int y0,int y1,int part)
{
    static const uint8_t indexed[4]={66,33,12,12};
    static const uint16_t direct[4]={0x07e0,0xffe0,0xf800,0xf800};
    const os_pixel colour=os_highcolor()?os_pixel565(direct[part]):indexed[part];
    int low=y0*g_s,high=(y1+1)*g_s;
    x*=g_s;
    if(g_rally_glide_hud){
        /* A Glide line leaves its last point out and lands one column to the left. */
        low=glide_hud_y(low);high=glide_hud_y(y1*g_s);x--;
    }
    for(int y=low;y<high;y++)fb[y*FB_W+x]=colour;
}

static void sr_pause_draw(sr_pause_screen *s, const int volumes[2], uint32_t ticks)
{
    uint32_t clock = s->player ? ticks-s->opened : ticks;
    int blink = (clock & 32) != 0;
    g_oy = 0;
    s2_dark_box(0,0,320,FB_H/SY);
    if (!s->player) {
        int n = s->menu.count, top = 102 - 11*n;
        for (int i=0;i<n;i++)
            if (i!=s->menu.selected || blink)
                s2_text_centred(top+22*i,sr_game_text[36+s->menu.rows[i]],0,1,2);
        sr_hud_shade(80,94-11*n,160,22*n+12);
        if (!blink) s2_text_centred(top+22*s->menu.selected,
                                   sr_game_text[36+s->menu.rows[s->menu.selected]],0,1,2);
        return;
    }
    s2_dark_box(0,0,320,FB_H/SY);
    static const int button[7][3] = {{59,11,7},{83,12,8},{113,13,9},{137,14,10},
                                     {167,18,16},{167,19,17},{217,21,20}};
    hud_sprite_draw(28,40,6);
    const int *sprite = button[s->button];
    hud_sprite_draw(sprite[0],97,sprite[s->pressed && ticks-s->pressed_at<20 ? 1 : 2]);
    for (int i=0; !s->tray_open && i<=s->last_track-s->first_track; i++) {
        if (i+s->first_track == s->track && !blink) continue;
        char label[16];
        snprintf(label,sizeof label,"\3%d",i+s->first_track);
        s2_text(64+13*(i<10?i:i-10),78+(i<10?0:7),label,5,4,2);
    }
    s->last_tick = ticks;
    if (s->button > 3) {
        s2_text(64,69,s->channel?"FX":"CD",5,2,2);
        for (int i=0;i<volumes[s->channel]/1024;i++) sr_pause_bar(85+3*i,69,74,i/10);
    }
}

/* STRT3FX places these on the 480 lines of its back buffer, like the race instruments. */
void sr_pause_paint(sr_pause_screen *s, const int volumes[2], uint32_t ticks)
{
    const int rows=g_3dfx_rows;
    g_rally_glide_hud=rows && FB_H==480 && g_s==2;
    if(g_rally_glide_hud)g_3dfx_rows=0;
    sr_pause_draw(s,volumes,ticks);
    g_3dfx_rows=rows;g_rally_glide_hud=0;
}
