/*
 * settings.c - openscreamer.cfg and the picture's size.  Reading and writing the settings, low
 * or high resolution with the fall-back after a crash, the volumes.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/glide/gpu_backend.h"
#include "common/picture.h"
#include "common/sound.h"
#include "common/view.h"
#include "launcher/launcher_settings.h"
#include "engine/state.h"
#include "common/detail.h"

struct cfg g_cfg = { 0, 1, 0, 1, 1, 0, 0x6000, 0x6000, 0x6000, 2, 1, OS_BACKEND_DEFAULT, 0, 0, MUSIC_FROM_AUTO, 100, 100, 100, 1, 1, 2, 1, 0 };
/* key_accelerate= ... lines: a key's name in the place of the one in the game's CONTROLS.CFG (controls.c) */
static char g_cfg_key[6][40];
static const char *const g_cfg_key_word[6] = { "key_accelerate", "key_brake", "key_left", "key_right", "key_gear_up", "key_gear_down" };
static const char *const g_detail_word[4] = { "low", "mid", "hi", "ultra" };
char **g_argv;
int    g_argc;

static void cfg_key_line(const char *line, char key[6][40])
{
    for (int k = 0; k < 6; k++) {
        size_t w = strlen(g_cfg_key_word[k]);
        if (strncmp(line, g_cfg_key_word[k], w) || line[w] != '=') continue;
        snprintf(key[k], sizeof key[k], "%s", line + w + 1);
        key[k][strcspn(key[k], "\r\n")] = 0;
    }
}

void cfg_key_names(int game, char key[6][40])
{
    char path[1100], line[128];
    memset(key, 0, 6 * sizeof *key);
    snprintf(path, sizeof path, "%s/openscreamer.%scfg", os_home_dir(), game == OS_GAME_RALLY ? "rally." : "");
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) cfg_key_line(line, key);
    fclose(f);
}

static int mixer_value(int n) { return n < 0 ? 0 : n > MIXER_MOST ? MIXER_MOST : n; }

/* THE LINES THAT ARE EVERY GAME'S: the launcher writes them in openscreamer.cfg, and Rally, whose settings are
   in a file of its own (os_path), reads them there too and does not write them */
static void cfg_common_line(const char *line)
{
    int n;
    if (sscanf(line, "network_fixes=%d", &n) == 1) g_cfg.network_fixes = n != 0;
    if (sscanf(line, "logo_3dfx=%d", &n) == 1) g_cfg.logo = n != 0;
    if (sscanf(line, "mixer_cd=%d", &n) == 1) g_cfg.mix_cd = mixer_value(n);
    if (sscanf(line, "mixer_fx=%d", &n) == 1) g_cfg.mix_fx = mixer_value(n);
    if (sscanf(line, "mixer_fm=%d", &n) == 1) g_cfg.mix_fm = mixer_value(n);
}

static void cfg_common_load(void)
{
    char path[1024], line[128];
    snprintf(path, sizeof path, "%s/openscreamer.cfg", os_home_dir());
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) cfg_common_line(line);
    fclose(f);
}

