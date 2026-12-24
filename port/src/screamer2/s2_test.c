/*
 * s2_test.c - Screamer 2's test reports.  What is on the screen, beside a screenshot.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/scene.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_sim.h"
#include "screamer2/s2_test.h"

/* the cars where the game's routines have them, `t` of the way from the frame before to the
   last: a car's place is car +0x4d8 (x, height, y), its heading +0x4e8 with forward =
   (sin, -cos), which is the port's yaw as it is */
/* F12 in a race also writes shot_NNN.txt: every object that owns pixels of the picture, how
   many and where on the screen, and what it is -- a piece of the track (its model, record run,
   place, materials) or one of the race's own (a car, a shadow, a puff, a spark, an obstacle,
   moving scenery).  For finding what something on the screen is. */
static const char *s2_what(const scene_object *o, int *k)
{
    for (*k = 0; *k < S2_CARS; (*k)++) { if (o == g_s2_obj[*k]) return "car"; if (o == g_s2_shadow[*k]) return "car's shadow"; }
    for (*k = 0; *k < g_s2_npuff; (*k)++) if (o == g_s2_puff[*k]) return "smoke puff";
    for (*k = 0; *k < g_s2_nspark; (*k)++) if (o == g_s2_spark[*k]) return "spark";
    for (*k = 0; *k < g_s2_nobst; (*k)++) if (o == g_s2_obst[*k]) return "obstacle";
    for (*k = 0; *k < g_s2_nanimobj; (*k)++) if (o == g_s2_anim[*k]) return "moving scenery";
    *k = -1;
    return "other (the port's own)";
}
void shot_report(const char *ppm, const camera *cam)
{
    char name[96];
    snprintf(name, sizeof name, "%.*s.txt", (int)(strlen(ppm) > 4 ? strlen(ppm) - 4 : strlen(ppm)), ppm);
    FILE *f = fopen(name, "w");
    if (!f || !g_scene) { if (f) fclose(f); return; }
    const int nid = g_scene->count + g_ncar;
    int *cnt = calloc((size_t)nid + 1, sizeof(int)), *box = malloc(sizeof(int) * 4 * ((size_t)nid + 1));
    if (!cnt || !box) { free(cnt); free(box); fclose(f); return; }
    for (int i = 0; i < nid; i++) { box[4 * i] = box[4 * i + 1] = 1 << 30; box[4 * i + 2] = box[4 * i + 3] = -1; }
    for (int y = 0; y < FB_H; y++)
        for (int x = 0; x < FB_W; x++) {
            const int id = zb[y * FB_W + x] > 0.0f ? idb[y * FB_W + x] : -1;      /* (no depth: nobody's, whatever idb says) */
            if (id < 0 || id >= nid) continue;
            cnt[id]++;
            if (x < box[4 * id]) box[4 * id] = x; if (y < box[4 * id + 1]) box[4 * id + 1] = y;
            if (x > box[4 * id + 2]) box[4 * id + 2] = x; if (y > box[4 * id + 3]) box[4 * id + 3] = y;
        }
    fprintf(f, "picture %s, %dx%d; camera at %.0f %.0f height %.0f, heading %.3f, pitch %.3f\n", ppm, FB_W, FB_H, cam->x, cam->y, cam->z, cam->yaw, cam->pitch);
    if (g_s2_on && g_s2_obj[s2_player()]) fprintf(f, "the player's car at %.0f %.0f height %.0f\n", g_s2_obj[s2_player()]->x, g_s2_obj[s2_player()]->y, g_s2_obj[s2_player()]->z);
    fprintf(f, "pixels  screen box (x0 y0 x1 y1)  what\n");
    for (int id = 0; id < nid; id++) {
        if (!cnt[id]) continue;
        const scene_object *o = id < g_scene->count ? &g_scene->obj[id] : &g_car[id - g_scene->count];
        fprintf(f, "%6d  %3d %3d %3d %3d  ", cnt[id], box[4 * id], box[4 * id + 1], box[4 * id + 2], box[4 * id + 3]);
        if (id < g_scene->count) fprintf(f, "track piece V%d run %d", o->v, o->layer);
        else { int k; const char *w = s2_what(o, &k); fprintf(f, "%s %d", w, k); }
        fprintf(f, " at %.0f %.0f height %.0f, heading %.3f, pitch %.3f, roll %.3f", o->x, o->y, o->z, o->yaw, o->pitch, o->roll);
        if (o->m) {
            fprintf(f, "; %d faces, materials", o->m->nface);
            int seen = 0;
            for (int fi = 0; fi < o->m->nface && seen < 6; fi++) {
                const int mi = o->m->material[fi] / 16;
                int dup = 0;
                for (int fj = 0; fj < fi; fj++) if (o->m->material[fj] / 16 == mi) { dup = 1; break; }
                if (dup) continue;
                fprintf(f, " %d(routine %d)", mi, mi >= 0 && mi < MAT_MAX ? g_mat[mi].type : -1);
                seen++;
            }
        }
        fputc('\n', f);
    }
    free(cnt); free(box);
    fclose(f);
}
