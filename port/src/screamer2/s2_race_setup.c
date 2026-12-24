/*
 * s2_race_setup.c - a race of Screamer 2 made ready.  Which of the track's sets by the detail
 * and the conditions, how far it is drawn, the lap's path, the backdrop, colours, materials,
 * the see-through and the distance tables, the scene, and the game's own race begun on it.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/path.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_race_order.h"
#include "screamer2/s2_race_setup.h"
#include "screamer2/s2_sim.h"

static scene sc;

/* 1: ready, with the lap's path in *road and the backdrop in *sk; 0: the track is not there */
int s2_race_setup(const char *data, int track, path **road, sky *sk)
{
    char gfxdir[512];
    /* the DETAIL option; OS_DETAIL=0..3 for one run */
    g_detail = getenv("OS_DETAIL") ? atoi(getenv("OS_DETAIL")) & 3 : g_cfg.detail & 3;
    /* SCREAMER 2: MAP<track><L|H><look><colours> (0x2e676).  The look is the track's
       condition & 1 (see g_s2_cond; tracks 5 and 7 have look 0 only); colours 1 = 256.
       The race's order says the condition (OS_COND=0..2 without a menu). */
    g_s2_cond = s2_race_order_now()->condition;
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

    /* (the two depths of the next lines are Screamer's: they stand until the track's own
       has been read from TRACK_DATA, further down -- and for good where that cannot be read) */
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
    if (path_build(r, path_) != 0) return 0;
    *road = r;

    snprintf(path_, sizeof path_, "%s/MAP%d.BCK", gfxdir, track);
    if (g_s2_cond == 2 || track == 7) { }           /* no backdrop there */
    else if (sky_load(sk, path_) != 0)
        fprintf(stderr, "note: no backdrop at %s\n", path_);

    snprintf(path_, sizeof path_, "%s/MAP%d.COL", gfxdir, track);
    pal_load(path_);
    snprintf(path_, sizeof path_, "%s/MAP%d.MLB", gfxdir, track);
    mlb_load(path_);
    snprintf(path_, sizeof path_, "%s/MAP%d.SMG", gfxdir, track);
    {
        FILE *f = fopen(path_, "rb");
        size_t got = f ? fread(g_smg, 1, sizeof g_smg, f) : 0;
        /* Screamer 2's table has 48 rows where Screamer's has 64 */
        g_have_smg = got == 64 * 256 || got == 48 * 256;
        if (f) fclose(f);
        if (!g_have_smg) {
            /* SCREAMER 2's track 7 has no MAP7.SMG (and the program no name for such a file:
               it must make the table itself -- not read).  Until then: the rows the shadow
               uses, 32..47, as the other tracks' files have them near enough -- the palette's
               nearest colour to 1 - 0.045 a row of each colour; the rest left as it is. */
            for (int row = 0; row < 64; row++)
                for (int i = 0; i < 256; i++) {
                    const float k = row >= 32 && row < 48 ? 1.0f - 0.045f * (float)(row - 32) : 1.0f;
                    long least = INT32_MAX; int best = i;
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

    int nobj = scene_load(&sc, gfxdir, track);
    if (nobj > 0) scene_load_cells(&sc, gfxdir, track);
    g_scene = (nobj && g_layer != 2) ? &sc : NULL;
    if (g_scene) path_from_road(r, &sc);
    path_drape(r);
    if (g_scene && !getenv("OS_NOCARS") && !getenv("OS_S2PHYS")) { s2_race_begin(track, gfxdir); s2_race_show(1.0f); }
    return 1;
}