static void cfg_load(void)
{
    cfg_common_load();
    FILE *f = fopen("openscreamer.cfg", "r");
    if (!f) return;
    char line[128], val[64];
    int n;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "resolution=%63s", val) == 1) g_cfg.res = !strcmp(val, "high");
        if (sscanf(line, "difficulty=%d", &n) == 1) g_cfg.diff = n < 0 ? 0 : n > 3 ? 3 : n;
        if (sscanf(line, "laps=%d", &n) == 1) g_cfg.laps = n & 3;
        if (sscanf(line, "speech=%d", &n) == 1) g_cfg.speech = n != 0;
        if (sscanf(line, "music=%d", &n) == 1) g_cfg.music = n != 0;
        if (sscanf(line, "music_from=%63s", val) == 1)
            for (int k = 0; k < MUSIC_FROMS; k++) if (!strcmp(val, music_from_word(k))) g_cfg.music_from = k;
        if (sscanf(line, "starting_high=%d", &n) == 1) g_cfg.starting = n != 0;
        if (sscanf(line,"backend=%63s",val)==1) {
            int b=!strcmp(val,"opengl")?OS_BACKEND_OPENGL:!strcmp(val,"metal")?OS_BACKEND_METAL:!strcmp(val,"cpu")?OS_BACKEND_CPU:OS_BACKEND_DEFAULT;
            if(os_gpu_backend_available(b))g_cfg.backend=b;
        }
        if (sscanf(line, "game=%d", &n) == 1) g_cfg.game = n >= 1 && n <= 7 ? n : 1;
        if (sscanf(line, "detail=%63s", val) == 1)
            for (int k = 0; k < 4; k++) if (!strcmp(val, g_detail_word[k])) g_cfg.detail = k;
        if (sscanf(line, "detail_seen=%d", &n) == 1) g_cfg.detail_seen = n;       /* (common/detail.c: the games whose own value was looked at) */
        if (sscanf(line, "volume_cd=%d", &n) == 1) g_cfg.vol_cd = n < 0 ? 0 : n > 0x7fff ? 0x7fff : n;
        if (sscanf(line, "volume_fx=%d", &n) == 1) g_cfg.vol_fx = n < 0 ? 0 : n > 0x7fff ? 0x7fff : n;
        if (sscanf(line, "volume_mu=%d", &n) == 1) g_cfg.vol_mu = n < 0 ? 0 : n > 0x7fff ? 0x7fff : n;
        if (sscanf(line, "track=%d", &n) == 1) g_cfg.track = n >= 1 && n <= 12 ? n - 1 : 0;
        if (sscanf(line, "car=%d", &n) == 1) g_cfg.car = n >= 1 && n <= 13 ? n - 1 : 0;
        if (sscanf(line, "view=%d", &n) == 1) g_cfg.view = n >= 1 && n <= 4 ? n - 1 : 2;
        if (sscanf(line, "radar=%d", &n) == 1) g_cfg.radar = n >= 0 && n <= 3 ? n : 1;
        cfg_key_line(line, g_cfg_key);
    }
    fclose(f);
}

void cfg_save(void)
{
    FILE *f = fopen("openscreamer.cfg", "w");
    if (!f) return;
    fprintf(f, "detail=%s\nresolution=%s\ndifficulty=%d\nlaps=%d\nspeech=%d\nmusic=%d\n", g_detail_word[g_cfg.detail & 3],
            g_cfg.res ? "high" : "low", g_cfg.diff, g_cfg.laps, g_cfg.speech, g_cfg.music);
    fprintf(f, "volume_cd=%d\nvolume_fx=%d\nvolume_mu=%d\n", g_cfg.vol_cd, g_cfg.vol_fx, g_cfg.vol_mu);
    if (g_cfg.music_from) fprintf(f, "music_from=%s\n", music_from_word(g_cfg.music_from));
    if (os_game() != OS_GAME_RALLY) {        /* (every game's: cfg_common_load) */
        if (!g_cfg.network_fixes) fprintf(f, "network_fixes=0\n");
        if (!g_cfg.logo) fprintf(f, "logo_3dfx=0\n");
        if (g_cfg.mix_cd != 100) fprintf(f, "mixer_cd=%d\n", g_cfg.mix_cd);
        if (g_cfg.mix_fx != 100) fprintf(f, "mixer_fx=%d\n", g_cfg.mix_fx);
        if (g_cfg.mix_fm != 100) fprintf(f, "mixer_fm=%d\n", g_cfg.mix_fm);
    }
    fprintf(f, "track=%d\ncar=%d\n", g_cfg.track + 1, g_cfg.car + 1);
    if (g_cfg.view != 2) fprintf(f, "view=%d\n", g_cfg.view + 1);       /* (Screamer's, F1 to F4) */
    if (g_cfg.radar != 1) fprintf(f, "radar=%d\n", g_cfg.radar);           /* (Screamer's too: 0 off, 1 to 3) */
    for (int k = 0; k < 6; k++) if (g_cfg_key[k][0]) fprintf(f, "%s=%s\n", g_cfg_key_word[k], g_cfg_key[k]);
    if (g_cfg.detail_seen) fprintf(f, "detail_seen=%d\n", g_cfg.detail_seen);
    if (g_cfg.starting) fprintf(f, "starting_high=1\n");
    if (g_cfg.game >= 2 && g_cfg.game <= 7) fprintf(f, "game=%d\n", g_cfg.game);
    if(os_gpu_backend_available(g_cfg.backend))fprintf(f,"backend=%s\n",g_cfg.backend==OS_BACKEND_OPENGL?"opengl":g_cfg.backend==OS_BACKEND_CPU?"cpu":"metal");
    fclose(f);
}

