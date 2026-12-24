/*
 * s2_test.c - Screamer 2's test reports.  What is on the screen, beside a screenshot; the game's
 * car routines run by themselves; a race run for a while before one picture; the sprites' sheet.
 */

#include <math.h>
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
#include "common/text.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_sim.h"
#include "screamer2/s2_world.h"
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

/* a test of the game's own car routines: a car on the grid, the accelerator down
   (OS_S2KEYS: letters A B L R), OS_S2PHYS frames of s2_step() (OS_S2STEP=<seconds> another); a line every 25 */
int s2_test_phys(int track)
{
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

/* SCREAMER 2: OS_S2RUN=<frames> of the race first (OS_S2KEYS: letters A B L R held),
   then the picture from behind the player's car (OS_S2LOOK=<car> another's) */
void s2_test_run(camera *cam)
{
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
    s2_camera_show(cam, 1.0f);
    if (getenv("OS_S2ORBIT") || getenv("OS_S2LOOK")) {
        cam->yaw = atan2f(-cosf(c.angle[1]), sinf(c.angle[1]));
        cam->x = (float)c.x - cosf(cam->yaw) * 1300.0f; cam->y = (float)c.y - sinf(cam->yaw) * 1300.0f;
        cam->z = (float)c.height + 550.0f;
        cam->pitch = -0.274f; cam->roll = 0.0f; g_hide = NULL;
    }
    if (getenv("OS_S2ANIMLOOK")) {       /* a test: OS_S2ANIMLOOK=<row>,<degrees>,<distance>,<height>: look at that animation's object */
        int row = 0; float deg = 0.0f, far_ = 3000.0f, up = 300.0f;
        sscanf(getenv("OS_S2ANIMLOOK"), "%d,%f,%f,%f", &row, &deg, &far_, &up);
        if (row >= 0 && row < 40 && g_s2_anim_is[row].on) {
            const s2_anim *an = &g_s2_anim_is[row].s;
            cam->yaw = deg * (float)M_PI / 180.0f;
            cam->x = an->x - cosf(cam->yaw) * far_; cam->y = an->y - sinf(cam->yaw) * far_; cam->z = an->height + up;
            cam->pitch = -atanf(up / far_); cam->roll = 0.0f; g_hide = NULL;
            printf("animation %d \"%s\" at %.0f %.0f height %.0f, heading %.2f, climb %.3f\n", row, an->name, (double)an->x, (double)an->y, (double)an->height, (double)an->heading, (double)an->climb);
        } else { printf("animation %d is not to be seen now; those that are:", row); for (int k = 0; k < 40; k++) if (g_s2_anim_is[k].on) printf(" %d %s", k, g_s2_anim_is[k].s.name); printf("\n"); }
    }
    if (getenv("OS_S2ORBIT")) {          /* OS_S2ORBIT=<degrees round the car>,<distance>,<height> */
        float deg = 90.0f, far_ = 1500.0f, up = 200.0f;
        sscanf(getenv("OS_S2ORBIT"), "%f,%f,%f", &deg, &far_, &up);
        cam->yaw += deg * (float)M_PI / 180.0f;
        cam->x = (float)c.x - cosf(cam->yaw) * far_; cam->y = (float)c.y - sinf(cam->yaw) * far_;
        cam->z = (float)c.height + up;
        cam->pitch = -atan2f(up - 100.0f, far_);
    }
    printf("s2: car at %d %d height %d, speed %.1f, gear %d, road kinds under the wheels %d %d %d %d, look %04x\n", c.x, c.y, c.height, c.speed, c.gear,
           c.wheel_kind[0], c.wheel_kind[1], c.wheel_kind[2], c.wheel_kind[3], c.look);
}

/* a test: the sprites from number n on, each with its number */
void s2_test_sprites(void)
{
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
