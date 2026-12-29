/*
 * s1_sound.c - Screamer's sounds.  Engines, tyres, knocks, scenery, and the commentary.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/clock.h"
#include "host/port.h"
#include "host/music_disc.h"
#include "host/settings.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw_smoke.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_race_link.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"
#include "screamer/s1_sound.h"
#include "engine/state.h"

int g_snd_engine = -1, g_snd_skid = -1, g_snd_wall = -1;

/*
 * SOUND, once a physics step.  What the game does with its sound effects:
 *
 *   engine   one looping voice for the player's car, started when the race is
 *            set up (0x128dc) and stopped when it ends; its pitch is
 *            rpm x 14 + 32768 in 16.16 (0x19408), so idling it plays at half
 *            speed and at 8000 rpm at 2.2 times.  The sample is AUTOMOTO, or
 *            AUTOGALL while the lap marker the car is in has kind 1 -- a
 *            tunnel (0x1813c, table at 0x1d78).  The Bullet, row 12 of the cars, has two of
 *            its own, TAZ3 and TAZ4 in a tunnel (0x12abc, 0x18134);
 *   skid     SKIDFX loops while the car is skidding -- the same test that
 *            makes the tyre smoke (0x17d04) -- and stops with it;
 *   wall     WALLH1 on a wall hit unless it is still sounding; DENTONE when
 *            a crash starts; HIT_0 when a prop is knocked over.
 *
 * The voices, the opponents' engines and the scenery's sounds follow below.
 */
/*
 * THE COMMENTARY (0x2479c queues an event, 0x24820 plays the queue, 0x24a24
 * picks the sample; the per-frame triggers are 0x2425c).
 *
 * There are 27 EVENTS, each with up to three recordings (table at 0x1fb0,
 * three sample numbers an event, counted through SPFXBASE.DTR then
 * SPFXFULL.DTR):
 *    0-3 three two one go    4 check   5 lap      7 newlap   8 beat
 *    9 crash   10 skid   11 win   12 lose   13 bad   14 well   15 hitcar
 *   16 back    17 stop   19 cones  20 bend   21 lead  22 hurry  23 lapped
 *   24 loslea  25 notime 26 all
 * An event is queued with a MODE (0, 1, 2 = that recording; 3 = take turns,
 * starting anywhere) and a DELAY; while no voice is speaking a clock runs,
 * the queued event with the shortest delay goes first and is spoken once the
 * clock has passed its delay, and the clock starts again when it has finished.
 * An event already in the queue is not queued twice.
 *
 * Triggers, with their own timers (0x19228): "once it has been true for T
 * seconds, say it, and not again until it has been false" (0x24bec), "say it
 * every T seconds while it is true" (0x24c68), "say it once until re-armed"
 * (0x24cd0 / 0x24d1c).
 */
#define EVENTS 27
#define QUEUE  8
static const char *g_ev_name[EVENTS][3] = {
    { "three" }, { "two" }, { "one" }, { "go" },
    { "check0", "check1", "check2" }, { "lap0", "lap1", "lap2" }, { 0 },
    { "newlap0", "newlap1", "newlap2" }, { "beat0", "beat1" }, { "crash0", "crash1", "crash2" },
    { "skid0", "skid1" }, { "win0", "win1", "win2" }, { "lose0", "lose1", "lose2" },
    { "bad0", "bad1", "bad2" }, { "well0", "well1" }, { "hitcar0", "hitcar1" },
    { "back0", "back1" }, { "stop0", "stop1" }, { 0 }, { "cones0", "cones1", "cones2" },
    { "bend0", "bend1", "bend2" }, { "lead0", "lead1", "lead2" }, { "hurry0", "hurry1", "hurry2" },
    { "lapped0" }, { "loslea0", "loslea1", "loslea2" }, { "notime0", "notime1" },
    { "all0", "all1", "all2" },
};
static int   g_ev_sample[EVENTS][3], g_ev_turn[EVENTS];
static float g_ev_timer[EVENTS];
static struct { int ev, mode; float delay; } g_queue[QUEUE];
static int   g_nqueue, g_voice_handle = -1;
static float g_voice_clock;
static int   g_snd_stage = -1, g_snd_over, g_had_lead;
static int   g_snd_track0;                    /* first of the track's own sounds */
static int   g_anim_snd[S1_ANIMS_MAX], g_opp_snd[S1_OPP_MAX];
static float g_anim_dist[S1_ANIMS_MAX], g_opp_dist[S1_OPP_MAX];

