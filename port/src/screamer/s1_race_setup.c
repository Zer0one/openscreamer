/*
 * s1_race_setup.c - a race of Screamer made ready.  Which of the track's two sets by the
 * detail, how far it is drawn, the lap's path, the backdrop, colours, materials and the
 * see-through table, the scene, the cars, and everything the race itself begins with.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "host/settings.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/path.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/text.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer/s1_draw_smoke.h"
#include "screamer/s1_draw_world.h"
#include "screamer/s1_hud.h"
#include "screamer/s1_race.h"
#include "screamer/s1_race_attack.h"
#include "screamer/s1_race_camera.h"
#include "screamer/s1_race_order.h"
#include "screamer/s1_race_setup.h"
#include "screamer/s1_sim_ai.h"
#include "screamer/s1_sim_drive.h"
#include "screamer/s1_sim_markers.h"
#include "screamer/s1_sim_player.h"
#include "screamer/s1_sim_props.h"
#include "screamer/s1_sound.h"

static scene sc;

/* 1: ready, with the lap's path in *road and the backdrop in *sk; 0: the track is not there */
int s1_race_setup(const char *data, int track, path **road, sky *sk)
{
    char gfxdir[512];
    /* the DETAIL option; OS_DETAIL=0..3 for one run */
    g_detail = getenv("OS_DETAIL") ? atoi(getenv("OS_DETAIL")) & 3 : g_cfg.detail & 3;
    /* the track's set is the DETAIL's, not the picture's size, in STARTL and STARTH alike (0x131ca):
       MAPnL only at LOW, MAPnH (more scenery) at MID and above */
    snprintf(gfxdir, sizeof gfxdir, "build/dec/MAP%dH/MAP%d.UNR", track, track);
    const int full = g_detail > 0 && os_exists(gfxdir);
    if (g_detail > 0 && !full) fprintf(stderr, "GFX/MAP%dH.DAT is not there: the track is drawn as at LOW detail\n", track);
    snprintf(gfxdir, sizeof gfxdir, "build/dec/MAP%d%c", track, full ? 'H' : 'L');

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

    snprintf(path_, sizeof path_, "build/dec/MAP%dL/MAP%d.BCK", track, track);
    if (sky_load(sk, path_) != 0)
        fprintf(stderr, "note: no backdrop at %s\n", path_);

    snprintf(path_, sizeof path_, "%s/MAP%d.COL", gfxdir, track);
    pal_load(path_);
    snprintf(path_, sizeof path_, "%s/MAP%d.MLB", gfxdir, track);
    mlb_load(path_);
    snprintf(path_, sizeof path_, "%s/MAP%d.SMG", gfxdir, track);
    {
        FILE *f = fopen(path_, "rb");
        size_t got = f ? fread(g_smg, 1, sizeof g_smg, f) : 0;
        /* the table has 64 rows.  (Not `sizeof g_smg`: the array has 112 rows since Screamer 2's
           smoke, and Screamer's file was then taken for missing -- its smoke, shadows and glass
           drawn as a dark half-mix, track 4's beams too.) */
        g_have_smg = got == 64 * 256;
        if (f) fclose(f);
        if (!g_have_smg) fprintf(stderr, "note: no blend table at %s\n", path_);
    }


    int nobj = scene_load(&sc, gfxdir, track);
    if (nobj > 0) scene_load_cells(&sc, gfxdir, track);
    s1_draw_world_reset();
    g_scene = (nobj && g_layer != 2) ? &sc : NULL;
    /* THE REVERSED TRACKS (option bit 8 of 0x1d270).  All the game does:
       the track's data comes from DATA\MAPnI.DAT instead of MAPn.DAT
       (0x13225: its own opponent lines, grid, markers, props) and the road's
       direction is turned round (0x12329: + pi on the centre points' angle).
       The pictures, the walls and the records are the ordinary track's. */
    g_reverse = strlen(data) > 0 && data[strlen(data) - 1] == 'I';
    if (g_reverse && g_scene)
        for (int i = 0; i < sc.ndir; i++) sc.dir[i].angle += (float)M_PI;
    path_drape(r);
    if (g_scene && !getenv("OS_NOCARS")) s1_cars_load(gfxdir);
    if (g_scene && g_ncar >= 0 && s1_car_mesh_ok[0]) {
        g_nspec = s1_cars_dtr_load(g_spec, S1_CAR_SPECS_MAX, "build/dec/GEN/CARS.DTR");
        if (g_nspec == 0) fprintf(stderr, "note: no build/dec/GEN/CARS.DTR -- no driving\n");
        s1_guides_build(r);
        walls_prepare();
        snprintf(path_, sizeof path_, "%s/MAP%d.MRK", data, track);
        s1_markers_load(path_);
        if (g_mode == S1_MODE_SLALOM) s1_gates_load(data, track);
        hud_load();
        s1_sound_load(data, track);
        snprintf(path_, sizeof path_, "%s/MAP%d%c.DTR", data, track, 'A' + s1_difficulty());
        s1_track_data_load(path_);
        s1_markers_reset();
        s1_player_car(r, s1_race_order_now()->car);
        s1_opponents_init(r, data, track);
        s1_smoke_init(gfxdir);
        s1_props_init(r, data, gfxdir, track);
        s1_attack_init(track);
        if (g_mode == S1_MODE_ATTACK) s1_race_restart(r);        /* the grid place goes by the recording */
        s1_anims_init(data, gfxdir, track);
        s1_trackside_init(data, track);
    }

    return 1;
}
