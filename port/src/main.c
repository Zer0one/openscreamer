/*
 * main.c - OpenScreamer, track viewer.
 *
 * Draws a track exactly as the game's own data describes it: every piece in
 * MAPn.MMP, with the mesh MAPn.UNR gives it, turned by the record's own
 * heading, textured with the per-vertex texture coordinates and the material
 * rectangle from MAPn.MLB.  Nothing on screen is synthesised or tuned by eye
 * any more -- the road, the ground, the kerbs, the lane lines, the walls and
 * the bridges are all the game's pieces.
 *
 * (An earlier version built the road from the .SPL splines and guessed the
 * texture mapping; it is kept in port/attic/ for reference.  The splines are
 * now used for one thing only: the path the camera drives along.)
 *
 * Software rasteriser on a 320x200 framebuffer -- the original's low-res mode,
 * and a plain framebuffer any host can show.  The window is 4:3 and the projection carries an aspect correction, so
 * geometry is undistorted on a modern display; see ASPECT below.
 */

#include <SDL.h>
#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "host/sdl/controls.h"
#include "host/sdl/window.h"
#include "host/settings.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/rumble.h"
#include "common/scene.h"
#include "common/sound.h"
#include "common/text.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_draw_smoke.h"
#include "screamer/s1_hud.h"
#include "screamer/s1_hud_cockpit.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_menu_intro.h"
#include "screamer/s1_pause.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_race_loading.h"
#include "screamer/s1_replay.h"
#include "screamer/s1_save.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"
#include "screamer/s1_sound.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamer2/s2_hud_attract.h"
#include "screamer2/s2_menu_host.h"
#include "screamer2/s2_menu_plain.h"
#include "screamer2/s2_pause.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_save.h"
#include "screamer2/s2_sim.h"
#include "screamer2/s2_test.h"
#include "screamer2/s2_world.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_race.h"
#include "screamerrally/sr_race_host.h"

static int session(int argc, char **argv);

/*
 * THE PROGRAM.  One start: the directories, the developer switch, then the
 * parts one after another -- intro, menu, race, menu ... -- each begun from
 * the program's own untouched state (port.h), in the one window.
 *
 *   openscreamer [-d] [-data DIR] [-home DIR]            the game
 *   openscreamer [...] build/dec/MAPn n [--shot ...]     straight into a track (testing)
 */
int main(int argc, char **argv)
{
    os_init(argc, argv);
    os_state_save();
    static jmp_buf back;                     /* (static: it is put back with everything else, and set again below) */
    for (;;) {
        g_next_part = &back;
        if (setjmp(back) == 0) {
            int ac = os_argc();
            char **av = os_argv();
            os_next_done();
            int r = session(ac, av);
            glide_close();
            if (!os_has_next()) return r;
        }
        snd_close();
        os_state_restore();
    }
}

