/*
 * track_test.c - the track's test reports.  Asked for by a switch before a race or a look round:
 * walls without the track's edge on them, what lies over a point, the pieces of a material, the
 * small flat pieces, drivable faces one over another, holes in the drivable area, and a map of it.
 */

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>

#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/path.h"
#include "common/scene.h"
#include "common/track.h"
#include "common/track_test.h"

void track_tests(const path *r)
{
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
}