/* the name of a file of the low set, or of its twin in the high set: the L
   before the extension (MENU1L.PCX, GAMEL.FNT, IMPLET_L.PKC) becomes an H */
const char *res_name(const char *low)
{
    static char buf[4][600];
    static int at;
    char *out = buf[at++ & 3];
    snprintf(out, 600, "%s", low);
    if (g_s == 2) {
        char *dot = strrchr(out, '.');
        if (dot && dot > out && dot[-1] == 'L') dot[-1] = 'H';
    }
    return out;
}

void res_started(void)
{
    if (!g_cfg.starting) return;
    g_cfg.starting = 0;
    cfg_save();
}

/* high cannot be started: back to low, and the program again from the top */
void res_fail(const char *why)
{
    fprintf(stderr, "high resolution: %s -- going back to low\n", why);
    g_cfg.res = 0; g_cfg.starting = 0;
    cfg_save();
    launcher_res_low();
    setenv("OS_RES", "low", 1);
    if (g_argv && g_next_part) {             /* the same part again, in low (its arguments copied first: they may be the
                                                very buffers os_next writes the next part's into) */
        char a1[768] = "", a2[768] = "";
        if (g_argc > 1 && g_argv[1]) snprintf(a1, sizeof a1, "%s", g_argv[1]);
        if (g_argc > 2 && g_argv[2]) snprintf(a2, sizeof a2, "%s", g_argv[2]);
        os_go(g_argc, g_argc > 1 ? a1 : NULL, g_argc > 2 ? a2 : NULL);
    }
    os_fail(NULL);                           /* (a part that somebody runs without a flow) */
}

/* which of the two sets a part begun now would take, 1 low or 2 high (g_s, once one is begun) */
int res_asked(void)
{
    if (os_renderer()) return 2;
    const char *run = getenv("OS_RES");
    return (run ? !strcmp(run, "high") : launcher_res()) ? 2 : 1;
}