static int session(int argc, char **argv)
{
    if(os_game()==OS_GAME_RALLY){
        while(argc>1 && (!strcasecmp(argv[1],"/NOCHECKMEM") || !strcasecmp(argv[1],"/8MEGS"))){
            argc--;argv++;
        }
    }
    g_argv = argv; g_argc = argc;
    g_dev = os_dev();
    res_init();
    if(os_game()==OS_GAME_RALLY){
        int megabytes=SDL_GetSystemRAM();
        uint64_t memory_bytes=megabytes>0 ? (uint64_t)megabytes*1048576 : UINT64_MAX;
        g_rally_memory_profile=os_rally_memory_profile(memory_bytes,g_s==1 && !os_highcolor() && !os_renderer(),os_startup_argument());
        if(g_rally_memory_profile==RALLY_MEMORY_INSUFFICIENT){
            fprintf(stderr,"Screamer Rally requires 10000000 bytes of game memory.\n");
            return 1;
        }
        if(!rally_load_race_tables()){
            fprintf(stderr,"Rally: unable to load GAME race tables\n");
            return 1;
        }
        if(argc<2 && !getenv("OS_NOMENU") && !getenv("OS_RALLY_VIEWER") && !getenv("OS_RALLY_FREE") && !getenv("OS_RALLY_RUN"))return rally_menu();
        return rally_viewer(argc,argv);
    }
    /*
     * With no arguments: the menu.  It hands over to the race by starting the
     * program again with the track on the command line and the car in OS_CAR
     * -- a clean slate for the track's own palette, materials and scene --
     * and the race comes back here the same way when it is left with ESC.
     */
    if (argc < 2 && os_game() == 2) {
        /* SCREAMER 2: the game's own menu (s2_menu3d, S2-5zq), which starts its races and has
           them come back to it.  A test switch that picks the race (OS_S2PHYS, OS_S2ROBOT,
           OS_NOMENU ...) goes straight to the track of OS_TRACK and leaves the program after it
           -- unless OS_S2MENU3D=1 asks for the game's menu all the same (the menu's tests);
           OS_S2PLAINMENU=1: the port's own plain menu (s2_menu), as before the game's was in */
        if (!s2_available()) {
            fprintf(stderr, "Screamer 2 is not in this build\n");
            return 0;
        }
        char dir[64], num[16];
        int track = getenv("OS_TRACK") ? atoi(getenv("OS_TRACK")) : 1;
        const int straight = getenv("OS_NOMENU") || getenv("OS_S2PHYS") || getenv("OS_S2ROBOT") || getenv("OS_S2SCRIPT") || getenv("OS_SNDWAV")
                          || getenv("OS_FRAMELOG") || getenv("OS_SNDLOG") || !strcmp(SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "", "dummy")
                          || (getenv("SDL_VIDEODRIVER") && !strcmp(getenv("SDL_VIDEODRIVER"), "dummy") && !getenv("OS_S2MENU_SHOT"));
        const char *m3 = getenv("OS_S2MENU3D");
        if ((m3 && atoi(m3) != 0) || (!straight && !getenv("OS_S2PLAINMENU") && !(m3 && atoi(m3) == 0))) { s2_menu3d(); return 0; }
        if (straight) { if (getenv("OS_FROM_RACE")) return 0; }
        else { track = s2_menu(); if (!track) return 0; setenv("OS_FROM_MENU", "1", 1); }
        if (track < 1 || track > 7) track = 1;
        snprintf(dir, sizeof dir, "build/dec/MAP%d", track);
        snprintf(num, sizeof num, "%d", track);
        os_next(3, dir, num);
        return 0;
    }
    if (argc < 2) {
        int track = 1, car = 0;
        int what = 0;
        if (getenv("OS_CYCLETEST")) {            /* a test: menu -> race -> menu ... n times, then how much memory is held */
            int n = getenv("OS_CYCLE_AT") ? atoi(getenv("OS_CYCLE_AT")) : 0;
            char v[16];
            FILE *f = fopen("/proc/self/statm", "r");
            long pages = 0, res = 0;
            if (f) { if (fscanf(f, "%ld %ld", &pages, &res) != 2) res = 0; fclose(f); }
            printf("cycle %d: %ld MB held\n", n, res * 4096 / 1048576);
            fflush(stdout);
            if (n >= atoi(getenv("OS_CYCLETEST"))) return 0;
            snprintf(v, sizeof v, "%d", n + 1);
            setenv("OS_CYCLE_AT", v, 1);
        }
        if (!getenv("OS_INTRO_DONE") && !getenv("OS_NOINTRO") && !getenv("OS_MENU_SHOT")
            && !getenv("OS_MENU_KEYS") && !getenv("OS_CHAMP") && !getenv("OS_FROM_RACE")
            && !(os_both_games() && !getenv("OS_GAME_CHOSEN")))      /* (both games: the page that chooses comes first) */
            what = 2;                            /* 0x10092: the intro comes before the menu */
        else what = menu_run(&track, &car);
        if (!what) return 0;
        if (what == 2) {
            /* 0x277af: the track goes round the six, one on every time */
            save_load();
            g_save.intro = (g_save.intro + 1) % 6;
            save_write();
            track = g_save.intro + 1;
            setenv("OS_INTRO", "1", 1);
        } else unsetenv("OS_INTRO");
        setenv("OS_INTRO_DONE", "1", 1);
        char dir[64], num[16], carnum[16];
        /* 0x2a264: a track over 6 is that track less 6 with the reversed option on */
        snprintf(dir, sizeof dir, "build/dec/MAP%d%s", track > 6 ? track - 6 : track, track > 6 ? "I" : "");
        snprintf(num, sizeof num, "%d", track > 6 ? track - 6 : track);
        snprintf(carnum, sizeof carnum, "%d", car);
        setenv("OS_CAR", carnum, 1);
        setenv("OS_FROM_MENU", "1", 1);
        if (what != 2 && !loading_show(track > 6 ? track - 6 : track)) return 0;
        res_started();           /* handing over is not dying: the mark must not outlive this part */
        os_next(3, dir, num);
        return 0;
    }
    const char *data  = (argc > 1) ? argv[1] : "build/dec/MAP1";
    int track         = (argc > 2) ? atoi(argv[2]) : 1;
    if (getenv("OS_MODE"))                       /* cones | slalom */
        g_mode = !strcmp(getenv("OS_MODE"), "cones") ? MODE_CONES
               : !strcmp(getenv("OS_MODE"), "slalom") ? MODE_SLALOM
               : !strcmp(getenv("OS_MODE"), "attack") ? MODE_ATTACK : 1;
    /* 0x2a264: the lap to beat is the track's record -- in the normal game and
       the championship; the special modes get 0 */
    save_load();
    g_intro = getenv("OS_INTRO") != NULL;
    if (g_intro) {                               /* 0x27710: mode 0x100, no options, LOGOL.SPR for sprites */
        g_mode = 1;
        g_spr_file = "build/dec/GRAF/LOGOL.SPR";
        g_fnt_file = "build/dec/GRAF/ATTRL.FNT";      /* the credits have their own font file */
    }
    if (getenv("OS_CHEAT") && !g_intro) g_cheat = atoi(getenv("OS_CHEAT"));
    const int records_ok = (!getenv("OS_DRIVE_DEMO") || getenv("OS_RECORDTEST")) && !getenv("OS_REPLAYFILE") && !g_intro;   /* the robot's laps are not records */
    g_record_lap = g_record_shown = (g_mode == 1 && track >= 1 && track <= 6) ? g_save.t[track - 1].lap[0] : 0.0f;
    const char *shot  = (argc > 4 && strcmp(argv[3], "--shot") == 0)
                        ? argv[4] : NULL;
    float t0          = (argc > 5) ? (float)atof(argv[5]) : 0.0f;
    float cam_height  = (argc > 6) ? (float)atof(argv[6]) : 600.0f;
    if (argc > 7) g_layer = atoi(argv[7]);
    char gfxdir[512];
    /* the DETAIL option; OS_DETAIL=0..3 for one run */
    g_detail = getenv("OS_DETAIL") ? atoi(getenv("OS_DETAIL")) & 3 : g_cfg.detail & 3;
    /* the track's set is the DETAIL's, not the picture's size, in STARTL and STARTH alike (0x131ca):
       MAPnL only at LOW, MAPnH (more scenery) at MID and above */
    if (os_game() == OS_GAME_SCREAMER) {
        snprintf(gfxdir, sizeof gfxdir, "build/dec/MAP%dH/MAP%d.UNR", track, track);
        const int full = g_detail > 0 && os_exists(gfxdir);
        if (g_detail > 0 && !full) fprintf(stderr, "GFX/MAP%dH.DAT is not there: the track is drawn as at LOW detail\n", track);
        snprintf(gfxdir, sizeof gfxdir, "build/dec/MAP%d%c", track, full ? 'H' : 'L');
    }
    if (os_game() == 2) {
        /* SCREAMER 2: MAP<track><L|H><look><colours> (0x2e676).  The look is the track's
           condition & 1 (see g_s2_cond; tracks 5 and 7 have look 0 only); colours 1 = 256.
           OS_COND=0..2 until there is a menu to choose it. */
        g_s2_cond = getenv("OS_COND") ? atoi(getenv("OS_COND")) : 0;
        if (g_s2_cond < 0 || g_s2_cond > 2) g_s2_cond = 0;
        if (g_s2_cond == 1 && (track == 5 || track == 7)) g_s2_cond = 0;      /* (they have no look 1) */
        /* the track's set is the DETAIL's, not the picture's size (0x2e676): L only at detail 0,
           H otherwise.  The two sets are different pieces: other objects on the road itself, so
           other ground under the car.  OS_S2SET=L|H for one of them; L too when there is no H
           container.  A race from the game's menu has the menu's own LEVEL OF DETAIL (the
           record's 0x130c54); ULTRA, the port's, goes on from its highest. */
        const int menu_detail = s2_menu_detail();
        if (!getenv("OS_DETAIL") && menu_detail >= 0 && !(menu_detail == 2 && g_detail == 3)) g_detail = menu_detail;
        {
            char set = getenv("OS_S2SET") ? getenv("OS_S2SET")[0] : g_detail > 0 ? 'H' : 'L';
            snprintf(gfxdir, sizeof gfxdir, "build/dec/MAP%d%c%d1/MAP%d.MMP", track, set, g_s2_cond & 1, track);
            if (set != 'L' && !os_exists(gfxdir)) set = 'L';
            snprintf(gfxdir, sizeof gfxdir, "build/dec/MAP%d%c%d1", track, set, g_s2_cond & 1);
        }
    }

    /* how far the DETAIL draws; OS_DRAWDIST=<units> the old test switch (no far plane, pieces
       out to that distance) */
    if (g_detail == 3) { g_far_z = 0.0f; g_drawdist = DRAWDIST_FAR; }
    else { g_far_z = g_detail == 2 ? 43808.0f : 27808.0f; g_drawdist = DRAWDIST_ORIGINAL; }
    if (getenv("OS_DRAWDIST")) { g_far_z = 0.0f; g_drawdist = (float)atof(getenv("OS_DRAWDIST")); }
    printf("detail %d: drawn to a depth of %.0f, pieces within %.0f\n", g_detail, g_far_z, g_drawdist);
    if (getenv("OS_FOG"))      g_fog      = (float)atof(getenv("OS_FOG"));
    if (getenv("OS_CULL"))     g_cull     = atoi(getenv("OS_CULL"));
    if (getenv("OS_SHOWEDGES")) g_show_edges = 1;

    char path_[600];
    snprintf(path_, sizeof path_, "%s/MAP%dOPP.SPL", data, track);
    path *r = calloc(1, sizeof(path));
    if (path_build(r, path_) != 0) return 1;

    sky sk = { 0 };
    snprintf(path_, sizeof path_, "build/dec/MAP%dL/MAP%d.BCK", track, track);
    if (os_game() == 2) snprintf(path_, sizeof path_, "%s/MAP%d.BCK", gfxdir, track);
    if (os_game() == 2 && (g_s2_cond == 2 || track == 7)) { }           /* no backdrop there */
    else if (sky_load(&sk, path_) != 0)
        fprintf(stderr, "note: no backdrop at %s\n", path_);

    snprintf(path_, sizeof path_, "%s/MAP%d.COL", gfxdir, track);
    pal_load(path_);
    snprintf(path_, sizeof path_, "%s/MAP%d.MLB", gfxdir, track);
    mlb_load(path_);
    snprintf(path_, sizeof path_, "%s/MAP%d.SMG", gfxdir, track);
    {
        FILE *f = fopen(path_, "rb");
        size_t got = f ? fread(g_smg, 1, sizeof g_smg, f) : 0;
        /* Screamer 2's table has 48 rows where Screamer's has 64.  (Not `sizeof g_smg`: the array
           has 112 rows since Screamer 2's smoke, and Screamer's file was then taken for missing --
           its smoke, shadows and glass drawn as a dark half-mix, track 4's beams too.) */
        g_have_smg = got == 64 * 256 || (os_game() == 2 && got == 48 * 256);
        if (f) fclose(f);
        if (!g_have_smg && os_game() == 2) {
            /* SCREAMER 2's track 7 has no MAP7.SMG (and the program no name for such a file:
               it must make the table itself -- not read).  Until then: the rows the shadow
               uses, 32..47, as the other tracks' files have them near enough -- the palette's
               nearest colour to 1 - 0.045 a row of each colour; the rest left as it is. */
            for (int row = 0; row < 64; row++)
                for (int i = 0; i < 256; i++) {
                    const float k = row >= 32 && row < 48 ? 1.0f - 0.045f * (float)(row - 32) : 1.0f;
                    long least = 1L << 40; int best = i;
                    for (int q = 0; q < 256 && k < 1.0f; q++) {
                        const long dr = (long)((g_pal[q] >> 16) & 255) - (long)((float)((g_pal[i] >> 16) & 255) * k),
                                   dg = (long)((g_pal[q] >> 8) & 255) - (long)((float)((g_pal[i] >> 8) & 255) * k),
                                   db = (long)(g_pal[q] & 255) - (long)((float)(g_pal[i] & 255) * k);
                        if (dr * dr + dg * dg + db * db < least) { least = dr * dr + dg * dg + db * db; best = q; }
                    }
                    g_smg[row * 256 + i] = (uint8_t)best;
                }
            g_have_smg = 1;
        }
        if (!g_have_smg) fprintf(stderr, "note: no blend table at %s\n", path_);
    }

    if (os_game() == 2) {
        int td[11];
        snprintf(path_, sizeof path_, "%s/MAP%dDAT.DTR", data, track);
        if (s2_track_data(path_, td)) {
            /* how far: TRACK_DATA's depth at the top detail, 0.8 of it below (0x2efca) */
            if (g_detail != 3 && !getenv("OS_DRAWDIST")) {
                g_far_z = (float)(int)((float)-td[0] * (g_detail == 2 ? 1.0f : 0.8f));
                g_drawdist = g_far_z * 1.2f > DRAWDIST_ORIGINAL ? g_far_z * 1.2f : DRAWDIST_ORIGINAL;   /* (the port's: pieces looked at) */
                printf("Screamer 2 track %d: drawn to a depth of %.0f\n", track, g_far_z);
            }
            g_ground_colour = g_s2_cond == 0 ? td[4] & 255 : g_s2_cond == 1 ? 0 : 0x13;
            if (os_highcolor()) {
                /* START65H 0x30476/0x30484: night clears to black, fog to
                 * RGB565 0xbdf7. TRACK_DATA's RGB triplet is the day clear. */
                const uint16_t clear = g_s2_cond == 1 ? 0 : g_s2_cond == 2 ? 0xbdf7 :
                    os_pack565(0xff000000u | (unsigned)(td[1] & 255) << 16 |
                        (unsigned)(td[2] & 255) << 8 | (unsigned)(td[3] & 255));
                g_ground_colour = (int)os_pixel565(clear);
            }
            if (!getenv("OS_S2SMGFILE")) { s2_blend_make(td + 5, td + 8); g_have_smg = 1; }   /* (the test switch: the file's table, as before) */
        }
        g_fade_on = 0;
        if (track != 7 && (g_s2_cond == 2 || (g_s2_cond == 1 && track != 4))) {
            g_fade_on = !getenv("OS_NOFADE");
            if (!os_renderer()) {
                snprintf(path_, sizeof path_, "%s/DEPTH%d.DPT", gfxdir, g_s2_cond == 2 ? 2 : 1);
                FILE *f = fopen(path_, "rb");
                size_t wanted = os_highcolor() ? sizeof g_dpt : 65536;
                int loaded = f && fread(g_dpt, 1, wanted, f) == wanted;
                if (f) fclose(f);
                if (!loaded) fprintf(stderr, "note: no distance table at %s\n", path_);
                g_fade_on &= loaded;
            }
            g_fade_near = g_s2_cond == 2 ? 0.0f : 6000.0f;
            g_fade_far  = g_s2_cond == 2 ? 25000.0f : 35000.0f;
        }
    }

    static scene sc;
    int nobj = scene_load(&sc, gfxdir, track);
    if (os_game() == 2 && nobj > 0) scene_load_cells(&sc, gfxdir, track);
    g_scene = (nobj && g_layer != 2) ? &sc : NULL;
    /* THE REVERSED TRACKS (option bit 8 of 0x1d270).  All the game does:
       the track's data comes from DATA\MAPnI.DAT instead of MAPn.DAT
       (0x13225: its own opponent lines, grid, markers, props) and the road's
       direction is turned round (0x12329: + pi on the centre points' angle).
       The pictures, the walls and the records are the ordinary track's. */
    g_reverse = strlen(data) > 0 && data[strlen(data) - 1] == 'I';
    if (g_reverse && g_scene)
        for (int i = 0; i < sc.ndir; i++) sc.dir[i].angle += (float)M_PI;
    if (os_game() == 2 && g_scene) path_from_road(r, &sc);
    path_drape(r);
    if (g_scene && !getenv("OS_NOCARS") && os_game() != 2) cars_load(gfxdir);
    if (g_scene && !getenv("OS_NOCARS") && os_game() == 2 && !getenv("OS_S2PHYS")) { s2_race_begin(track, gfxdir); s2_race_show(1.0f); }
    if (g_scene && os_game() == 2 && getenv("OS_S2PHYS")) {
        /* a test of the game's own car routines: a car on the grid, the accelerator down
           (OS_S2KEYS: letters A B L R), OS_S2PHYS frames of s2_step() (OS_S2STEP=<seconds> another); a line every 25 */
        static const int team[4] = { 0, 1, 2, 3 };
        int model[4] = { 1, 2, 3, 0 };
        if (getenv("OS_CAR")) { model[0] = (atoi(getenv("OS_CAR")) % 5 + 5) % 5; for (int t = 1; t < 4; t++) model[t] = (model[0] + t) % 4; }
        const char *keys = getenv("OS_S2KEYS") ? getenv("OS_S2KEYS") : "A";
        const int frames = atoi(getenv("OS_S2PHYS"));
        const int ncars = getenv("OS_S2CARS") ? atoi(getenv("OS_S2CARS")) : 1;
        if (getenv("OS_DIFF")) s2_level = atoi(getenv("OS_DIFF")) < 0 ? 0 : atoi(getenv("OS_DIFF")) > 2 ? 2 : atoi(getenv("OS_DIFF"));   /* 0 pro, 1 normal, 2 rookie (the port starts in rookie) */
        if (!s2_race_start(track, g_s2_cond, ncars, team, model)) { fprintf(stderr, "screamer 2: the race did not start\n"); return 1; }
        if (getenv("OS_S2AT")) { int x = 0, y = 0; float h = 0; sscanf(getenv("OS_S2AT"), "%d,%d,%f", &x, &y, &h); s2_put(0, x, y, h); }   /* a test: the car put somewhere, facing h */
        if (getenv("OS_S2AIR")) {                    /* a test: "height,speed,gap,turn": car 0 in the air, car 1 behind it
                                                        by `gap`, turned by `turn`, thrown at it at `speed` units a second */
            int hgt = 2000; float v = 3000.0f, gap = 1700.0f, turn = 0.0f;
            const float st = getenv("OS_S2STEP") ? (float)atof(getenv("OS_S2STEP")) : s2_step();
            sscanf(getenv("OS_S2AIR"), "%d,%f,%f,%f", &hgt, &v, &gap, &turn);
            s2_put(0, 0, 0, 0.0f); s2_put(1, 150, (int)gap, turn);
            s2_throw(0, hgt, 0.0f, st); s2_throw(1, hgt, v, st);
        }
        if (getenv("OS_S2WHY")) {                    /* a test: every piece whose circle holds the point, and how its faces take it */
            int x = 0, y = 0;
            sscanf(getenv("OS_S2WHY"), "%d,%d", &x, &y);
            for (int o = 0; o < g_scene->count; o++) {
                const scene_object *so = &g_scene->obj[o];
                const mesh *mm = so->m;
                if (!mm) continue;
                const int ox = (int)so->x, oh = (int)so->z, oz = (int)so->y, dx = x - ox, dz = y - oz;
                const int bx = dx - (int)mm->bound_cx, bz = dz - (int)mm->bound_cz, br = (int)mm->bound_r;
                if (bz * bz + bx * bx > br * br) continue;
                const float turn = (float)so->t * 0.0009765625f * 3.14159274f;
                const int px = (int)((float)dx * cosf(turn) + (float)dz * sinf(turn)) + ox, pz = (int)((float)dz * cosf(turn) - (float)dx * sinf(turn)) + oz;
                printf("piece %d (object V%d) run %d, listed in cell %d,%d (its place's cell %d,%d; the point's %d,%d), %d faces in its list:", o, so->v, so->layer,
                       so->cell & 255, so->cell >> 8, (ox + 0x100000) >> 13, (oz + 0x100000) >> 13, (x + 0x100000) >> 13, (y + 0x100000) >> 13, mm->ncoll);
                for (int k = 0; k < mm->ncoll; k++) {
                    const int f = mm->coll[k];
                    if (f < 0) { printf(" -"); continue; }
                    int pos = 0, neg = 0;
                    for (int j = 0; j < mm->ncorner[f]; j++) {
                        const vec3 *a = &mm->vert[mm->idx[f][j]], *b = &mm->vert[mm->idx[f][(j + 1) % mm->ncorner[f]]];
                        const int va[3] = { (int)a->x + ox, 0, (int)a->z + oz }, vb[3] = { (int)b->x + ox, 0, (int)b->z + oz };
                        const int e = s2_edge(va, vb, px, pz);
                        if (e > 0) pos++; else if (e < 0) neg++;
                    }
                    printf(" %s", !neg ? "IN" : !pos ? "in-the-other-way-round" : "out");
                }
                printf("\n");
            }

            return 0;
        }
        if (!getenv("OS_S2HOLD")) s2_go();
        if (getenv("OS_S2DUMP")) s2_dump(getenv("OS_S2DUMP"));                 /* (OS_S2HOLD: the game's own three seconds on the grid) */
        if (getenv("OS_S2PEEK")) { unsigned from = 0; int n = 8; sscanf(getenv("OS_S2PEEK"), "%x,%d", &from, &n); s2_peek(0, from, n); }
        /* a test: OS_S2SCRIPT=<file>, a line a frame "step raw accelerate brake left right" (as read
           out of the original running: NOTES2 S2-5w), OS_S2CLOCK the clock to start from; every
           frame's cars are printed */
        if (getenv("OS_S2SCRIPT")) {
            FILE *sf = fopen(getenv("OS_S2SCRIPT"), "r");
            float step, raw; int a, b, l, r, f = 0;
            if (getenv("OS_S2CLOCK")) s2_clock_set((float)atof(getenv("OS_S2CLOCK")));
            if (getenv("OS_VIEW")) s2_view(g_s2_views[atoi(getenv("OS_VIEW")) % 5]);
            while (sf && fscanf(sf, "%f %f %d %d %d %d", &step, &raw, &a, &b, &l, &r) == 6) {
                s2_car_state c;
                s2_controls(a, b, l, r, 0, 0);
                s2_frame_times(raw);
                s2_frame(step);
                if (getenv("OS_S2ASKLOG")) s2_peek(0, 0x150, 5);
                if (getenv("OS_S2CAMLOG")) { s2_camera_state v; s2_camera(&v); printf("C %d camera at %d %d %d angles %.4f %.4f %.4f\n", f, v.x, v.height, v.y, (double)v.angle[0], (double)v.angle[1], (double)v.angle[2]); }
                printf("F %d", f++);
                for (int k = 0; k < ncars; k++) { s2_car(k, &c); printf(" | %d %d %d %.4f %.2f %.5f %.5f", c.x, c.height, c.y, (double)c.angle[1], (double)c.speed, (double)c.angle[0], (double)c.angle[2]); }
                printf("\n");
            }
            return 0;
        }
        for (int f = 0; f <= frames; f++) {
            s2_car_state c;
            if (f % (getenv("OS_S2EVERY") ? atoi(getenv("OS_S2EVERY")) : 25) == 0) {
                if (getenv("OS_S2STATE")) s2_state();
                s2_car(0, &c);
                printf("s2 %4d  at %7d %7d  height %6d  heading %6.3f  tilt %6.3f %6.3f  speed %8.2f  gear %d  rpm %6.0f  steer %5.2f  look %04x\n",
                       f, c.x, c.y, c.height, c.angle[1], c.angle[0], c.angle[2], c.speed, c.gear, c.rpm, c.steer, c.look);
                for (int k = 1; k < ncars; k++) {
                    s2_car(k, &c);
                    printf("   car %d  at %7d %7d  height %6d  heading %6.3f  speed %8.2f  gear %d\n", k, c.x, c.y, c.height, c.angle[1], c.speed, c.gear);
                }
                s2_car(0, &c);
                if (getenv("OS_S2WHEELS"))
                    printf("        wheels on the ground %d %d %d %d  ground at %d %d %d %d  kinds %d %d %d %d\n", c.wheel_down[0], c.wheel_down[1],
                           c.wheel_down[2], c.wheel_down[3], c.wheel_ground[0], c.wheel_ground[1], c.wheel_ground[2], c.wheel_ground[3],
                           c.wheel_kind[0], c.wheel_kind[1], c.wheel_kind[2], c.wheel_kind[3]);
            }
            if (getenv("OS_S2TRACE") && f < atoi(getenv("OS_S2TRACE"))) {
                unsigned from = 0x574; int n = 28;
                if (getenv("OS_S2PEEK")) sscanf(getenv("OS_S2PEEK"), "%x,%d", &from, &n);
                printf("frame %d\n", f); s2_peek(getenv("OS_S2PEEKCAR") ? atoi(getenv("OS_S2PEEKCAR")) : 0, from, n);
            }
            if (getenv("OS_S2PLAN")) {                   /* a test: "A:4,AL:0.6,A:3" = keys for so many seconds, one after another */
                static char now[16];
                const float tnow = (float)f * (getenv("OS_S2STEP") ? (float)atof(getenv("OS_S2STEP")) : s2_step());
                float from = 0.0f;
                for (const char *p = getenv("OS_S2PLAN"); *p; ) {
                    char k[16] = ""; float d = 0.0f; int n = 0;
                    if (sscanf(p, "%15[^:]:%f%n", k, &d, &n) < 2) break;
                    if (tnow >= from) snprintf(now, sizeof now, "%s", k);
                    from += d; p += n; if (*p == ',') p++;
                }
                keys = now;
            }
            if (getenv("OS_S2KEYS2") && (float)f * (getenv("OS_S2STEP") ? (float)atof(getenv("OS_S2STEP")) : s2_step()) >= (float)atof(getenv("OS_S2KEYS2AT") ? getenv("OS_S2KEYS2AT") : "0")) keys = getenv("OS_S2KEYS2");   /* a test: other keys from so many seconds on */
            s2_controls(strchr(keys, 'A') != NULL, strchr(keys, 'B') != NULL, strchr(keys, 'L') != NULL, strchr(keys, 'R') != NULL, 0, 0);
            s2_frame(getenv("OS_S2STEP") ? (float)atof(getenv("OS_S2STEP")) : s2_step());
            if (getenv("OS_S2LOG")) {                    /* every frame, every car: place, speed; "touched" */
                printf("f %d touch %d", f, s2_touched());
                for (int k = 0; k < ncars; k++) { s2_car(k, &c); printf(" | %d %d %.1f", c.x, c.y, (double)c.speed); }
                printf("\n");
            }
            if (getenv("OS_S2LOG")) {                    /* every frame, every car: place, speed, "touched" */
                printf("f %d touch %d", f, s2_touched());
                for (int k = 0; k < ncars; k++) { s2_car(k, &c); printf(" | %d %d %.1f", c.x, c.y, c.speed); }
                printf("\n");
            }
        }
        return 0;
    }
    if (g_scene && g_ncar >= 0 && car_mesh_ok[0]) {
        g_nspec = cars_dtr_load(g_spec, CAR_SPECS_MAX, "build/dec/GEN/CARS.DTR");
        if (g_nspec == 0) fprintf(stderr, "note: no build/dec/GEN/CARS.DTR -- no driving\n");
        guides_build(r);
        walls_prepare();
        snprintf(path_, sizeof path_, "%s/MAP%d.MRK", data, track);
        markers_load(path_);
        if (g_mode == MODE_SLALOM) gates_load(data, track);
        hud_load();
        sound_load(data, track);
        snprintf(path_, sizeof path_, "%s/MAP%d%c.DTR", data, track, 'A' + difficulty());
        track_data_load(path_);
        markers_reset();
        player_car(r, getenv("OS_CAR") ? atoi(getenv("OS_CAR")) : 0);
        opponents_init(r, data, track);
        smoke_init(gfxdir);
        props_init(r, data, gfxdir, track);
        attack_init(track);
        if (g_mode == MODE_ATTACK) race_restart(r);        /* the grid place goes by the recording */
        anims_init(data, gfxdir, track);
        trackside_init(data, track);
    }

    lens_set(os_game() != OS_GAME_RALLY, getenv("OS_FOCAL") ? (float)atof(getenv("OS_FOCAL")) : GAME_FOCAL);
    g_focal_y = g_focal_x / (float)g_yd * video_y_scale();
    float base_pitch = -0.10f;

    fb  = malloc(sizeof *fb       * FB_MAXW * (FB_MAXH + TALL_ROWS));     /* (the biggest: the size can change as it runs) */
    zb  = malloc(sizeof(float)    * FB_MAXW * (FB_MAXH + TALL_ROWS));
    idb = malloc(sizeof(int16_t)  * FB_MAXW * (FB_MAXH + TALL_ROWS));
    if (g_s == 2 && (!fb || !zb || !idb)) res_fail("no memory for the bigger picture");

    /* OS_WALLCHECK=1: for every wall segment, is the track really there just
       inside it?  The collision only works if the drivable area reaches the
       wall line (to within the 30 units a corner is put back by). */
    if (getenv("OS_WALLCHECK") && g_scene) {
        int bad = 0;
        for (int i = 0; i < g_scene->nwall; i++) {
            const scene_wall *w = &g_scene->wall[i];
            float nx = cosf(w->angle), ny = -sinf(w->angle);
            int in30 = on_track(w->x - nx * 30.0f, w->y - ny * 30.0f);
            int out30 = on_track(w->x + nx * 30.0f, w->y + ny * 30.0f);
            int in200 = on_track(w->x - nx * 200.0f, w->y - ny * 200.0f);
            int out200 = on_track(w->x + nx * 200.0f, w->y + ny * 200.0f);
            if (!(in30 || out30) || in200 == out200) {
                if (bad < 12)
                    printf("wall %d at (%.0f, %.0f): track at -200 %d, -30 %d, +30 %d, +200 %d\n",
                           i, w->x, w->y, in200, in30, out30, out200);
                bad++;
            }
        }
        printf("wall check: %d of %d segments do not have the track edge on them\n",
               bad, g_scene->nwall);
    }

    /* OS_WHATAT=x,y: every piece with a floor over that point */
    if (getenv("OS_WHATAT") && g_scene) {
        float wx = 0, wy = 0;
        sscanf(getenv("OS_WHATAT"), "%f,%f", &wx, &wy);
        for (int o = 0; o < g_scene->count; o++) {
            const scene_object *so = &g_scene->obj[o];
            if (!so->m) continue;
            float dx = so->x - wx, dy = so->y - wy;
            if (dx * dx + dy * dy > so->radius * so->radius) continue;
            if (piece_covers(so, wx, wy))
                printf("at (%.0f, %.0f): V%d  run %d  pos (%.0f, %.0f) height %.0f  "
                       "%d faces, first material %d\n", wx, wy, so->v, so->layer,
                       so->x, so->y, so->z, so->m->nface, so->m->material[0] / 16);
        }
    }

    /* OS_MATDUMP=<routine>: every piece with a face of that material routine (160 = reflection) */
    if (getenv("OS_MATDUMP") && g_scene) {
        const int want = atoi(getenv("OS_MATDUMP"));
        for (int o = 0; o < g_scene->count; o++) {
            const scene_object *so = &g_scene->obj[o];
            if (!so->m) continue;
            int n = 0, mi = -1;
            for (int f = 0; f < so->m->nface; f++) {
                const int k = so->m->material[f] / 16;
                if (k >= 0 && k < MAT_MAX && g_mat[k].type == want) { n++; mi = k; }
            }
            if (n) printf("matdump: V%d run %d pos (%.0f, %.0f) height %.0f heading %d: %d of %d faces, material %d (%dx%d), flags 0x%x, normals %d\n",
                          so->v, so->layer, so->x, so->y, so->z, so->t, n, so->m->nface, mi, g_mat[mi].su, g_mat[mi].sv, so->m->nblock > 0 ? so->m->block[0].flags : 0, so->m->nblock > 0 ? so->m->block[0].has_vnormal : 0);
        }
    }
    /* OS_FLATDUMP=1: every small flat piece (four faces at most, all its corners at one height) */
    if (getenv("OS_FLATDUMP") && g_scene) {
        for (int o = 0; o < g_scene->count; o++) {
            const scene_object *so = &g_scene->obj[o];
            const mesh *mm = so->m;
            if (!mm || mm->nface > 4 || mm->nvert <= 0) continue;
            float lo = 1e9f, hi = -1e9f, w0 = 1e9f, w1 = -1e9f, l0 = 1e9f, l1 = -1e9f;
            for (int v = 0; v < mm->nvert; v++) {
                if (mm->vert[v].y < lo) lo = mm->vert[v].y; if (mm->vert[v].y > hi) hi = mm->vert[v].y;
                if (mm->vert[v].x < w0) w0 = mm->vert[v].x; if (mm->vert[v].x > w1) w1 = mm->vert[v].x;
                if (mm->vert[v].z < l0) l0 = mm->vert[v].z; if (mm->vert[v].z > l1) l1 = mm->vert[v].z;
            }
            if (hi - lo > 4.0f) continue;
            const int k = mm->material[0] / 16;
            printf("flatdump: V%d run %d pos (%.0f, %.0f) height %.0f+%.0f heading %d: %d faces, %.0f x %.0f, material %d routine %d (%dx%d)\n",
                   so->v, so->layer, so->x, so->y, so->z, lo, so->t, mm->nface, w1 - w0, l1 - l0, k,
                   k >= 0 && k < MAT_MAX ? g_mat[k].type : -1, k >= 0 && k < MAT_MAX ? g_mat[k].su : 0, k >= 0 && k < MAT_MAX ? g_mat[k].sv : 0);
        }
    }
    /* OS_HOLES=1: walk the whole lap looking for HOLES in the drivable area --
       points that are off the track but have track on both sides of them
       across the road.  A hole is an invisible wall. */
    /* OS_STACKED=1: where do drivable faces lie one over another?  There the
       game's "first one found" (track_under) and any other rule can disagree.
       Every drivable face over each point of a grid across the road is
       measured against the game's answer. */
    if (getenv("OS_STACKED") && g_scene) {
        int points = 0, stacked = 0, shown = 0;
        float worst = 0.0f;
        for (int i = 0; i < r->count; i++) {
            int j = (i + 1) % r->count;
            float hx = r->p[j][0] - r->p[i][0], hy = r->p[j][1] - r->p[i][1];
            float hl = sqrtf(hx * hx + hy * hy);
            if (hl < 1.0f) continue;
            float sx = hy / hl, sy = -hx / hl;
            for (float d = -1500.0f; d <= 1500.0f; d += 100.0f) {
                float x = r->p[i][0] + sx * d, y = r->p[i][1] + sy * d, first;
                if (!track_under(x, y, 1, &first)) continue;
                points++;
                float far = 0.0f;
                for (int o = 0; o < g_scene->count; o++) {
                    const scene_object *so = &g_scene->obj[o];
                    const mesh *mm = so->m;
                    if (so->layer != 0 || !mm) continue;
                    float c = cosf(so->yaw), sn = sinf(so->yaw);
                    float lx = (x - so->x) * c + (y - so->y) * sn, lz = -(x - so->x) * sn + (y - so->y) * c;
                    for (int f = 0; f < mm->nface; f++) {
                        int nc = mm->ncorner[f], pos = 0, neg = 0;
                        if (fabsf(mm->normal[f].y) < 0.05f) continue;
                        for (int k = 0; k < nc; k++) {
                            const vec3 *a = &mm->vert[mm->idx[f][k]], *b = &mm->vert[mm->idx[f][(k + 1) % nc]];
                            float cr = (b->x - a->x) * (lz - a->z) - (b->z - a->z) * (lx - a->x);
                            if (cr > 0) pos++; else if (cr < 0) neg++;
                        }
                        if (pos && neg) continue;
                        const vec3 *v0 = &mm->vert[mm->idx[f][0]];
                        float h = so->z + v0->y - ((lx - v0->x) * mm->normal[f].x + (lz - v0->z) * mm->normal[f].z) / mm->normal[f].y;
                        if (fabsf(h - first) > fabsf(far)) far = h - first;
                    }
                }
                if (fabsf(far) > 60.0f) {
                    stacked++;
                    if (shown++ < 12)
                        printf("stacked: t=%d  (%.0f, %.0f)  the game stands at %.0f, another drivable face is %+.0f from it\n",
                               i, x, y, first, far);
                }
                if (fabsf(far) > fabsf(worst)) worst = far;
            }
        }
        printf("drivable faces one over another: %d of %d points (more than 60 units apart); furthest %+.0f\n",
               stacked, points, worst);
    }

    if (getenv("OS_HOLES")) {
        int holes = 0;
        for (int i = 0; i < r->count; i++) {
            int j = (i + 1) % r->count;
            float hx = r->p[j][0] - r->p[i][0], hy = r->p[j][1] - r->p[i][1];
            float hl = sqrtf(hx * hx + hy * hy);
            if (hl < 1.0f) continue;
            float sx = hy / hl, sy = -hx / hl;
            for (int q = 0; q < 4; q++) {                 /* four lines per sample */
                float bx = r->p[i][0] + hx * q / 4.0f, by = r->p[i][1] + hy * q / 4.0f;
                int state = 0, first = 0;                  /* 0 before, 1 on, 2 gap */
                float gap_at = 0.0f;
                for (float d = -5000.0f; d <= 5000.0f; d += 20.0f) {
                    int on = on_track(bx + sx * d, by + sy * d);
                    if (on && state == 2 && !first) {
                        printf("hole: t=%d  at (%.0f, %.0f), %.0f units from the "
                               "driving line, %.0f wide\n", i, bx + sx * gap_at,
                               by + sy * gap_at, gap_at, d - gap_at);
                        holes++; first = 1;
                    }
                    if (on) state = 1;
                    else if (state == 1) { state = 2; gap_at = d; }
                }
            }
        }
        printf("holes in the drivable area: %d\n", holes);
    }

    /* OS_TRACKMASK=x,y,half: print a map of on_track() round a point, one
       character per 150 units ('#' on the track, '.' off, 'W' near a wall
       segment's middle).  For finding invisible walls and holes. */
    if (getenv("OS_TRACKMASK")) {
        float mx = 0, my = 0, half = 6000;
        sscanf(getenv("OS_TRACKMASK"), "%f,%f,%f", &mx, &my, &half);
        for (float y = my + half; y >= my - half; y -= half / 23.0f) {
            for (float x = mx - half; x <= mx + half; x += half / 47.0f) {
                char ch = on_track(x, y) ? '#' : '.';
                const scene_wall *w = nearest_wall(x, y);
                if (w && fabsf(w->x - x) < half / 47.0f && fabsf(w->y - y) < half / 23.0f) ch = 'W';
                if (fabsf(x - mx) < half / 94.0f && fabsf(y - my) < half / 46.0f) ch = '@';
                putchar(ch);
            }
            putchar('\n');
        }
    }

    if (shot) {
        camera cam = { 0 };
        path_at(r, t0, cam_height, &cam);
        cam.pitch = base_pitch;
        /* OS_OVERHEAD=<h>: the same spot from h units up, looking down */
        if (getenv("OS_OVERHEAD")) {
            cam.z += (float)atof(getenv("OS_OVERHEAD")) - cam_height;
            cam.pitch = -1.45f;
        }
        /* OS_POS=x,y,z puts the shot camera at an exact spot (the numbers the
           `I` key prints), instead of on the lap */
        if (getenv("OS_POS"))
            sscanf(getenv("OS_POS"), "%f,%f,%f", &cam.x, &cam.y, &cam.z);
        if (g_s2_on && getenv("OS_S2RUN")) {
            /* SCREAMER 2: OS_S2RUN=<frames> of the race first (OS_S2KEYS: letters A B L R held),
               then the picture from behind the player's car (OS_S2LOOK=<car> another's) */
            const char *keys = getenv("OS_S2KEYS") ? getenv("OS_S2KEYS") : "A";
            s2_car_state c;
            if (getenv("OS_S2AT")) { int x = 0, y = 0; float hd = 0; sscanf(getenv("OS_S2AT"), "%d,%d,%f", &x, &y, &hd); s2_put(0, x, y, hd); }   /* (the player's car put there first) */
            if (getenv("OS_VIEW")) s2_view(g_s2_views[atoi(getenv("OS_VIEW")) % 5]);
            if (getenv("OS_S2SCRIPT")) {             /* a race recorded from the original (tools/s2replay.py), then the picture */
                FILE *sf = fopen(getenv("OS_S2SCRIPT"), "r");
                float step, raw; int ka, kb, kl, kr;
                if (getenv("OS_S2CLOCK")) s2_clock_set((float)atof(getenv("OS_S2CLOCK")));
                while (sf && fscanf(sf, "%f %f %d %d %d %d", &step, &raw, &ka, &kb, &kl, &kr) == 6) {
                    s2_controls(ka, kb, kl, kr, 0, 0);
                    s2_frame_times(raw); s2_frame(step); s2_race_read();
                }
                if (sf) fclose(sf);
            }
            else
            for (int f = atoi(getenv("OS_S2RUN")), f0 = f; f > 0; f--) {
                if (getenv("OS_S2PLAN")) {                   /* (as OS_S2PHYS takes it: "A:4,AR:2" -- keys for so many seconds) */
                    static char now[16];
                    const float tnow = (float)(f0 - f) * s2_step();
                    float from = 0.0f;
                    for (const char *p = getenv("OS_S2PLAN"); *p; ) {
                        char k[16] = ""; float d = 0.0f; int n = 0;
                        if (sscanf(p, "%15[^:]:%f%n", k, &d, &n) < 2) break;
                        if (tnow >= from) snprintf(now, sizeof now, "%s", k);
                        from += d; p += n; if (*p == ',') p++;
                    }
                    keys = now;
                }
                if (getenv("OS_S2PAD")) {                    /* a test: OS_S2PAD="throttle,brake,steer" held, as a controller's (with OS_PADTEST6 for one there) */
                    float th = 0.0f, br = 0.0f, st = 0.0f;
                    sscanf(getenv("OS_S2PAD"), "%f,%f,%f", &th, &br, &st);
                    s2_controls_pad(th, br, st, 0, 0);
                } else {
                    s2_controls(strchr(keys, 'A') != NULL, strchr(keys, 'B') != NULL, strchr(keys, 'L') != NULL, strchr(keys, 'R') != NULL, 0, 0);
                }
                s2_race_step();
            }
            s2_race_show(1.0f);
            if (getenv("OS_S2GHOSTLOG")) s2_race_leave();        /* (a test of time attack's ghost) */
            s2_car(getenv("OS_S2LOOK") ? atoi(getenv("OS_S2LOOK")) % g_s2_on : 0, &c);
            s2_camera_show(&cam, 1.0f);
            if (getenv("OS_S2ORBIT") || getenv("OS_S2LOOK")) {
                cam.yaw = atan2f(-cosf(c.angle[1]), sinf(c.angle[1]));
                cam.x = (float)c.x - cosf(cam.yaw) * 1300.0f; cam.y = (float)c.y - sinf(cam.yaw) * 1300.0f;
                cam.z = (float)c.height + 550.0f;
                cam.pitch = -0.274f; cam.roll = 0.0f; g_hide = NULL;
            }
            if (getenv("OS_S2ANIMLOOK")) {       /* a test: OS_S2ANIMLOOK=<row>,<degrees>,<distance>,<height>: look at that animation's object */
                int row = 0; float deg = 0.0f, far_ = 3000.0f, up = 300.0f;
                sscanf(getenv("OS_S2ANIMLOOK"), "%d,%f,%f,%f", &row, &deg, &far_, &up);
                if (row >= 0 && row < 40 && g_s2_anim_is[row].on) {
                    const s2_anim *an = &g_s2_anim_is[row].s;
                    cam.yaw = deg * (float)M_PI / 180.0f;
                    cam.x = an->x - cosf(cam.yaw) * far_; cam.y = an->y - sinf(cam.yaw) * far_; cam.z = an->height + up;
                    cam.pitch = -atanf(up / far_); cam.roll = 0.0f; g_hide = NULL;
                    printf("animation %d \"%s\" at %.0f %.0f height %.0f, heading %.2f, climb %.3f\n", row, an->name, (double)an->x, (double)an->y, (double)an->height, (double)an->heading, (double)an->climb);
                } else { printf("animation %d is not to be seen now; those that are:", row); for (int k = 0; k < 40; k++) if (g_s2_anim_is[k].on) printf(" %d %s", k, g_s2_anim_is[k].s.name); printf("\n"); }
            }
            if (getenv("OS_S2ORBIT")) {          /* OS_S2ORBIT=<degrees round the car>,<distance>,<height> */
                float deg = 90.0f, far_ = 1500.0f, up = 200.0f;
                sscanf(getenv("OS_S2ORBIT"), "%f,%f,%f", &deg, &far_, &up);
                cam.yaw += deg * (float)M_PI / 180.0f;
                cam.x = (float)c.x - cosf(cam.yaw) * far_; cam.y = (float)c.y - sinf(cam.yaw) * far_;
                cam.z = (float)c.height + up;
                cam.pitch = -atan2f(up - 100.0f, far_);
            }
            printf("s2: car at %d %d height %d, speed %.1f, gear %d, road kinds under the wheels %d %d %d %d, look %04x\n", c.x, c.y, c.height, c.speed, c.gear,
                   c.wheel_kind[0], c.wheel_kind[1], c.wheel_kind[2], c.wheel_kind[3], c.look);
        }
        if (getenv("OS_HEADING"))
            cam.yaw = (float)atof(getenv("OS_HEADING")) * (float)M_PI / 180.0f;
        if (getenv("OS_YAW"))   cam.yaw   += (float)atof(getenv("OS_YAW")) * (float)M_PI / 180.0f;
        if (getenv("OS_PITCH")) cam.pitch  = (float)atof(getenv("OS_PITCH")) * (float)M_PI / 180.0f;
        s2_render(&cam, &sk);
        if (g_s2_on && getenv("OS_S2RUN") && !getenv("OS_NOHUD") && !getenv("OS_S2ORBIT")) {
            if (getenv("OS_S2SPRITES")) {             /* a test: the sprites from number n on, each with its number */
                int n = atoi(getenv("OS_S2SPRITES")), x = 4, y = 4, tall = 0;
                for (; n < g_nspr; n++) {
                    char num[8];
                    const int w = g_spr[n].w / g_s + 14, hh = g_spr[n].h / g_s + 2;
                    if (x + w > 316) { x = 4; y += tall + 2; tall = 0; }
                    if (y + hh > 196) break;
                    hud_sprite_draw(x - g_spr[n].ox / g_s, y - g_spr[n].oy / g_s, n);
                    snprintf(num, sizeof num, "%d", n);
                    hud_text(x + g_spr[n].w / g_s + 1, y, num, 3, 1, 1);
                    x += w + 8; if (hh > tall) tall = hh;
                }
            }
            else s2_flat_rows(s2_hud_draw, 10.0f);                  /* (long enough for the dial to have settled) */
        }
        if (getenv("OS_INSPECT")) describe_under_crosshair();
        write_ppm(shot);
        return 0;
    }

    SDL_Renderer *ren = NULL;
    SDL_Window *win = sys_window(&ren);
    if (!win || !ren) return 1;
    SDL_Texture *tex = sys_texture(FB_W, FB_H);
    (void)tex;

    if (os_once(3))
        printf("\nCONTROLS\n"
               "  %s / %s   accelerate / brake      %s / %s  steer\n"
               "  %s / %s   gear up / down (manual cars); A / Z too\n"
               "  game controller: stick or d-pad steer, triggers or A / B accelerate / brake,\n"
               "                   shoulders change gear, Y next view, START enter, BACK escape\n"
               "  C               next view;  F1 bumper cam, F2 cockpit, F3 near chase, F4 far chase\n"
               "  M               radar zoom              P   the CD player\n"
               "  BACKSPACE       back onto the road      ESC leave (asks first)\n"
               "  F5              FPS counter             F11 full screen    F12 screenshot\n\n",
               controls_key_name(0), controls_key_name(1), controls_key_name(2), controls_key_name(3),
               controls_key_name(4), controls_key_name(5));
    if (os_game() == 2 && os_once(5))
        printf("SCREAMER 2\n"
               "  M (or R)        the mirror\n"
               "  in a replay:    F9 the trackside cameras, F11 the next car, ESC its end\n\n");
    if (g_dev && os_once(4))
        printf("DEVELOPER KEYS (-d)\n"
               "  TAB           change mode:  DRIVE -> RIDE -> WALK -> FLY   (4 / 1 / 2 / 3)\n"
               "  RIDE   UP / DOWN faster / slower, P pause     WALK / FLY   W A S D, SHIFT, CTRL, SPACE, E / Q\n"
               "  mouse click   look around (ESC gives the mouse back)\n"
               "  [  /  ]       back / forward along the lap    HOME  the start\n"
               "  V  from above     I  what is in the middle of the screen     G  wall segments\n"
               "  K  back faces     L  record run 0 / 1 / both                 N  next car\n\n");
    fflush(stdout);

    /*
     * Scale: a car is 1476 units for 4.5 m, so 1 m is about 328 units.
     */
    const float M = 328.0f;
    const float EYE        = 1.7f * M;      /* eye height on foot */
    const float WALK_SPEED = 6.0f * M;      /* a brisk jog; a real 1.4 m/s walk
                                               takes ten minutes a lap */
    const float FLY_SPEED  = 30.0f * M;
    const float GRAVITY    = 9.8f * M * 2.0f;   /* a little heavy: feels better */
    const float STEP_UP    = 0.6f * M;      /* kerbs and steps climbed freely */
    const float JUMP       = 5.5f * M;

    enum { RIDE, WALK, FLY, DRIVE };
    static const char *mode_name[] = { "RIDE", "WALK", "FLY", "DRIVE" };
    const int can_drive = (g_pobj != NULL);
    int mode = can_drive ? DRIVE : RIDE;
    float phys_acc = 0.0f;
    int shift_key = 0;
    camera cam = { 0, 0, 0, 0, base_pitch, 0 };
    float t = t0;
    float ride_speed = 60.0f;               /* path samples per second */
    int paused = 0;
    float feet = 0.0f, vz = 0.0f;           /* WALK: height of the feet, fall speed */
    int on_ground = 1;
    int running = 1, mouse = 0, overhead = 0, shots = 0;
    /* a record's replay, chosen in VIEW RECORDS (0x291f7): the race is set up
       as it was and run from the file; when it runs out, back to the menu */
    if (g_intro) intro_init(data, track);
    if (!g_intro && getenv("OS_REPLAYFILE") && replay_read(getenv("OS_REPLAYFILE"))) {
        g_rpl_file = 1; g_replay = 1; g_rpl_view = -1;
        race_restart(r);
    }
    float overhead_height = 12000.0f;
    path_at(r, t, cam_height, &cam);

    Uint64 last = SDL_GetPerformanceCounter();
    const double tick = 1.0 / (double)SDL_GetPerformanceFrequency();
    while (running) {
        /* (the frame's time from the fine clock: in whole milliseconds a 180 Hz screen's
           frames are 5 and 6 by turns) */
        const Uint64 frame_began = SDL_GetPerformanceCounter();
        float dt = (float)((double)(frame_began - last) * tick);
        last = frame_began;
        if (dt > 0.1f) dt = 0.1f;

        int new_mode = -1, jump = 0, hop = 0;
        /*
         * OS_DEMO=<frames>: a headless self-test of WALK.  Walks forward from
         * the start for that many 1/60 s frames (jumping once), prints how far
         * the eyes are above the ground, saves demo.ppm and exits.  Run it
         * with SDL_VIDEODRIVER=dummy; it is how the walking code gets checked
         * without a screen.
         */
        static int demo_frame = 0;
        const int demo = getenv("OS_DEMO") ? atoi(getenv("OS_DEMO")) : 0;
        /* OS_DRIVE_DEMO=<frames>: the same idea for DRIVE -- a simple robot
           driver takes the car round and the console shows speed, gear, rpm
           and wall hits.  Also run with SDL_VIDEODRIVER=dummy. */
        const int ddemo = getenv("OS_DRIVE_DEMO") ? atoi(getenv("OS_DRIVE_DEMO")) : 0;
        const int autopilot = (ddemo != 0) && !getenv("OS_PADTEST");   /* OS_PADTEST: a pretended controller drives (controls.c) */
        {
            static int view_set = 0;                 /* once, not every frame */
            if (ddemo && getenv("OS_VIEW") && !view_set) {
                g_view = atoi(getenv("OS_VIEW")) % PLAYER_VIEWS;
                view_set = 1;
            }
        }
        /* OS_VIEWCHANGE="frame,view": change view at that frame, to test the fly-across */
        if (ddemo && getenv("OS_VIEWCHANGE")) {
            static int vc_frame = -1, vc_view = 0, vc_now = 0;
            if (vc_frame < 0) sscanf(getenv("OS_VIEWCHANGE"), "%d,%d", &vc_frame, &vc_view);
            if (vc_now++ == vc_frame) view_change(vc_view);
        }
        if (ddemo) dt = 1.0f / 50.0f;
        /* OS_BENCH=1: time stands still -- the same picture (the grid) over and
           over, for measuring how long a picture takes */
        { static int bench = -1, pictures; if (bench < 0) bench = getenv("OS_BENCH") ? atoi(getenv("OS_BENCH")) : 0;
          if (bench && ++pictures >= bench) { dt = 0.0f; g_fade_in = 1.0f; }      /* (OS_BENCH=n: from the n-th picture on, */
          else if (bench) dt = 1.0f / 60.0f; }                                       /*  each before it 1/60 s: the same place every time) */
        if (demo) {
            dt = 1.0f / 60.0f;
            if (demo_frame == 0) new_mode = WALK;
            if (demo_frame == demo / 2) jump = 1;
        }
        /* the controller's buttons are the car's while it is being driven, the menus' otherwise.
           A Screamer 2 race is not DRIVE: it is driven while it runs -- not the attract race, the
           pause screen, a replay or once it is over.  (It was the menus' all along: X and Y did
           nothing, Menu Back paused -- on Circle, the accelerate button too; Danik, 2026-10-17.) */
        {
            const int s2_driving = g_s2_on && !(s2_mode & 0x80) && !g_s2_pz.on && !s2_replaying() && !g_s2_end_t;
            controls_menu_mode((g_s2_on ? !s2_driving : mode != DRIVE) || g_dialog || g_replay || g_intro || g_cd.on || g_finished || g_game_over);
            /* START pauses a race and resumes it, in both games (Danik, 2026-10-17): the game's pause
               screen -- Screamer 2's, Screamer 1's CD player (its P, over the still race) -- and out of
               it again wherever its cursor is.  SELECT does not pause: in Screamer 2's race it does
               nothing, in Screamer 1's it asks whether to leave (ESC) */
            const int s1_racing = !g_s2_on && mode == DRIVE && !g_dialog && !g_replay && !g_intro && !g_finished && !g_game_over;
            if (g_s2_on && (s2_driving || g_s2_pz.on)) controls_start_back(SDLK_PAUSE, s2_driving ? 0 : SDLK_ESCAPE);
            else if (s1_racing || (!g_s2_on && g_cd.on)) controls_start_back(SDLK_PAUSE, SDLK_ESCAPE);
            else controls_start_back(SDLK_RETURN, SDLK_ESCAPE);
        }
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) { running = 0; g_window_closed = 1; }
            if (ev.type == SDL_MOUSEBUTTONDOWN && !mouse && g_dev) {
                mouse = 1;
                SDL_SetRelativeMouseMode(SDL_TRUE);
                if (mode == RIDE) new_mode = WALK;
            }
            if (ev.type == SDL_MOUSEMOTION && mouse) {
                const float sens = 0.003f;
                cam.yaw   -= (float)ev.motion.xrel * sens;
                cam.pitch -= (float)ev.motion.yrel * sens;
            }
            if (ev.type != SDL_KEYDOWN) continue;
            if (g_s2_pz.on) {                            /* the race's pause screen (0x49f8e) takes the keys */
                const SDL_Keycode k = ev.key.keysym.sym;
                if (k != SDLK_F12 && k != SDLK_F11 && k != SDLK_F5) { if (s2_pause_key(k)) running = 0; continue; }
            }
            if (g_s2_on && (s2_mode & 0x80)) {           /* the attract race: ENTER or ESC ends it (0x37ea9), nothing else is taken */
                const SDL_Keycode k = ev.key.keysym.sym;
                if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE || k == SDLK_ESCAPE) { if (!g_s2_att.end) g_s2_att.end = 1; continue; }
                if (k != SDLK_F12 && k != SDLK_F11 && k != SDLK_F5) continue;      /* (the port's own: a picture, full screen, FPS) */
            }
            if (g_s2_on && g_s2_end_t >= 4.0f) {        /* SCREAMER 2, the race over: the choices */
                const SDL_Keycode k = ev.key.keysym.sym;
                const int replay = s2_replay_offered(), last = (s2_mode == 2 ? 0 : 1) + replay;
                if (k == SDLK_LEFT && g_s2_end_sel > 0) { g_s2_end_sel--; continue; }
                if (k == SDLK_RIGHT && g_s2_end_sel < last) { g_s2_end_sel++; continue; }
                if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
                    const int pick = g_s2_end_sel + !replay;        /* 0 REPLAY, 1 RACE AGAIN or CONTINUE, 2 EXIT */
                    if (s2_mode == 2 && !s2_replaying() && s2_champ() && s2_champ()->on) {    /* (0x47e75: a league race's places taken as ENTER is, not from its replay) */
                        s2_champ()->nres = s2_results(s2_champ()->res);
                        s2_champ()->report = 1;
                    }
                    if (!s2_replaying() && getenv("OS_S2MENU3D") && getenv("OS_FROM_MENU")) s2_race_results_keep();   /* (the game's menu: the race's result as ENTER is, 0x47e75) */
                    s2_replay_take(pick == 0);
                    if (pick == 0 || (pick == 1 && s2_mode != 2)) s2_race_again();     /* (a league's race: CONTINUE, to the report) */
                    running = 0;
                    continue;
                }
            }
            if (g_cd.on && ev.key.keysym.sym != SDLK_F12) { cd_key(ev.key.keysym.sym); if (ev.key.keysym.sym == SDLK_F5) fps_toggle(); continue; }
            if (g_intro) {                       /* 0x211d0: ESC, ENTER or SPACE ends it */
                int k = ev.key.keysym.sym;
                if (k == SDLK_ESCAPE || k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) g_in.st |= 2;
                if (k == SDLK_F12) { write_ppm("intro.ppm"); printf("saved intro.ppm\n"); }
                if (k == SDLK_F5) fps_toggle();
                continue;
            }
            /* the developer's keys are only there with -d */
            if (!g_dev)
                switch (ev.key.keysym.sym) {
                case SDLK_TAB: case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_n:
                case SDLK_SPACE: case SDLK_LEFTBRACKET: case SDLK_RIGHTBRACKET: case SDLK_HOME:
                case SDLK_v: case SDLK_i: case SDLK_g: case SDLK_k: case SDLK_l:
                    continue;
                default: break;
                }
            switch (ev.key.keysym.sym) {
            case SDLK_ESCAPE:
                if (mouse) { mouse = 0; SDL_SetRelativeMouseMode(SDL_FALSE); }
                else if (g_replay) g_rpl_at = g_rpl_n;                /* skip the replay */
                else if (g_s2_on && s2_replaying()) { if (!g_s2_end_t) s2_replay_stop(); }     /* (Screamer 2's: 0x2d7c0, the rest not run) */
                else if (g_s2_on) { if (!s2_player_done() && !g_s2_end_t) s2_pause_open(); }  /* (0x2d7c0: the pause screen; nothing once the car has finished) */
                /* 0x1fe86: leaving a race is answered with PLAY AGAIN? over the
                   darkened picture, in every mode but the network game -- the
                   championship too, when the race was left or lost on time.
                   ESC on the question itself is NO. */
                else if (mode == DRIVE && !g_dialog && !getenv("OS_DRIVE_DEMO")) { g_dialog = 1; g_dialog_sel = 0; }
                else running = 0;
                break;
            case SDLK_TAB: new_mode = (mode + 1) % (can_drive ? 4 : 3); break;
            case SDLK_1:   new_mode = RIDE; break;
            case SDLK_2:   new_mode = WALK; break;
            case SDLK_3:   new_mode = FLY;  break;
            case SDLK_4:   if (can_drive) new_mode = DRIVE; break;
            /* 0x211d0: the radar's key -- 24, 48, 72, off, and round again */
            /* (Screamer 2's mirror: M, the game's 0x2d7c0 -- R as well, the port's first key for it) */
            case SDLK_r:   if (g_s2_on) { g_s2_mirror_on = !g_s2_mirror_on; s2_mirror_set(g_s2_mirror_on); } break;
            case SDLK_m:
                if (g_s2_on) { g_s2_mirror_on = !g_s2_mirror_on; s2_mirror_set(g_s2_mirror_on); }
                else g_radar_zoom = g_radar_zoom >= 72 ? 0 : g_radar_zoom + 24;
                break;
            case SDLK_F9:  if (g_s2_on && s2_replaying()) s2_view(1); break;          /* 0x132b4: a replay's trackside cameras */
            case SDLK_n:   if (mode == DRIVE) player_car(r, g_spec_now + 1); break;
            case SDLK_BACKSPACE:
                if (mode == DRIVE && !g_replay) g_reset_key = 1;     /* done in the next step, so the replay has it */
                break;
            case SDLK_RETURN:
                /* in the championship a race is run once: ENTER leaves it when it is over */
                if (g_dialog) {                  /* YES: the race again.  NO: leave */
                    if (g_dialog_sel == 0) {
                        if (records_ok) records_enter(track);        /* 0x1febf */
                        g_replay = 0; g_replay_seen = 0; race_restart(r);
                    }
                    else running = 0;
                }
                /* (a finished championship race leaves by itself after the end
                   screen's five seconds; one that ran out of time gets the question) */
                else if (g_replay) { g_rpl_at = g_rpl_n; }            /* skip the rest of the replay */
                /* ENTER does nothing else in a race.  It once restarted it (a
                   testing key of the port's), then skipped the end screen; in the
                   original the five seconds of the end screen cannot be cut short
                   (Danik, 2026-10-09; 0x21048 only counts them down). */
                break;
            case SDLK_p:
                if (mode == DRIVE && !g_dialog && !g_replay) cd_open();     /* 0x211d0 */
                else paused = !paused;
                break;
            case SDLK_PAUSE:                     /* (START, and the keyboard's Pause: the game's pause screen) */
                if (g_s2_on) { if (!(s2_mode & 0x80) && !s2_replaying() && !s2_player_done() && !g_s2_end_t) s2_pause_open(); }
                else if (mode == DRIVE && !g_dialog && !g_replay && !g_finished && !g_game_over) cd_open();
                break;
            case SDLK_SPACE: jump = 1; break;
            case SDLK_LEFTBRACKET:  hop = -25; break;
            case SDLK_RIGHTBRACKET: hop = +25; break;
            case SDLK_HOME: hop = -(int)t - 1000000; break;
            case SDLK_UP:
                if (g_dialog) { g_dialog_sel = 0; snd_play(SND_CLICK); }
                if (mode == RIDE) { ride_speed *= 1.25f; if (ride_speed > 600) ride_speed = 600; }
                break;
            case SDLK_DOWN:
                if (g_dialog) { g_dialog_sel = 1; snd_play(SND_CLICK); }
                if (mode == RIDE) { ride_speed *= 0.8f; if (ride_speed < 2) ride_speed = 2; }
                break;
            case SDLK_v:
                overhead = !overhead;
                if (!overhead) cam.pitch = base_pitch;
                break;
            case SDLK_i: describe_under_crosshair(); break;
            case SDLK_g: g_show_edges = !g_show_edges; break;
            case SDLK_c:
                if (g_replay) {                  /* trackside, then the four driving views */
                    g_rpl_view = (g_rpl_view + 2) % (PLAYER_VIEWS + 1) - 1;
                    if (g_rpl_view >= 0) view_change(g_rpl_view);
                }
                else if (mode == DRIVE && !g_swoop.on) {              /* 0x19b5f: no other view until this one is reached */
                    int to = (g_view + 1) % PLAYER_VIEWS;
                    if (to == 1 && (g_cheat & 0x20)) to = 2;         /* 0x19b9e: no cockpit upside down */
                    view_change(to);
                }
                else if (g_s2_on) s2_view(g_s2_views[g_s2_view = (g_s2_view + 1) & 3]);
                break;
            case SDLK_F5: fps_toggle(); break;
            case SDLK_F1: case SDLK_F2: case SDLK_F3: case SDLK_F4:
                if (mode == DRIVE && !g_swoop.on) view_change((ev.key.keysym.sym - SDLK_F1) % PLAYER_VIEWS);
                if (g_s2_on) s2_view(g_s2_views[g_s2_view = (int)(ev.key.keysym.sym - SDLK_F1)]);
                break;
            case SDLK_k:
                g_cull = !g_cull;
                printf("back-face culling: %s\n", g_cull ? "on" : "off");
                fflush(stdout);
                break;
            case SDLK_l:
                g_layer = (g_layer == 3) ? 0 : (g_layer == 0) ? 1 : 3;
                printf("showing record run: %s\n",
                       g_layer == 3 ? "both" : g_layer == 0 ? "0" : "1");
                fflush(stdout);
                break;
            case SDLK_F11: {
                if (g_s2_on && s2_replaying()) { s2_replay_next_car(); break; }     /* (in Screamer 2's replay the game's: the next car, 0x2d7c0) */
                Uint32 fs = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                SDL_SetWindowFullscreen(win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                break;
            }
            case SDLK_F12: {
                char name[64];
                snprintf(name, sizeof name, "shot_%03d.ppm", shots++);
                write_ppm(name);
                shot_report(name, &cam);
                printf("saved %s  (t=%d)\n", name, path_nearest(r, cam.x, cam.y));
                fflush(stdout);
                break;
            }
            default: break;
            }
        }
        const Uint8 *keys = SDL_GetKeyboardState(NULL);

        /* [ ] HOME: move along the lap, in whatever mode */
        if (hop) {
            int at = (mode == RIDE) ? (int)t : path_nearest(r, cam.x, cam.y);
            at = (hop < -100000) ? 0 : ((at + hop) % r->count + r->count) % r->count;
            t = (float)at;
            float keep_pitch = cam.pitch;
            path_at(r, t, 0.0f, &cam);
            feet = cam.z; vz = 0.0f;
            cam.z = feet + ((mode == WALK) ? EYE : cam_height);
            cam.pitch = keep_pitch;
        }

        if (new_mode >= 0 && new_mode != mode) {
            cam.roll = 0.0f;
            g_hide = NULL;
            g_chase.init = 0;
            g_swoop.on = 0;
            g_vh = FB_H;
            g_cy = 0.65f * FB_H;
            if (new_mode == RIDE) {
                /* pick the lap up from wherever we are standing */
                t = (float)path_nearest(r, cam.x, cam.y);
                cam.pitch = base_pitch;
                overhead = 0;
            }
            if (new_mode == WALK) {
                /* stand on whatever is under the camera */
                feet = cam.z - EYE;
                float g;
                if (surface_pick(cam.x, cam.y, cam.z, 1, &g)) feet = g;
                vz = 0.0f;
            }
            mode = new_mode;
        }

        /* turning with the keyboard works everywhere except while riding */
        if (mode != RIDE && mode != DRIVE) {
            float turn = 1.8f * dt;
            if (keys[SDL_SCANCODE_LEFT])     cam.yaw   += turn;
            if (keys[SDL_SCANCODE_RIGHT])    cam.yaw   -= turn;
            if (keys[SDL_SCANCODE_PAGEUP])   cam.pitch += turn * 0.6f;
            if (keys[SDL_SCANCODE_PAGEDOWN]) cam.pitch -= turn * 0.6f;
        }
        if (cam.pitch >  1.50f) cam.pitch =  1.50f;
        if (cam.pitch < -1.50f) cam.pitch = -1.50f;

        float fwd = (float)(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]);
        float strafe = (float)(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]);
        float lift = (float)(keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q]);
        float gear = 1.0f;
        if (demo) { fwd = 1.0f; gear = 4.0f; }
        if (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) gear = 4.0f;
        if (keys[SDL_SCANCODE_LCTRL]  || keys[SDL_SCANCODE_RCTRL])  gear = 0.25f;

        if (overhead) {
            overhead_height += lift * 20000.0f * gear * dt;
            if (overhead_height < 1500.0f) overhead_height = 1500.0f;
        }

        if (mode == RIDE && g_s2_on && !shot) {
            /* SCREAMER 2: the game's own race, 50 steps a second; the keys are the port's
               six controls; the view is the game's (F1-F4, C) */
            static float owed;
            controls_state ct;
            controls_read(0, &g_player[0], &ct);
            owed += paused || g_s2_pz.on ? 0.0f : dt;
            if (owed > 0.25f) owed = 0.25f;
            while (owed >= s2_every()) {
                if (getenv("OS_S2REPLAYTEST") && !s2_replaying()) {    /* a test: a pattern of controls, then the race kept and its replay started */
                    static int f;
                    const int part = f / 23 % 4;
                    ct.throttle = 1.0f; ct.brake = (f / 61 % 5 == 4) ? 1.0f : 0.0f; ct.steer = part == 1 ? 1.0f : part == 3 ? -1.0f : 0.0f; ct.shift = 0; ct.up_held = ct.down_held = 0;
                    if (++f == atoi(getenv("OS_S2REPLAYTEST"))) { s2_replay_keep(); s2_replay_take(1); if (getenv("OS_S2REPLAYFILE")) s2_replay_from_file(); printf("s2: replay\n"); fflush(stdout); s2_race_again(); }
                }
                /* (the gear controls as HELD: the game changes one gear a press itself -- 0x1f756 reads
                   the key's word and waits for it to be let go, car +0x140 -- and a press handed on
                   for one picture only was lost whenever that picture ran no race step) */
                s2_controls_pad(ct.throttle, ct.brake, ct.steer, ct.up_held, ct.down_held);
                s2_race_step();
                owed -= s2_every();
            }
            if (getenv("OS_S2AGAINTEST")) {              /* a test: RACE AGAIN taken by itself after so many pictures */
                static int n;
                if (++n == atoi(getenv("OS_S2AGAINTEST"))) { unsetenv("OS_S2AGAINTEST"); printf("s2: race again\n"); fflush(stdout); s2_race_again(); }
            }
            s2_race_show(owed / s2_every());
            s2_camera_show(&cam, owed / s2_every());
        } else if (mode == RIDE) {
            if (!paused) t += ride_speed * dt;
            while (t >= r->count) t -= r->count;
            float keep = cam.yaw;
            path_at(r, t, cam_height, &cam);
            /* ease the heading so the view does not snap at the joins */
            float d = cam.yaw - keep;
            while (d >  (float)M_PI) d -= 2 * (float)M_PI;
            while (d < -(float)M_PI) d += 2 * (float)M_PI;
            float ease = 8.0f * dt; if (ease > 1.0f) ease = 1.0f;
            cam.yaw = keep + d * ease;
            cam.pitch = base_pitch;
        } else if (mode == DRIVE) {
            drive_input in = { 0 };
            /* 0x24d40: the six controls, from the keys of CONTROLS.CFG and the game controller */
            controls_state ct;
            controls_read(0, &g_player[0], &ct);
            in.throttle = ct.throttle;
            in.brake    = ct.brake;
            in.steer    = ct.steer;
            int in_analog = (ct.steer_analog ? 2 : 0) | (ct.brake_analog ? 4 : 0);
            if (ct.shift) shift_key = ct.shift;
            if (autopilot) in_analog = 0;
            if (g_cheat & 0x10) in.steer = -in.steer;                /* 0x1631c: mirrored picture, mirrored wheel */
            if (autopilot) {
                /* the headless test driver: aim at the road ahead, lift for bends */
                int a = (g_pat + 6) % r->count, b = (g_pat + 30) % r->count;
                float want = atan2f(r->p[a][0] - g_pc.x, -(r->p[a][1] - g_pc.y));
                float e = want - g_pc.yaw;
                while (e >  (float)M_PI) e -= 2 * (float)M_PI;
                while (e < -(float)M_PI) e += 2 * (float)M_PI;
                in.steer = e * 4.0f;
                if (in.steer > 1.0f) in.steer = 1.0f;
                if (in.steer < -1.0f) in.steer = -1.0f;
                float far = atan2f(r->p[b][0] - g_pc.x, -(r->p[b][1] - g_pc.y)) - g_pc.yaw;
                while (far >  (float)M_PI) far -= 2 * (float)M_PI;
                while (far < -(float)M_PI) far += 2 * (float)M_PI;
                float safe = 16000.0f - 30000.0f * fabsf(far);
                if (safe < 4000.0f) safe = 4000.0f;
                in.throttle = (g_pc.speed < safe) ? 1.0f : 0.0f;
                in.brake    = (g_pc.speed > safe + 1500.0f) ? 1.0f : 0.0f;
                /* OS_RAM="start,frames,steer": from sample `start`, hold the
                   wheel over and the pedal down for `frames` steps -- drive
                   into the wall on purpose -- then hand back to the robot.
                   The wall test: how deep does the car get, does it come out. */
                if (getenv("OS_RAM")) {
                    static int ram_left = -1, ram_start = 0;
                    static float ram_steer = 0;
                    if (ram_left < 0) {
                        int fr = 0;
                        sscanf(getenv("OS_RAM"), "%d,%d,%f", &ram_start, &fr, &ram_steer);
                        ram_left = fr;
                    }
                    if (ram_left > 0 && g_pat >= ram_start) {
                        in.steer = ram_steer; in.throttle = 1.0f; in.brake = 0.0f;
                        ram_left--;
                    }
                }
            }
            phys_acc += dt;
            if (g_dialog || g_cd.on) phys_acc = 0.0f;       /* the question, and the CD player, are over a still picture */
            while (phys_acc >= DRIVE_DT) {
                phys_acc -= DRIVE_DT;
                if (g_intro) {                   /* 0x2780c: only the others, the scenery and the credits */
                    g_race_clock += DRIVE_DT;
                    g_race_on = (g_race_clock >= RACE_HOLD);
                    opponents_step(r);
                    props_step();
                    anims_step();
                    intro_step(DRIVE_DT);
                    if (g_in.st == 4) running = 0;
                    continue;
                }
                in.shift = shift_key; shift_key = 0;
                if (!g_rec) g_rec = calloc(REPLAY_MAX, sizeof *g_rec);
                if (g_replay) {                  /* 0x22e74: the controls come from the recording */
                    if (g_rpl_at >= g_rpl_n) {   /* ... until it runs out: 0x22dd8 */
                        g_replay = 0; g_replay_seen = 1; g_dialog = 1; g_dialog_sel = 0;
                        if (g_rpl_file) { g_dialog = 0; running = 0; }
                        if (getenv("OS_REPLAYCHECK"))
                            printf("replay: %d steps, strayed at most %.1f units from the race\n", g_rpl_n, g_rpl_stray);
                        phys_acc = 0.0f;
                        break;
                    }
                    in = g_rec[g_rpl_at].in;
                    in_analog = g_rec[g_rpl_at].reset & 6;
                    if (g_rec[g_rpl_at].reset & 1) player_reset(r, g_pat);
                    float stray = hypotf(g_pc.x - g_rec[g_rpl_at].x, g_pc.y - g_rec[g_rpl_at].y);
                    if (stray > g_rpl_stray) g_rpl_stray = stray;
                    g_rpl_at++;
                } else if (g_rpl_n < REPLAY_MAX) {                         /* 0x22f34 */
                    g_rec[g_rpl_n].in = in;
                    g_rec[g_rpl_n].x = g_pc.x; g_rec[g_rpl_n].y = g_pc.y;
                    g_rec[g_rpl_n].reset = g_reset_key | in_analog;     /* bit 0 back on the road, bits 1-2 stick / trigger */
                    g_rpl_n++;
                    if (g_reset_key) player_reset(r, g_pat);
                    g_reset_key = 0;
                } else if (g_reset_key) { player_reset(r, g_pat); g_reset_key = 0; }
                /* 0x21048 + 0x1fd64: five seconds of the end screen, then the
                   replay of a finished normal race, then the question */
                if ((g_finished || g_game_over) && !g_replay
                    && (!autopilot || getenv("OS_REPLAYCHECK"))) {
                    g_end_clock += DRIVE_DT;
                    if (g_end_clock >= 5.0f && getenv("OS_CHAMP") && g_finished) {
                        running = 0;             /* 0x1fe86: the championship goes straight on to its standings */
                        phys_acc = 0.0f;
                        break;
                    }
                    if (g_end_clock >= 5.0f) {
                        if (g_mode == 1 && g_finished && !g_replay_seen && !getenv("OS_NOREPLAY")) {
                            g_replay = 1; g_rpl_view = -1;
                            race_restart(r);
                        } else { g_dialog = 1; g_dialog_sel = 0; }
                        phys_acc = 0.0f;
                        break;
                    }
                }
                g_race_clock += DRIVE_DT;
                g_race_on = (g_race_clock >= RACE_HOLD);
                g_pc.waiting = !g_race_on;       /* the pedal still works: it revs the engine (s1_sim_drive.c) */
                if (g_time_out && !getenv("OS_NOTIMER")) {
                    in.throttle = 0.0f;
                    /* 0x18a04: out of time AND stopped = the race is over */
                    if (g_pc.speed < 1.0f) g_game_over = 1;
                }
                if (g_finished || g_game_over) { in.throttle = 0.0f; in.brake = 0.4f; }
                if (getenv("OS_CRASHAT")) {     /* seconds into the race: crash on purpose */
                    static int done = 0;
                    if (!done && g_race_clock >= (float)atof(getenv("OS_CRASHAT"))) { done = 1; crash_start(); }
                }
                if (g_crash.on) { in.throttle = 0.0f; in.steer = 0.0f; }
                {
                    int was = g_crash.bounces;
                    crash_step(DRIVE_DT);
                    if (g_crash.bounces != was) g_puff_timer = 1.0f, g_crash_puff = 3;
                }
                g_pc.analog = in_analog;
                drive_step(&g_pc, &in);
                opponents_step(r);
                props_step();
                anims_step();
                player_env(r);
                chase_step();
                swoop_step();
                dash_step();
                smoke_step(DRIVE_DT);
                sound_step();
                rumble_step(DRIVE_DT);
                if (g_pobj && g_pobj->m && !getenv("OS_NOLEAN"))
                    suspension_step(&g_ppose, &g_pc, g_pobj->m, DRIVE_DT);
                if (getenv("OS_LEANDUMP") && fabsf(g_ppose.body_pitch) + fabsf(g_ppose.body_roll) > 0.0f) {
                    static int n = 0;
                    if (n++ % 10 == 0)
                        printf("  body  %.1fs  %3.0f km/h  pitch %+5.1f deg  roll %+5.1f deg  drop %+3.0f\n",
                               g_race_clock, drive_kmh(&g_pc), g_ppose.body_pitch * 57.3f,
                               g_ppose.body_roll * 57.3f, g_ppose.body_drop);
                }
                wheels_step(&g_ppose, g_pc.speed,
                            g_pc.steer_max > 0.0f ? g_pc.steer / g_pc.steer_max : 0.0f, DRIVE_DT);
            }
            chase_camera(&cam);
            if (g_intro && g_in.cam_ok) { cam = g_in.view; g_hide = g_pobj; g_vh = FB_H; }
            /* the race is over: the game's trackside camera, the car in view.  The camera flies there
               from the view in use, as for any other change (0x19c04); a replay cuts to it (0x19cbe) */
            static int beside;
            camera side;
            if (!((g_finished || g_game_over || (g_replay && g_rpl_view < 0)) && !getenv("OS_NOTRACKSIDE")
                && trackside_camera(&side))) beside = 0;
            else {
                if (!beside && !g_replay) { camera from; view_pose(&from); swoop_start(&from, &side); }
                beside = 1;
                cam = side;
                if (g_swoop.on && !g_replay) {
                    cam.x += g_swoop.x; cam.y += g_swoop.y; cam.z += g_swoop.z;
                    cam.yaw += g_swoop.yaw; cam.pitch += g_swoop.pitch; cam.roll += g_swoop.roll;
                }
                g_hide = NULL;
                g_vh = FB_H;                    /* row 3 is a full-height view */
                g_cy = 0.65f * FB_H;
            }
            if (g_dialog) { g_vh = FB_H; g_cy = EYE_LINE * (float)FB_H; }      /* 0x219fb: the whole height, from the cockpit too */
            t = (float)g_pat;
        } else if (mode == WALK) {
            float sp = WALK_SPEED * gear * dt;
            float cy = cosf(cam.yaw), sy = sinf(cam.yaw);
            /* forward is where you face on the ground; right = (sin, -cos) */
            cam.x += (cy * fwd + sy * strafe) * sp;
            cam.y += (sy * fwd - cy * strafe) * sp;

            /*
             * GRAVITY.  The ground is the highest surface that is not above
             * knee height -- so a kerb or a step is simply climbed, and a
             * bridge overhead is ignored.  Above the ground you fall; below it
             * (a slope coming up) you are lifted.  With nothing underneath at
             * all -- off the edge of the modelled world -- you keep your
             * height rather than falling for ever.
             */
            float ground;
            if (surface_pick(cam.x, cam.y, feet + STEP_UP, 1, &ground)) {
                if (jump && on_ground) { vz = JUMP; on_ground = 0; }
                /* walking down a slope or off a kerb: stay on the ground, do
                   not float off it and drop back */
                if (on_ground && vz <= 0.0f && feet - ground < STEP_UP) feet = ground;
                if (feet > ground + 1.0f || vz > 0.0f) {
                    vz -= GRAVITY * dt;
                    feet += vz * dt;
                    on_ground = 0;
                }
                if (feet <= ground) { feet = ground; vz = 0.0f; on_ground = 1; }
            } else {
                vz = 0.0f; on_ground = 1;
            }
            /* the eyes follow the feet smoothly, so slopes and kerbs do not jolt */
            float want = feet + EYE;
            float ease = 14.0f * dt; if (ease > 1.0f) ease = 1.0f;
            cam.z += (want - cam.z) * ease;
        } else {
            float sp = FLY_SPEED * gear * dt;
            float cy = cosf(cam.yaw), sy = sinf(cam.yaw);
            float cp = cosf(cam.pitch), spi = sinf(cam.pitch);
            cam.x += (cy * cp * fwd + sy * strafe) * sp;
            cam.y += (sy * cp * fwd - cy * strafe) * sp;
            cam.z += spi * fwd * sp;
            if (!overhead) cam.z += lift * sp;
        }

        camera view = cam;
        if (overhead) {
            /* straight down on wherever we are, "up" = the way we are facing */
            view.z = cam.z + overhead_height;
            view.pitch = -1.50f;
        }

        {
            static int tick = 0;
            if ((tick++ % 6) == 0) {
                int at = (mode == RIDE) ? (int)t : path_nearest(r, cam.x, cam.y);
                char title[160];
                if (g_s2_on && !g_dev)
                    snprintf(title, sizeof title, "OpenScreamer - Screamer 2%s%s",
                        os_renderer() ? " (3DFX)" : os_highcolor() ? " (65K)" : "",
                        (s2_mode & 0x80) ? " - DEMO" : "");
                else if (mode == DRIVE)
                    snprintf(title, sizeof title,
                             "OpenScreamer   %s   %3.0f km/h   gear %d   %4.0f rpm   POS %d/%d"
                             "   lap %d  %.1f s  (last %.2f, best %.2f)   %s%s   t=%d",
                             g_race_clock < RACE_HOLD ? "GET READY" : "DRIVE",
                             drive_kmh(&g_pc), g_pc.gear, g_pc.rpm,
                             g_player_rank, g_nopp + 1,
                             g_laps + 1, g_lap_time, g_last_lap, g_best_lap,
                             g_pc.spec.name,
                             g_pc.spin ? "  SPIN" : g_pc.slide > 0 ? "  skid" : "",
                             g_pat);
                else
                snprintf(title, sizeof title,
                         "OpenScreamer   %s%s   t=%d of %d   lap %.0f%%"
                         "      (TAB changes mode)",
                         mode_name[mode], overhead ? " + from above" : "",
                         at, r->count, 100.0f * (float)at / (float)r->count);
                SDL_SetWindowTitle(win, title);
            }
        }

        /* the animation clock (0x1fcc4): 0.3 a second, wrapping at 1 */
        if (!g_dialog && !g_cd.on) g_anim_time += dt * 0.3f;     /* (the question and the CD player are over a still picture) */
        if (g_anim_time >= 1.0f) g_anim_time -= 1.0f;
        g_anim_clock = (int)(g_anim_time * 65535.0f);
        mesh_animate_all(g_anim_clock);
        smoke_dump();
        s2_render(&view, &sk);
        /* the trackside view has no instruments (overlay 0 in the view table) */
        /* 0x1ffec: the whole picture is turned over before the instruments go on */
        if (g_cheat & 0x10)
            for (int y = 0; y < FB_H; y++)
                for (int x = 0; x < FB_W / 2; x++) {
                    os_pixel t = fb[y * FB_W + x];
                    fb[y * FB_W + x] = fb[y * FB_W + FB_W - 1 - x]; fb[y * FB_W + FB_W - 1 - x] = t;
                }
        if (g_cheat & 0x20)
            for (int y = 0; y < FB_H / 2; y++)
                for (int x = 0; x < FB_W; x++) {
                    os_pixel t = fb[y * FB_W + x];
                    fb[y * FB_W + x] = fb[(FB_H - 1 - y) * FB_W + x]; fb[(FB_H - 1 - y) * FB_W + x] = t;
                }
        if (g_intro) {
            intro_draw();
            if (getenv("OS_INTRO_TEST")) {       /* a picture every 2.5 s, eight of them, then stop */
                static int shot_n;
                if (g_in.clock >= 1.5f + 2.5f * (float)shot_n) {
                    char name[64];
                    snprintf(name, sizeof name, "intro_%d.ppm", shot_n++);
                    write_ppm(name);
                    if (shot_n >= 8) running = 0;
                }
            }
        }
        else if (mode == DRIVE && g_dialog) { }      /* 0x219d0 draws the track again by itself, without the race's screen */
        else if (mode == DRIVE && !overhead && !getenv("OS_NOHUD"))
            /* 0x19c23, 0x1a11c: the instruments of the outside views stay on while the camera flies,
               the dashboard waits until it is there; the trackside view has neither */
            hud_draw(g_swoop.on ? 2 : !(g_finished || g_game_over));
        else if (mode == RIDE && g_s2_on && (s2_mode & 0x80))
            { s2_flat_rows(s2_attract_draw, paused ? 0.0f : dt); if (g_s2_att.end == 2) running = 0; }   /* (the attract race: its own screen, 0x37ea9) */
        else if (mode == RIDE && g_s2_on && !overhead && !getenv("OS_NOHUD"))
            s2_flat_rows(s2_hud_draw, paused || g_s2_pz.on ? 0.0f : dt);
        if (g_s2_pz.on) s2_flat_rows(s2_pause_draw, dt);
        if (g_dialog) dialog_draw((int)(SDL_GetTicks() / 10));      /* (the game's clock: 1/100 s) */
        if (getenv("OS_CDTEST") && !g_cd.on && g_race_clock > 7.0f) {      /* a test: open it, cursor on button n */
            cd_open(); g_cd.sel = atoi(getenv("OS_CDTEST")) % 7; g_cd.track = 3;
        }
        if (g_cd.on) cd_draw(dt);
        if (getenv("OS_CYCLETEST")) { static int frames; if (++frames > 90) running = 0; }
        if (!g_intro && !g_cd.on && g_fade_in < 1.0f) {
            g_fade_in += dt * 2.0f;
            if (g_fade_in > 1.0f) g_fade_in = 1.0f;
            g_show_fade = g_fade_in;                     /* (the palette's, as the picture is shown) */
            volumes_apply(g_fade_in);
        }
        if (g_s2_on) rumble_show(!s2_replaying() && !(s2_mode & 0x80) && !g_s2_feel_finished && !g_s2_pz.on);   /* (Screamer 2's: s2_rumble_step) */
        else rumble_show(!g_replay && !g_intro && !g_finished && !g_game_over && !g_dialog && !g_cd.on);
        fps_draw();
        if (ddemo) {
            static int df = 0;
            if (df % 50 == 0 || df == ddemo)
                printf("drive %5.1fs  t=%4d  %3.0f km/h  gear %d  %4.0f rpm  steer %+5.1f deg"
                       "  z %6.0f  pitch %+4.1f  hits %d%s\n", df / 50.0f, g_pat,
                       drive_kmh(&g_pc), g_pc.gear, g_pc.rpm, g_pc.steer * 57.3f, g_pc.z,
                       g_pc.pitch * 57.3f, g_wall_hits,
                       g_pc.spin ? " SPIN" : g_pc.slide > 0 ? " skid" : "");
            if (getenv("OS_OPPDUMP") && df % 250 == 0) {
                printf("  %5.1fs  player POS %d  ", df / 50.0f, g_player_rank);
                for (int k = 0; k < g_nopp; k++)
                    printf(" [%d: P%d lap %d at %.2f %3.0fkm/h]", k, g_opp[k].rank, g_opp[k].mk_laps,
                           g_opp[k].progress, g_opp[k].speed * 340.0f / 21000.0f);
                printf("\n");
            }
            {
                /* how far inside the nearest wall the car's middle is */
                static float worst = 1e9f;
                const scene_wall *w = nearest_wall(g_pc.x, g_pc.y);
                if (w) {
                    float nx = cosf(w->angle), ny = -sinf(w->angle);
                    float depth = ((g_pc.x - w->x) * nx + (g_pc.y - w->y) * ny)
                                  * g_wall_in[w - g_scene->wall];
                    if (depth < worst) worst = depth;
                    if (df % 50 == 0 || df == ddemo)
                        printf("        marker %d  slip %.2f   car is %.0f inside the nearest "
                               "wall (least so far %.0f)\n", g_mark_at, g_pc.surface,
                               depth, worst);
                }
            }
            if (df++ >= ddemo) { write_ppm("demo.ppm"); break; }
        }
        if (demo) {
            float g = 0.0f;
            int hit = surface_pick(cam.x, cam.y, feet + STEP_UP, 1, &g);
            if (demo_frame % 20 == 0 || demo_frame == demo)
                printf("demo frame %3d  t=%4d  feet %7.0f  ground %7.0f%s  eyes %+5.0f"
                       " above feet\n", demo_frame,
                       path_nearest(r, cam.x, cam.y), feet, g, hit ? "" : " (none)",
                       cam.z - feet);
            if (demo_frame++ >= demo) { write_ppm("demo.ppm"); break; }
        }
        if (getenv("OS_SHOTAT")) {           /* a test: OS_SHOTAT=<picture>,<file>: that picture as shown, HUD and all, and the end */
            static int n_;
            int at_ = 0; char f_[256] = "shot.ppm";
            sscanf(getenv("OS_SHOTAT"), "%d,%255s", &at_, f_);
            if (++n_ >= at_) { write_ppm(f_); g_window_closed = 1; running = 0; }
        }
        if (getenv("OS_SHOTEVERY")) {        /* a test: OS_SHOTEVERY=<n>,<prefix>: every n-th picture as <prefix>_NNNNN.ppm, going on */
            static int n_;
            int every_ = 0; char p_[200] = "shot", f_[256];
            sscanf(getenv("OS_SHOTEVERY"), "%d,%199s", &every_, p_);
            if (every_ > 0 && ++n_ % every_ == 0) { snprintf(f_, sizeof f_, "%s_%05d.ppm", p_, n_); write_ppm(f_); }
        }
        show_picture(tex);
        const double worked = (double)(SDL_GetPerformanceCounter() - frame_began) * tick;
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren); res_started();
        /* no vsync (software renderer, some drivers)?  do not spin flat out.  (This was "under
           4 ms: wait 8", made with 60 Hz screens in mind: on a 180 Hz one a frame is 5.6 ms
           and any that came back a little early was made to miss the next one or two -- the
           rate swung between 180 and 90 with nothing going on.) */
        const double whole = (double)(SDL_GetPerformanceCounter() - frame_began) * tick;
        if (whole < 0.002) SDL_Delay(2);
        {   /* OS_FRAMELOG=1: once a second, how many frames, and how long the port's own work
               on one took (mean and longest), without the wait for the screen */
            static int on = -1, n, slow; static double sum, worst, since;
            if (on < 0) on = getenv("OS_FRAMELOG") != NULL;
            if (on) {
                n++; sum += worked; if (worked > worst) worst = worked;
                if (whole < 0.002) slow++;
                since += (double)(SDL_GetPerformanceCounter() - frame_began) * tick;
                if (since >= 1.0) {
                    printf("frames %d in %.2f s; the port's work on one: mean %.2f ms, longest %.2f ms; %d came back in under 2 ms\n", n, since, sum / n * 1000.0, worst * 1000.0, slow);
                    fflush(stdout);
                    n = slow = 0; sum = worst = since = 0.0;
                }
            }
        }
    }

    if (g_s2_on) s2_race_leave();                /* (0x2b2a8: time attack's ghost) */
    if (g_s2_on && getenv("OS_S2MENU3D") && getenv("OS_FROM_MENU") && !(s2_mode & 0x80)) s2_race_results_keep();   /* (for the game's menu: S2-5zq) */
    if (g_s2_on && s2_mode == 2 && s2_champ() && s2_champ()->on && !s2_replaying()) {      /* a league's race: how it ended, for the report (a replay's is the race's) */
        s2_champ_t *c = s2_champ();
        c->nres = s2_results(c->res);
        c->report = 1;
    }
    if (records_ok) records_enter(track);        /* 0x2a1a8, 0x28f42 */
    if (!g_window_closed && !g_intro && !getenv("OS_DRIVE_DEMO") && !getenv("OS_DEMO") && !shot) {      /* 0x21d8c */
        Uint32 t0 = SDL_GetTicks();
        {
            for (;;) {
                float f = 1.0f - (float)(SDL_GetTicks() - t0) / 500.0f;
                if (f <= 0.0f) break;
                g_show_fade = f;                         /* (the palette's: the picture stands as it is) */
                volumes_apply(f);
                show_picture(tex);
                SDL_RenderClear(ren);
                SDL_RenderCopy(ren, tex, NULL, NULL);
                SDL_RenderPresent(ren);
                SDL_PumpEvents();
            }
        }
    }
    SDL_SetRelativeMouseMode(SDL_FALSE);
    /* (the window stays for the next part) */
    snd_close();
    /* started from the menu and left with ESC (not by closing the window): back to it */
    if (getenv("OS_FROM_MENU") && !g_window_closed && !getenv("OS_DRIVE_DEMO") && !getenv("OS_DEMO")) {
        unsetenv("OS_FROM_MENU");
        unsetenv("OS_INTRO");
        if (os_game() != 2) unsetenv("OS_CAR");      /* (Screamer 2's menu keeps what was chosen in these) */
        if (getenv("OS_CHAMP")) {                /* 0x29acc: nothing is recorded for a race that was left */
            char res[64];
            if (g_finished || g_game_over) {
                snprintf(res, sizeof res, "%d,%.2f,%d", g_final_rank ? g_final_rank : g_player_rank,
                         g_total_time, g_game_over && !g_finished);
                setenv("OS_CHAMP_RESULT", res, 1);
            } else unsetenv("OS_CHAMP_RESULT");
        }
        res_started();           /* handing over is not dying: the mark must not outlive this part */
        os_next(1, NULL, NULL);                  /* the menu next */
    }
    return 0;
}