void s1_comment(int ev, int mode, float delay)              /* 0x2479c */
{
    if (ev < 0 || ev >= EVENTS || g_nqueue >= QUEUE) return;
    if (!s1_race_order_now()->speech) return;   /* SPEECH OFF (the game's flag at 0x1d2c4) */
    for (int i = 0; i < g_nqueue; i++) if (g_queue[i].ev == ev) return;
    g_queue[g_nqueue].ev = ev; g_queue[g_nqueue].mode = mode; g_queue[g_nqueue].delay = delay;
    g_nqueue++;
}

static int s1_comment_hold(int cond, int ev, float t)              /* 0x24bec */
{
    if (!cond) { g_ev_timer[ev] = 0.0f; return 0; }
    if (g_ev_timer[ev] < 0.0f) return 0;
    g_ev_timer[ev] += S1_DRIVE_DT;
    if (g_ev_timer[ev] < t) return 0;
    s1_comment(ev, 3, 0.7f);
    g_ev_timer[ev] = -1.0f;
    return 1;
}

static void s1_comment_repeat(int cond, int ev, float t)           /* 0x24c68 */
{
    if (!cond) { g_ev_timer[ev] = 0.0f; return; }
    g_ev_timer[ev] += S1_DRIVE_DT;
    if (g_ev_timer[ev] >= t) { s1_comment(ev, 3, 0.7f); g_ev_timer[ev] = 0.0f; }
}

static void s1_comment_once(int ev, int mode)                      /* 0x24cd0 */
{
    if (g_ev_timer[ev] == -1.0f) return;
    s1_comment(ev, mode, 0.7f);
    g_ev_timer[ev] = -1.0f;
}

void s1_comment_rearm(int ev) { g_ev_timer[ev] = 0.0f; }    /* 0x24d1c */

static int s1_comment_pick(int ev, int mode)                       /* 0x24a24 */
{
    if (mode >= 0 && mode < 3) return g_ev_sample[ev][mode];
    for (int tries = 0; tries < 3; tries++) {
        g_ev_turn[ev] = (g_ev_turn[ev] + 1) % 3;
        if (g_ev_sample[ev][g_ev_turn[ev]] >= 0) break;
    }
    return g_ev_sample[ev][g_ev_turn[ev]];
}

static void s1_comment_step(void)                                  /* 0x24820 */
{
    if (g_voice_handle != -1) {
        if (!snd_playing(g_voice_handle)) {
            g_voice_handle = -1;
            if (g_nqueue) memmove(&g_queue[0], &g_queue[1], sizeof g_queue[0] * (size_t)--g_nqueue);
            g_voice_clock = 0.0f;
        }
        return;
    }
    g_voice_clock += S1_DRIVE_DT;
    if (!g_nqueue) return;
    int first = 0;
    for (int i = 1; i < g_nqueue; i++) if (g_queue[i].delay < g_queue[first].delay) first = i;
    if (first) { __typeof__(g_queue[0]) t = g_queue[0]; g_queue[0] = g_queue[first]; g_queue[first] = t; }
    if (g_voice_clock < g_queue[0].delay) return;
    {
        int smp = s1_comment_pick(g_queue[0].ev, g_queue[0].mode);
        g_voice_handle = snd_play(smp);
        if (getenv("OS_SNDLOG")) {
            const char *nm = "-";
            for (int v = 0; v < 3; v++) if (g_ev_sample[g_queue[0].ev][v] == smp && g_ev_name[g_queue[0].ev][v]) nm = g_ev_name[g_queue[0].ev][v];
            printf("voice  %6.2fs  event %2d  %s%s\n", g_race_clock, g_queue[0].ev, nm,
                   g_voice_handle == -1 ? "  (no sample)" : "");
        }
    }
    if (g_voice_handle == -1) {                 /* nothing to say for it: drop it */
        memmove(&g_queue[0], &g_queue[1], sizeof g_queue[0] * (size_t)--g_nqueue);
        g_voice_clock = 0.0f;
    }
}