void res_init(void)
{
    /* Rally has both sets. Use its high mode for a fresh standalone profile;
     * an existing per-game configuration or explicit override still wins. */
    if(os_game()==OS_GAME_RALLY)g_cfg.res=1;
    cfg_load();
    os_configure_backend(g_cfg.backend);
    g_cfg.backend=os_backend();
    {
        const char *key[6];
        for (int k = 0; k < 6; k++) key[k] = g_cfg_key[k];
        controls_init(key);
    }
    int hi = getenv("OS_RES") ? !strcmp(getenv("OS_RES"), "high") : launcher_res();
    /* 3Dfx has one size.  S2_3DFX and STRT3FX open the card at 640 x 480 and nothing else, for
       their menus and for their races (grSstWinOpen, 0x56aa3 and 0x55077), and neither has a
       setting for it: a 3Dfx picture of 320 x 200 was the port's own and is no longer drawn.  A
       settings file or a command line that asks for it gets the one size, and is told so. */
    if (os_renderer() && !hi) {
        fprintf(stderr, "3Dfx: 640 x 480 is its one size -- the 320 x 200 that was asked for is not drawn\n");
        setenv("OS_RES", "high", 1);         /* (for the parts that follow, which are told nothing more) */
        hi = 1;
    }
    if (hi && g_cfg.starting && !getenv("OS_RES") && !os_renderer())
        res_fail("the last start in it did not get as far as a picture");
    if (hi) {
        static const char *need[] = {
            "build/dec/GAME/GAMEH.FNT", "build/dec/GAME/GAMEH.SPR", "build/dec/GAME/IMPLET_H.PKC",
            "build/dec/GRAF/MENUH.FNT", "build/dec/GRAF/MENUH.SPR", "build/dec/GRAF/MENU1H.PCX",
            "build/dec/MAP1H/MAP1.UNR",
        };
        static const char *need2[] = { "build/dec/MAP1H01/MAP1.UNR" };       /* Screamer 2, as far as it goes */
        static const char *need_rally[] = { "build/dec/MAP11/MAP1H.UNR" };
        const char **list = os_game() == OS_GAME_RALLY ? need_rally : os_game() == 2 ? need2 : need;
        size_t nlist = os_game() == OS_GAME_RALLY ? 1 : os_game() == 2 ? sizeof need2 / sizeof need2[0] : sizeof need / sizeof need[0];
        for (size_t i = 0; i < nlist; i++)
            if (!os_exists(list[i]) || getenv("OS_RES_TESTFAIL")) {      /* the second: a test of the fall-back */
                if (os_renderer()) {         /* (3Dfx has no low picture to go back to) */
                    fprintf(stderr, "3Dfx: %s is not there, and 3Dfx has no other size than 640 x 480\n", list[i]);
                    os_fail("3Dfx needs the game's high-resolution files, and they are not there.");
                }
                if (getenv("OS_RES")) unsetenv("OS_RES");
                res_fail("its files are not there");
            }
        g_s = 2; FB_W = 640; FB_H = 400;
        if (!getenv("OS_RES")) { g_cfg.starting = 1; cfg_save(); }     /* (taken out again: res_started, at the first picture or when the game is stopped) */
    }
    g_3dfx_rows = os_renderer() && g_s == 2 && g_argc > 1 ? 80 : 0;
    FB_H += g_tall + g_3dfx_rows;
    LAY_MID();
    g_vh = FB_H; g_cy = EYE_LINE * (float)FB_H;
    g_clip[0] = 0; g_clip[1] = FB_W; g_clip[2] = 0; g_clip[3] = FB_H;
}
int   g_dev;                /* -d: the developer's keys and modes are on */

/* What every part begins with, whichever the game: its arguments where the common code looks
   for them, the developer's switch, then the settings file and the picture's size. */
void part_begin(int argc, char **argv)
{
    g_argv = argv; g_argc = argc;
    g_dev = os_dev();
    res_init();
    mixer_apply();
}

/* SCREAMER'S MUSIC, FROM THE DISC OR FROM THE CARD (the settings file's music_from=, OS_MUSICFROM) */
const char *music_from_word(int from)
{
    return from == MUSIC_FROM_FM ? "fm" : from == MUSIC_FROM_CD ? "cd" : "auto";
}

int music_from(void)
{
    const char *run = getenv("OS_MUSICFROM");
    if (run) for (int k = 0; k < MUSIC_FROMS; k++) if (!strcmp(run, music_from_word(k))) return k;
    return g_cfg.music_from;
}

/* THE NETWORK GAME'S FIXES (the settings file's network_fixes=, OS_NETFIXES) */
int network_fixes(void)
{
    const char *run = getenv("OS_NETFIXES");
    return run ? atoi(run) != 0 : g_cfg.network_fixes;
}

/* THE 3DFX LOGO (the settings file's logo_3dfx=, OS_3DFXLOGO) */
int logo_3dfx(void)
{
    const char *run = getenv("OS_3DFXLOGO");
    return run ? atoi(run) != 0 : g_cfg.logo;
}

