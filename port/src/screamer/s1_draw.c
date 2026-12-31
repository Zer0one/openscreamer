/*
 * s1_draw.c - Screamer's cars' models.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw.h"
#include "screamer2/s2_draw.h"
#include "common/draw_order.h"

mesh s1_car_mesh[7];
int  s1_car_mesh_ok[7];


/* load the seven car models; who drives which is decided later */
void s1_cars_load(const char *gfxdir)
{
    g_ncar = 0;
    for (int k = 0; k < 7; k++) {
        char file[600];
        snprintf(file, sizeof file, "%s/AUTO%02d.3DX", gfxdir, k);
        s1_car_mesh_ok[k] = (mesh_load_versioned(&s1_car_mesh[k], file) == 0);
    }
    char sfile[600];
    snprintf(sfile, sizeof sfile, "%s/SHADOW.3DX", gfxdir);
    g_shadow_ok = (mesh_load_versioned(&g_shadow_mesh, sfile) == 0);
}