/*
 * WHICH SONG.  The table at 0x1efc holds placeholders in the program; at
 * start-up (0x127b4) it is filled from the CD_TRACKS list of MENU.DTR, eight
 * numbers: [0] game mode 0x100, [1] the menu, [2..7] the six tracks.  As
 * shipped: 1, 2, 5, 3, 4, 6, 7, 1.  The same number is the MUSICn.HMP file
 * and, plus one, the CD track (THE MUSIC'S TWO WAYS, below).
 */
static int table[8] = { 1, 2, 5, 3, 4, 6, 7, 1 }, loaded;

int s1_song_for(int slot)
{
    if (!loaded) {
        loaded = 1;
        FILE *f = fopen("build/dec/GEN/MENU.DTR", "r");
        if (f) {
            char line[256];
            int in = 0, n = 0, v;
            while (fgets(line, sizeof line, f)) {
                char *p = line;
                while (*p == ' ' || *p == '\t') p++;
                if (!in) { if (!strncmp(p, "CD_TRACKS", 9)) in = 1; continue; }
                if (!strncmp(p, "END_LIST", 8)) break;
                if (n < 8 && sscanf(p, "d%d", &v) == 1) table[n++] = v;
            }
            fclose(f);
        }
    }
    return table[slot & 7];
}

/*
 * THE MUSIC'S TWO WAYS (0x127de .. 0x1284d; SETUP.EXE).  The game's SETUP has a music card, and
 * "CD ROM" is one of its choices.  At its start the game looks for the CD drive (0x25d50); then,
 * with a music card set (the word at 0x806c), it turns its CD audio off (0x16624 = 0) and readies
 * the card's player.  From there on every song is asked of both, side by side -- 0x2636c the
 * disc's track and 0x2fc7c the card's song, at 0x12b70 for a race, 0x29e5b for the menu -- and
 * the one that was turned off does nothing: the music is the card's MUSICn.HMP, or it is the
 * disc's own tracks, never both.
 *
 * The disc's track is the song's number + 1 (track 1 is the game's files), so as shipped: the
 * intro 2, the menu 3, the six tracks 6, 4, 5, 7, 8, 2.  It is played only if it lies between
 * the disc's first and last track of sound (0x2638e), and round and round: every eighth picture
 * the drive is asked whether it still plays, and a drive found stopped is given the track
 * again from its start (0x263e8).  0x2648c stops it: before a race's song, at a race's end, on
 * leaving the menu.
 *
 * Port: SETUP's choice is the settings' music_from (host/settings.h).  The disc's tracks are
 * there when the game's files came with them -- an image of the disc, an archive, or files
 * track_NN in the game's music folder (common/cdaudio.c).  CD plays them and nothing else, as
 * SETUP's "CD ROM" did; AUTO, the port's own and the default, plays the card's songs where there are
 * none.  Tracks that are not there are told (host/session.c, session_music_tell).
 */
int s1_music_tracks(int *first, int *last) { return cd_audio_tracks(first, last); }