/* THE VIEW A RACE STARTS IN (host/settings.h) */
int default_view(void)
{
    const char *run = getenv("OS_DEFAULTVIEW");
    const int view = run ? atoi(run) : 0;
    return view >= 1 && view <= 4 ? view : 0;
}

/* THE CHIP OF SCREAMER'S FM MUSIC (host/settings.h) */
int music_card(void)
{
    const char *run = getenv("OS_MUSICCARD");
    return run && !strcmp(run, "gravis") ? MUSIC_CARD_GRAVIS : run && !strcmp(run, "awe32") ? MUSIC_CARD_AWE32 : run && !strcmp(run, "opl3") ? MUSIC_CARD_OPL3 : MUSIC_CARD_OPL2;
}

/* SCREAMER RALLY'S STEERING SENSITIVITY (host/settings.h) */
int rally_steering(int player)
{
    int of[2] = { 0, 0 };
    const char *run = getenv("OS_RALLYSTEER");
    if (run) sscanf(run, "%d,%d", &of[0], &of[1]);
    return (unsigned)player < 2 && (of[player] == 8 || of[player] == 12) ? of[player] : 0;
}

/* THE PORT'S MIXER (host/settings.h) */
void mixer_apply(void)
{
    int cd = g_cfg.mix_cd, fx = g_cfg.mix_fx, fm = g_cfg.mix_fm;
    const char *run = getenv("OS_MIXER");
    if (run) sscanf(run, "%d,%d,%d", &cd, &fx, &fm);
    snd_mixer(mixer_value(cd), mixer_value(fx), mixer_value(fm));
}

int mixer_step(int percent, int by)
{
    static const int value[] = { 0, 25, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 175, 200 };
    const int n = sizeof value / sizeof value[0];
    int at = 0;
    while (at < n - 1 && value[at] < percent) at++;
    return value[(at + n + by) % n];
}

int g_music_disc;

/* 0x1f93c: the game's three master volumes, each 0 .. 0x7fff and 0x6000 at the start.  The digital
   one as it is; the card's music its volume >> 8; the CD's twice its volume >> 8, of 255, on both
   sides of the drive.  A fade is the three brought down together.
   Port: the card's songs are the one stream of music where there is no disc, and the CD and MU
   volumes both act on it; where a track of the disc plays, each has its own, as in the game.
   How loud the disc's track is beside the effects: common/cdaudio.c. */
static void volumes(float effects, float fade)
{
    if (g_music_disc) {
        snd_masters(effects, (float)g_cfg.vol_mu / 24576.0f * fade);
        snd_cd_volume((float)(((int)((float)g_cfg.vol_cd * fade) * 2) >> 8) / 255.0f);
    } else {
        snd_masters(effects, (float)g_cfg.vol_cd / 24576.0f * (float)g_cfg.vol_mu / 24576.0f * fade);
    }
}

void volumes_apply(float fade) { volumes((float)g_cfg.vol_fx / 24576.0f * fade, fade); }

/* the menu's effects are at their full loudness whatever the FX volume is (measured: the same at
   0x3000, 0x6000 and 0x7fff), the music at its volume */
void volumes_menu(void) { volumes(32767.0f / 24576.0f, 1.0f); }

/* THE SETTINGS' STATE (engine/state.h): what a game's menu keeps in the settings file, as it
   stands in memory.  Not the picture's size, the renderer and the game: those are the host's. */
void settings_state_list(os_state *io)
{
    os_state_var(io, g_cfg.diff); os_state_var(io, g_cfg.laps); os_state_var(io, g_cfg.speech); os_state_var(io, g_cfg.music);
    os_state_var(io, g_cfg.vol_cd); os_state_var(io, g_cfg.vol_fx); os_state_var(io, g_cfg.vol_mu);
    os_state_var(io, g_cfg.detail); os_state_var(io, g_cfg.track); os_state_var(io, g_cfg.car); os_state_var(io, g_cfg.view); os_state_var(io, g_cfg.radar);
    detail_state_list(io);
}