/* which of the two plays, as the settings and the game's files have it; told once a run */
int s1_music_disc(void)
{
    if (os_drive_doing() != OS_DRIVE_READY) return g_music_disc;        /* (nobody knows yet: as it was) */
    int first = 0, last = 0;
    const int from = music_from(), have = s1_music_tracks(&first, &last), disc = from == MUSIC_FROM_CD || (from == MUSIC_FROM_AUTO && have);
    if (os_once(6)) {
        if (disc && !have) printf("Screamer's music: the disc's tracks, as chosen, and none came with the game's files: no music\n");
        else if (disc) printf("Screamer's music: the disc's tracks, %d to %d (music_from=%s)\n", first, last, music_from_word(from));
        else if (have) printf("Screamer's music: the sound card's songs (FM), as chosen; the disc's tracks %d to %d are not played\n", first, last);
        else printf("Screamer's music: the sound card's songs (FM): no track of the disc came with the game's files\n");
    }
    return disc;
}

/* the song the game wants, and whether its menu does: for a disc put in while it plays */
static struct { int number, menu; } g_music_wish;

/* the number the CD player has for song `number`: the disc's track less one, or the card's song */
int s1_music_shown(int number)
{
    const int track = g_music_disc ? cd_audio_song(number + 1) : 0;
    return track ? track - 1 : number;
}

int s1_music_wished(void) { return g_music_wish.number; }

void s1_music_menu(int number) { s1_music(number); g_music_wish.menu = 1; }

/* a track of the disc in the drive, as the CD player chose it */
void s1_music_track(int track)
{
    snd_music("build/dec/MUSIC", 0);
    if (!snd_cd(track, 1)) snd_cd(0, 0);
}

/* Another disc in the drive, or none (os_engine.disc).  The CD player reads its tracks again, and
   plays when it is left; else the song goes on: the new disc's from its start, or the card's
   where the choice is AUTO and the disc has no sound. */
void s1_music_changed(void)
{
    const int was = g_music_disc;
    if (g_cd.on) { s1_cd_disc(); return; }
    if (os_drive_doing() != OS_DRIVE_READY) return;     /* (silence, until there is a disc or none for certain) */
    if (g_music_wish.number <= 0 || (!was && !s1_music_disc())) return;
    if (was && s1_music_disc() && snd_cd_track() && snd_cd_track() == cd_audio_song(g_music_wish.number + 1)) return;
    const int menu = g_music_wish.menu;
    if (menu) s1_music_menu(g_music_wish.number); else s1_music(g_music_wish.number);
    g_song_now = s1_music_shown(g_music_wish.number);
    if (was != g_music_disc) { if (menu) volumes_menu(); else volumes_apply(1.0f); }
}

/* song `number` of the table (s1_song_for) from its start, round and round; 0: silence */
void s1_music(int number)
{
    g_music_wish.number = number; g_music_wish.menu = 0;
    if (number <= 0) { snd_cd_song(0, 0); snd_music("build/dec/MUSIC", 0); return; }
    g_music_disc = s1_music_disc();
    if (g_music_disc) {
        int first = 0, last = 0;
        s1_music_tracks(&first, &last);
        snd_music("build/dec/MUSIC", 0);
        /* (0x2638e: no such track of sound on the disc, and nothing plays -- nor here, where a file may be missing) */
        if (!snd_cd_song(number + 1, 1)) {
            snd_cd(0, 0);
            if (os_drive_doing() == OS_DRIVE_READY) fprintf(stderr, "Screamer's music: track %d of the disc is not here (those found: %d to %d): this song is not played\n", number + 1, first, last);
        }
    } else {
        snd_cd_song(0, 0);
        snd_music("build/dec/MUSIC", number);
    }
}

void s1_sound_load(const char *data, int track)
{
    char file[600];
    snd_init("build/dec/SOUND", "build/dec/GEN/SFXSBASE.DTR");
    for (int e = 0; e < EVENTS; e++)
        for (int v = 0; v < 3; v++)
            g_ev_sample[e][v] = g_ev_name[e][v] ? snd_add(g_ev_name[e][v], 1.0f, 0, 0, 0) : -1;
    snprintf(file, sizeof file, "%s/MAP%dDAT.DTR", data, track);
    g_snd_track0 = snd_add_list(file);
    /* 0x134f8: with MUSIC on (0x1d2c8) the race plays "music%d" of s1_song_for(2 + track) */
    {
        int n = getenv("OS_MUSIC") ? atoi(getenv("OS_MUSIC")) : g_intro ? s1_song_for(0) : s1_song_for(2 + (track - 1) % 6);
        /* everything starts SILENT: a race and the intro both fade in from
           nothing (0x21e50), and the song must not be heard at full volume
           for the moment the rest of the loading takes (Danik) */
        volumes_apply(0.0f);
        if (s1_race_order_now()->music) s1_music(n);
        g_song_now = s1_music_shown(n);
        volumes_apply(0.0f);
        if (getenv("OS_SNDLOG")) printf(g_music_disc ? "music: track %d plays the disc's track %d\n" : "music: track %d plays MUSIC%d.HMP\n", track, g_song_now + g_music_disc);
    }
}

void s1_sound_restart(void)
{
    g_snd_engine = snd_stop(g_snd_engine);
    g_snd_skid = snd_stop(g_snd_skid);
    g_voice_handle = snd_stop(g_voice_handle);
    for (int k = 0; k < S1_ANIMS_MAX; k++) { g_anim_snd[k] = snd_stop(g_anim_snd[k]); g_anim_dist[k] = 0.0f; }
    for (int k = 0; k < S1_OPP_MAX; k++) { g_opp_snd[k] = snd_stop(g_opp_snd[k]); g_opp_dist[k] = 0.0f; }
    g_snd_engine = snd_play(g_spec_now == S1_BULLET ? SND_BULLET : SND_ENGINE);
    g_snd_stage = -1;
    g_snd_over = 0;
    g_nqueue = 0; g_voice_clock = 0.7f;
    g_had_lead = 0;
    uint32_t lot = host_chance();             /* (not rand(): each C library draws other numbers) */
    for (int e = 0; e < EVENTS; e++) {
        lot = lot * 1103515245u + 12345u;     /* the drawing of the games' own C library */
        g_ev_timer[e] = 0.0f; g_ev_turn[e] = (int)(lot >> 16 & 0x7fff) % 3;
    }
}

/*
 * A SOUND THAT COMES FROM SOMEWHERE (0x21b80, the moving scenery): it starts
 * when its source comes within 40000 units and stops beyond that; its
 * loudness is ((40000 - distance) / 40000) squared, and its pitch rises and
 * falls with how fast the distance is closing: 65536 + 9 x (units nearer this
 * frame).  It is panned too: s1_sound_pan().
 */
/*
 * 0x21cfb / 0x1dffc: the pan.  The line from the source to the camera is
 * turned into the camera's frame; pan = 0x8000 +- 32767 x sqrt(|sideways| /
 * distance) -- a square root, so a source only a little off to one side is
 * already well over to that speaker.  Returned as -1 (left) .. +1 (right).
 */
float g_ear[2], g_ear_yaw;      /* where sounds are heard from, and which way it faces */

static float s1_sound_pan(float x, float y)
{
    float dx = x - g_ear[0], dy = y - g_ear[1];
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1.0f) return 0.0f;
    float side = (sinf(g_ear_yaw) * dx - cosf(g_ear_yaw) * dy) / d;   /* to_view's x */
    return side < 0.0f ? -sqrtf(-side) : sqrtf(side);
}

/*
 * THE DOPPLER SHIFT, and who is listening (0x1dffc the cars, 0x21b80 the
 * scenery; the distance is worked out at 0x1e34b).
 *
 * WHO LISTENS (0x212c0, once a frame from the camera's update): while a race
 * is being run (flag 0x100, set with the race) and it is not the intro (flag
 * 0x2000), THE PLAYER'S CAR -- its place and its heading, whatever view is on
 * the screen, the trackside cameras of the end and the replay included; in
 * the intro, where there is no player, THE CAMERA.  (The port said "the
 * camera, always" for a day: the record at 0x13cc8 is filled by this routine,
 * not by the camera.)  The pitch of a sound with a place has
 *     9 x (distance last frame - distance this frame)
 * added, in 16.16 where 65536 is the sample as recorded: a car coming at the
 * camera sounds higher, one going away lower, and one passing a camera post
 * drops from one to the other.  When the camera CUTS to another place the
 * game starts the comparison afresh (the car's +0x578 flag puts last = this),
 * or the jump of the camera would be heard as a squeal.
 *
 * It is "per frame" in the game, so its strength went with the frame rate;
 * the port takes 30 frames a second (OS_DOPPLER_FPS=n to try another: fewer
 * frames = a stronger shift).
 */
static int   g_ear_cut;                /* the listener has just jumped: no shift this step */
static int   ear_ok;                   /* the listener has been somewhere yet */
static float g_doppler = 50.0f / 30.0f;

static int s1_sound_from(int handle, float *last, int sample, float x, float y, float pitch_scale)
{
    float d = sqrtf((x - g_ear[0]) * (x - g_ear[0]) + (y - g_ear[1]) * (y - g_ear[1]));
    if (g_ear_cut) *last = d;
    if (d >= 40000.0f || sample < 0) {
        if (handle != -1) handle = snd_stop(handle);
        *last = d;
        return handle;
    }
    if (!snd_playing(handle)) { handle = snd_play(sample); *last = d; }
    float k = (40000.0f - d) / 40000.0f;
    snd_volume(handle, k * k);
    snd_pan(handle, s1_sound_pan(x, y));
    /* per 1/30 s frame, as for the other frame-rate-bound rules */
    float closing = (*last - d) * g_doppler;
    snd_pitch(handle, (int)((65536.0f + 9.0f * closing) * pitch_scale));
    *last = d;
    return handle;
}

void s1_sound_step(void)
{
    const s1_car_state *c = &g_pc;
    int over = g_finished || g_game_over;
    if (over && !g_snd_over) {
        g_snd_over = 1;
        g_snd_engine = snd_stop(g_snd_engine);
        g_snd_skid = snd_stop(g_snd_skid);
        g_nqueue = 0;
        if (g_game_over) s1_comment(25, 3, 0.0f);                  /* 0x20f88 */
        else if (g_mode == S1_MODE_ATTACK) s1_comment(g_attack_won ? 11 : 12, 3, 0.0f);   /* 0x23ef0 */
        else if (!s1_race_linked()) s1_comment(g_player_rank == 1 ? 11 : 12, 3, 0.0f);    /* 0x23e78; 0x23e70: nothing in the network game */
    }
    if (!over) {
        int kind = g_nmark ? g_mark[g_mark_at].kind : 0;
        if (g_spec_now == S1_BULLET) snd_swap(g_snd_engine, kind == 1 ? SND_BULLET_TUNNEL : SND_BULLET);
        else snd_swap(g_snd_engine, kind == 1 ? SND_ENGINE_TUNNEL : SND_ENGINE);
        snd_pitch(g_snd_engine, (int)(c->rpm * 14.0f + 32768.0f));
        if (g_skidding && !g_crash.on) {
            if (!snd_playing(g_snd_skid)) g_snd_skid = snd_play(SND_SKID);
        } else if (g_snd_skid != -1) {
            g_snd_skid = snd_stop(g_snd_skid);
        }
        /* 0x20d45: the countdown, one event a state of the lights */
        int stage = (int)g_race_clock / 2;
        if (stage != g_snd_stage && stage < 4) { g_snd_stage = stage; s1_comment(stage, 0, 0.0f); }
    }

    /* 0x2425c: what the commentator notices, once the race is on */
    if (g_race_on && !over) {
        const scene_dir *d = nearest_dir(c->x, c->y);
        float off = d ? fabsf(wrap_pi(c->yaw - (d->angle + 3.1415927f))) : 3.0f;
        int wrong_way = off < 0.7853982f;
        s1_comment_repeat(wrong_way, 16, 5.0f);
        s1_comment_repeat(c->speed < 1000.0f, 17, 8.0f);
        /* which of these a mode has is the game's own masks on 0x1d25c */
        if ((g_mode == 1 || g_mode == S1_MODE_ATTACK) && g_timer <= 5.0f) s1_comment_once(22, 3);
        if (g_mode == 1 && s1_comment_hold(g_player_rank == 1, 21, 5.0f)) g_had_lead = 1;
        if (s1_comment_hold(g_had_lead && g_player_rank >= 2, 24, 5.0f)) g_had_lead = 0;
        if (g_mode == S1_MODE_CONES && s1_props_total() == s1_props_hit()) s1_comment_once(26, 3);      /* 0x2437b */
        if (g_mode == S1_MODE_SLALOM && g_ngate == g_gates_done && s1_props_hit() == 0) s1_comment_once(26, 3);
        if (g_mode == S1_MODE_CONES && g_clock_on) s1_comment_once(19, 3);                        /* 0x24570 */
        if (!wrong_way) s1_comment_hold(g_nmark && (g_mark[g_mark_at].flags & 4), 20, 0.0f);
        s1_comment_hold((int)c->slide_want != 0, 10, c->spec.grip * 2.9f);      /* 0x243e3: player +0x488 is the car's grip */
        /* player +0x788 is the number of opponents, written once when the race
           is set up (0x12c34; in the network game of the players, 0x12d68):
           "bad" is for running LAST for eight seconds */
        const int count = g_nopp + (s1_race_linked() ? 1 : 0);
        s1_comment_hold((count < 2 ? 2 : count) < g_player_rank, 13, 8.0f);
        if (g_mode == 1) s1_comment_hold(g_lapped_one, 23, 2.0f);   /* 0x24464 */
        s1_comment_repeat(g_hitcar > 0.8f, 15, 0.0f);         /* 0x2454a */
    }
    s1_comment_step();
    g_ear_yaw = c->yaw;
    s1_sound_world(c->x, c->y, over);                       /* heard from the player's car (0x212c0) */
    snd_render(S1_DRIVE_DT);
}

/* the sounds that are not the player's own: the moving scenery and the other
   cars' engines, heard from (lx, ly) -- the player's car, or in the intro the
   camera */
void s1_sound_world(float lx, float ly, int over)
{
    /* a camera that moved further in one step than any car can go has cut
       to another place (the game has a flag for it; the port sees the jump) */
    if (getenv("OS_DOPPLER_FPS") && atof(getenv("OS_DOPPLER_FPS")) > 1.0) g_doppler = 50.0f / (float)atof(getenv("OS_DOPPLER_FPS"));
    g_ear_cut = !ear_ok || hypotf(lx - g_ear[0], ly - g_ear[1]) > 1000.0f;
    g_ear[0] = lx; g_ear[1] = ly; ear_ok = 1;
    /* the moving scenery */
    for (int k = 0; k < g_nanim; k++)
        g_anim_snd[k] = s1_sound_from(g_anim_snd[k], &g_anim_dist[k],
                                   g_anim[k].sound >= 0 ? g_snd_track0 + g_anim[k].sound : -1,
                                   g_anim[k].obj->x, g_anim[k].obj->y, 1.0f);
    /*
     * 0x1dffc: THE OPPONENTS' ENGINES.  Only cars the game is simulating in
     * full (within 35000 units) can be heard, and only THREE at a time: a
     * nearer car takes the voice of a farther one.  Pitch (16.16) is
     *     speed x 2.4 + 13568 + 9 x (units nearer this frame)
     * and loudness ((35000 - distance) / 35000) squared x 23552 of 32767.
     * Panned by s1_sound_pan().
     */
    int near[3] = { -1, -1, -1 };
    float dist[S1_OPP_MAX];
    for (int k = 0; k < g_nopp; k++) {
        dist[k] = hypotf(g_opp[k].x - lx, g_opp[k].y - ly);
        if (over || dist[k] >= 35000.0f || s1_race_linked() || getenv("OS_NOOPPSOUND")) continue;     /* (0x201c0 does not call it) */
        for (int j = 0; j < 3; j++)
            if (near[j] < 0 || dist[k] < dist[near[j]]) {
                for (int m = 2; m > j; m--) near[m] = near[m - 1];
                near[j] = k;
                break;
            }
    }
    for (int k = 0; k < g_nopp; k++) {
        int heard = (k == near[0] || k == near[1] || k == near[2]);
        if (!heard) {
            if (g_opp_snd[k] != -1) g_opp_snd[k] = snd_stop(g_opp_snd[k]);
            g_opp_dist[k] = dist[k];
            continue;
        }
        if (!snd_playing(g_opp_snd[k])) {
            g_opp_snd[k] = snd_play(g_opp_car[k] == S1_BULLET ? SND_BULLET : SND_OPP_ENGINE);     /* 0x1e077, table 0x1e2c: in a tunnel too */
            g_opp_dist[k] = dist[k];
        }
        if (g_ear_cut) g_opp_dist[k] = dist[k];
        if (getenv("OS_DOPPLERLOG") && k == near[0]) {
            static int n;
            if (n++ % 10 == 0)
                printf("doppler %6.2fs  nearest car %d  %6.0f units  engine %6.0f  shift %+6.0f (%+.1f%%)%s\n",
                       g_race_clock, k, dist[k], g_opp[k].speed * 2.4f + 13568.0f,
                       9.0f * (g_opp_dist[k] - dist[k]) * g_doppler,
                       100.0f * 9.0f * (g_opp_dist[k] - dist[k]) * g_doppler / (g_opp[k].speed * 2.4f + 13568.0f),
                       g_ear_cut ? "  CUT" : "");
        }
        float q = (35000.0f - dist[k]) / 35000.0f;
        snd_volume(g_opp_snd[k], q * q * (23552.0f / 32767.0f));
        snd_pan(g_opp_snd[k], s1_sound_pan(g_opp[k].x, g_opp[k].y));
        /* 0x20e63: ON THE GRID THE OTHERS REV.  Until the green light the
           speed their engine note is made from is not their speed (they stand
           still) but  sin(car number x 0.5 x seconds on the grid) x 15000 --
           car 0 idles, each one further back swings faster.  At the start it
           is put to 0 and the real speed takes over.  Where the swing goes
           below what a pitch can be, the driver's answer is not known; the
           port holds the note at its lowest there. */
        float note_speed = (!g_race_on && !g_intro) ? sinf((float)k * 0.5f * g_race_clock) * 15000.0f : g_opp[k].speed;
        snd_pitch(g_opp_snd[k], (int)(note_speed * 2.4f + 13568.0f
                                      + 9.0f * (g_opp_dist[k] - dist[k]) * g_doppler));
        g_opp_dist[k] = dist[k];
    }
}

/* THE RACE SOUNDS' STATE (engine/state.h): which voices the engines, the skid and the scenery
   have, the commentary waiting and said, and where it is all heard from */
void s1_sound_state_list(os_state *io)
{
    os_state_var(io, g_snd_engine); os_state_var(io, g_snd_skid); os_state_var(io, g_snd_wall);
    os_state_var(io, g_ev_sample); os_state_var(io, g_ev_turn); os_state_var(io, g_ev_timer);
    os_state_var(io, g_queue); os_state_var(io, g_nqueue); os_state_var(io, g_voice_handle); os_state_var(io, g_voice_clock);
    os_state_var(io, g_snd_stage); os_state_var(io, g_snd_over); os_state_var(io, g_had_lead); os_state_var(io, g_snd_track0);
    os_state_var(io, g_anim_snd); os_state_var(io, g_opp_snd); os_state_var(io, g_anim_dist); os_state_var(io, g_opp_dist);
    os_state_var(io, g_ear); os_state_var(io, g_ear_yaw); os_state_var(io, g_ear_cut); os_state_var(io, ear_ok);
    os_state_var(io, g_doppler);
    os_state_var(io, table); os_state_var(io, loaded);
    os_state_var(io, g_music_wish);
    os_state_var(io, g_music_disc);                     /* (which of the two the music is: host/settings.h) */
}
