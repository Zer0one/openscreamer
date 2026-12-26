/*
 * s2_draw.c - Screamer 2's race as it is seen.  Cars, smoke, sparks, obstacles, the cameras and
 * the mirror.
 */

#include <ctype.h>
#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "engine/state.h"
#include "host/port.h"
#include "common/art.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_race.h"
#include "screamer2/s2_sim.h"
#include "screamerrally/sr_draw_order.h"
#include "screamerrally/sr_draw_transform.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_sim_drive.h"

/*
 * SCREAMER 2'S TWO DARKENING TABLES (0x5105e, made when the palette is set): for each of the
 * 256 colours the palette's nearest to 0.67 of it (table 0) and to 0.6 of it (table 1) -- the
 * first of equals; where the nearest is the colour itself, the nearest to 0.7 of that again.
 * Table 0 is the race screen's boxes (0x51698).  Table 1 is used by a filler at 0xc9030
 * (`mov al,[edi]; mov al,[table + al]; mov [edi],al` down each column of a face): WHICH faces
 * is not read.  It is NOT the cars' shadow, tried and taken back: the original's shadow is
 * soft-edged and its smoke see-through by degrees (build/png/s2_original_road.png), which
 * is the texel-as-strength blend the port's routine 224 does through MAPn.SMG.
 */
uint8_t g_s2_dark[2][256];
int     g_s2_dark_ok;
void s2_dark_make(void)
{
    static uint32_t made_for[256];
    static const float part[2] = { 0.67f, 0.6f };
    if (g_s2_dark_ok && !memcmp(made_for, g_pal, sizeof made_for)) return;
    memcpy(made_for, g_pal, sizeof made_for);
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < 256; i++) {
            const float want[3] = { (float)((g_pal[i] >> 16) & 255) * part[t], (float)((g_pal[i] >> 8) & 255) * part[t], (float)(g_pal[i] & 255) * part[t] };
            int best = 0;
            for (int pass = 0; pass < 2; pass++) {
                float least = 2.21e7f;
                const float k = pass ? 0.7f : 1.0f;
                for (int q = 0; q < 256; q++) {
                    const float dr = (float)((g_pal[q] >> 16) & 255) - want[0] * k, dg = (float)((g_pal[q] >> 8) & 255) - want[1] * k,
                                db = (float)(g_pal[q] & 255) - want[2] * k;
                    const float d = db * db + dg * dg + dr * dr;
                    if (d < least) { least = d; best = q; }
                }
                if (best != i) break;
            }
            g_s2_dark[t][i] = (uint8_t)best;
        }
    g_s2_dark_ok = 1;
}

/* SCREAMER 2'S PIECES BY THE CAMERA'S CELL: each cell of the road lists the cells seen from it (the
 * grid's fifth pair), and only their pieces are drawn, inside the bounds of the view and nearer than
 * the track is drawn + 8192.  The same
 * instructions as Rally's in the four programs (START65H 0x75c35, S2_3DFX 0x7be1c).  A cell without
 * a list keeps the bounds alone.  Returns NULL where nothing is left out. */
const uint8_t *s2_seen_cells(const camera *cam)
{
    static uint8_t seen[65536];
    if (os_game() != 2 || !g_scene->rally_map || g_far_z <= 0.0f || g_yd != 1) return NULL;   /* (a wide picture has no original) */
    const int16_t *turn = sr_turn_table[2047 - rally_turn_index(cam->yaw + (float)M_PI * .5f)];
    const int end = -(int)g_far_z - 4096;
    sr_scene_axis xs = sr_scan_axis((int)cam->x, (-57433*turn[1] + end*turn[0]) >> 14, (57433*turn[1] + end*turn[0]) >> 14);
    sr_scene_axis zs = sr_scan_axis((int)cam->y, (end*turn[1] + 57433*turn[0]) >> 14, (end*turn[1] - 57433*turn[0]) >> 14);
    const uint8_t *cells;
    const int n = scene_rally_visible_cells(g_scene, (int)cam->x, (int)cam->y, &cells);
    memset(seen, 0, sizeof seen);
    if (n) for (int k = 0; k < n; k++) {
        const uint32_t code = scene_cell_word(cells + 4*k);
        const int x = (int)(code & 0xffff), z = (int)(code >> 16);
        if (x < 256 && z < 256 && x >= xs.first_cell && x <= xs.last_cell && z >= zs.first_cell && z <= zs.last_cell) seen[z*256 + x] = 1;
    }
    else for (int z = zs.first_cell; z <= zs.last_cell && z < 256; z++)
        for (int x = xs.first_cell; x <= xs.last_cell && x < 256; x++) seen[z*256 + x] = 1;
    return seen;
}
mesh     g_s2_car[S2_CARS];
car_pose g_s2_pose[S2_CARS];
scene_object *g_s2_obj[S2_CARS];
int      g_s2_on;                 /* the game's own race routines are running (s2_sim.c) */
reflection_slide g_s2_slide[S2_CARS];
rally_reflection_motion g_s2_reflection[S2_CARS];

void s2_env_slide(const camera *cam)
{
    const float rate = s2_env_rate();
    if (s2_draws_as_dos()) {                            /* (the engine's own sums, worked out where it draws the car: draw.c) */
        for (int i = 0; i < g_s2_on && i < S2_CARS; i++)
            if (g_s2_obj[i]) { g_s2_reflection[i].rate = rate; g_s2_obj[i]->rally_reflection = &g_s2_reflection[i]; }
        return;
    }
    for (int i = 0; i < g_s2_on && i < S2_CARS; i++)
        if (g_s2_obj[i]) car_reflection_slide(&g_s2_slide[i], g_s2_obj[i], &g_s2_pose[i], cam, rate);
}

/* the race: four cars, one of each team, the player's (car 0; OS_CAR=0..4 its model) last
   on the grid as the game puts it; the others drive themselves */
scene_object *g_s2_shadow[S2_CARS];
int g_s2_mirror_on, g_s2_mirror_frame_ok = -1;      /* the mirror: on (R, OS_S2MIRROR); its frame's picture read */
/* (the mirror's camera after the game's last two frames, and how far between them the
   picture is: it is drawn in between like everything else, or what it shows would move
   17.7 times a second on a faster screen) */
s2_camera_state g_s2_mir_was, g_s2_mir_is;
int g_s2_mir_was_ok, g_s2_mir_is_ok;
static float g_s2_show_t = 1.0f;
mesh g_s2_smoke[2], g_s2_tri[2];
scene_object *g_s2_puff[S2_PUFFS], *g_s2_spark[S2_SPARKS];
int g_s2_npuff, g_s2_nspark;
#define S2_OBST_KINDS 8
static mesh g_s2_obst_mesh[S2_OBST_KINDS];
static char g_s2_obst_name[S2_OBST_KINDS][16];
int  g_s2_obst_kinds, g_s2_obst_base = -1, g_s2_nobst;
char g_s2_obst_dir[512];
scene_object *g_s2_obst[S2_OBST];
/* The game moves the sparks and the obstacles once a frame of its own, 17.7 times a second;
   like the cars they are drawn between its last two frames (s2_race_read keeps both), or a
   flying cone would jump from place to place on a faster screen. */
struct s2_spark_was g_s2_spark_was[S2_SPARKS], g_s2_spark_is[S2_SPARKS];
struct s2_obst_was g_s2_obst_was[S2_OBST], g_s2_obst_is[S2_OBST];
scene_object *g_s2_anim[S2_ANIMS];
int g_s2_nanimobj;
struct s2_anim_was g_s2_anim_was[40], g_s2_anim_is[40];

static mesh *s2_obst_mesh(const char *name)
{
    for (int k = 0; k < g_s2_obst_kinds; k++) if (!strcmp(g_s2_obst_name[k], name)) return g_s2_obst_mesh[k].nface ? &g_s2_obst_mesh[k] : NULL;
    if (g_s2_obst_kinds >= S2_OBST_KINDS || g_s2_obst_base < 0) return NULL;
    const int k = g_s2_obst_kinds++;
    char file[600], up[16];
    snprintf(g_s2_obst_name[k], sizeof g_s2_obst_name[k], "%s", name);
    snprintf(up, sizeof up, "%s", name);
    for (char *c = up; *c; c++) *c = (char)toupper((unsigned char)*c);
    snprintf(file, sizeof file, "%s/%s.3DX", g_s2_obst_dir, up);
    memset(&g_s2_obst_mesh[k], 0, sizeof g_s2_obst_mesh[k]);
    if ((s2_draws_as_dos() ? mesh_load_rally_vehicle : mesh_load)(&g_s2_obst_mesh[k], file) != 0) { fprintf(stderr, "note: no obstacle at %s\n", file); g_s2_obst_mesh[k].nface = 0; return NULL; }
    mesh_rebase(&g_s2_obst_mesh[k], g_s2_obst_base);
    return &g_s2_obst_mesh[k];
}

/* the puffs the game has on, as they stand after its last frame (they do not move, but for
   those of the car the chase view follows: 0x2073c) */
static void s2_puffs_show(float t)
{
    s2_puff p[S2_PUFFS];
    const int n = g_s2_npuff ? s2_puffs(p, g_s2_npuff) : 0;
    g_dbg_quad = getenv("OS_S2PUFFQUAD") != NULL;
    if (getenv("OS_S2PUFFLOG")) {                              /* a test: the puffs that are on, by car */
        int by[S2_CARS] = { 0 };
        for (int i = 0; i < n; i++) if (p[i].car >= 0 && p[i].car < S2_CARS) by[p[i].car]++;
        printf("puffs on: %d (by car: %d %d %d %d)", n, by[0], by[1], by[2], by[3]);
        for (int i = 0; i < n; i++) if (p[i].car == 0) { printf("; the player's first: kind %d at %d %d height %d, part %d; the car at %.0f %.0f", p[i].kind, p[i].x, p[i].y, p[i].height, p[i].phase, g_s2_obj[0] ? g_s2_obj[0]->x : 0.0f, g_s2_obj[0] ? g_s2_obj[0]->y : 0.0f); break; }
        printf("\n");
        for (int i = 0; i < n; i++) if (p[i].carried) printf("   carried puff of car %d, kind %d: from the car %d %d %d, part %d\n", p[i].car, p[i].kind, p[i].x, p[i].height, p[i].y, p[i].phase);
    }
    for (int i = 0; i < g_s2_npuff; i++) {
        scene_object *o = g_s2_puff[i];
        if (i >= n) { o->z = -1.0e6f; continue; }
        o->m = &g_s2_smoke[p[i].kind == 2];
        o->x = (float)p[i].x; o->y = (float)p[i].y; o->z = (float)p[i].height;
        /* (the car is drawn between two of the game's frames: a puff carried with it goes
           where the car is DRAWN, or it would run a frame ahead of it -- up to 900 units at
           100 mph, onto the car's tail and half the size) */
        if (p[i].carried && p[i].car >= 0 && p[i].car < S2_CARS && g_s2_obj[p[i].car]) {
            const scene_object *c = g_s2_obj[p[i].car];
            o->x += c->x; o->y += c->y; o->z += c->z;
        }
        o->phase = p[i].phase;
    }
    /* the sparks (0x2aeb9, 0x2cc74): small triangles thrown from where two cars touch, up to
       thirty at once by how hard, falling at 7848 a second squared and gone after two seconds */
    {
        int m = 0;
        for (int k = 0; k < S2_SPARKS && m < g_s2_nspark; k++) {
            if (!g_s2_spark_is[k].on) continue;
            const s2_spark *b = &g_s2_spark_is[k].s, *a = g_s2_spark_was[k].on ? &g_s2_spark_was[k].s : b;
            scene_object *o = g_s2_spark[m++];
            o->m = &g_s2_tri[b->kind];
            o->x = s2_between(a->x, b->x, t); o->y = s2_between(a->y, b->y, t); o->z = s2_between(a->height, b->height, t);
            o->pitch = s2_between(a->angle[0], b->angle[0], t); o->yaw = s2_between(a->angle[1], b->angle[1], t); o->roll = s2_between(a->angle[2], b->angle[2], t);
        }
        for (int i = m; i < g_s2_nspark; i++) g_s2_spark[i]->z = -1.0e6f;
        if (getenv("OS_S2PUFFLOG") && m) printf("sparks flying: %d\n", m);
    }
    /* the obstacles, where the game has them (0x30b29 stands them up, 0x2a639 knocks them,
       0x2c475 flies them): level they are (pi, the road's direction, pi) */
    {
        int m = 0;
        for (int k = 0; k < S2_OBST && m < g_s2_nobst; k++) {
            if (!g_s2_obst_is[k].on) continue;
            const s2_obstacle *b = &g_s2_obst_is[k].s, *a = g_s2_obst_was[k].on ? &g_s2_obst_was[k].s : b;
            mesh *mm = s2_obst_mesh(b->name);
            if (!mm) continue;
            scene_object *o = g_s2_obst[m++];
            o->m = mm;
            /* The game has an obstacle's MIDDLE at the ground and, drawing whole objects back
               to front, shows all of it.  With a depth test the lower half would be in the
               ground; letting the road not hide it made it show through crests and walls
               (Danik).  So it is stood ON the ground instead -- raised by what its model
               has below its middle -- and hidden by whatever is in front like anything else.
               The port's own. */
            float low = 0.0f;
            if (!s2_draws_as_dos()) for (int vi = 0; vi < mm->nvert; vi++) if (mm->vert[vi].y < low) low = mm->vert[vi].y;
            o->x = s2_between(a->x, b->x, t); o->y = s2_between(a->y, b->y, t); o->z = s2_between(a->height, b->height, t) - low;
            o->yaw = s2_between(a->angle[1], b->angle[1], t);
            o->pitch = s2_between(a->angle[0], b->angle[0], t) - 3.14159274f; o->roll = s2_between(a->angle[2], b->angle[2], t) - 3.14159274f;
        }
        for (int i = m; i < g_s2_nobst; i++) g_s2_obst[i]->z = -1.0e6f;
        if (getenv("OS_S2PUFFLOG") && m) printf("obstacles: %d\n", m);
    }
    /* the track's animations: an object along its path (0x2cee4), drawn between the game's
       last two frames; one that has just appeared starts where it is */
    {
        int m = 0;
        for (int k = 0; k < 40 && m < g_s2_nanimobj; k++) {
            if (!g_s2_anim_is[k].on) continue;
            const s2_anim *b = &g_s2_anim_is[k].s, *a = g_s2_anim_was[k].on ? &g_s2_anim_was[k].s : b;
            mesh *mm = s2_obst_mesh(b->name[0] == 's' ? b->name + 1 : b->name);
            if (!mm) continue;
            scene_object *o = g_s2_anim[m++];
            o->m = mm;
            o->sprite = b->faces_screen;
            o->x = s2_between(a->x, b->x, t); o->y = s2_between(a->y, b->y, t); o->z = s2_between(a->height, b->height, t);
            o->yaw = b->heading; o->pitch = -b->climb; o->roll = 0.0f;     /* (the game's up / down, +0x14, is the port's pitch the other way round:
                                                                                 the cable cars on track 4's slopes leant against their rails -- Danik) */
            if (getenv("OS_S2ANIMTURN")) { float a0 = 0, a1 = 0, a2 = 0; sscanf(getenv("OS_S2ANIMTURN"), "%f,%f,%f", &a0, &a1, &a2); o->pitch += a0; o->yaw += a1; o->roll += a2; }   /* a test */
        }
        for (int i = m; i < g_s2_nanimobj; i++) g_s2_anim[i]->z = -1.0e6f;
        if (getenv("OS_S2PUFFLOG") && m) printf("animations seen: %d; the first at %.0f %.0f height %.0f\n", m, (double)g_s2_anim[0]->x, (double)g_s2_anim[0]->y, (double)g_s2_anim[0]->z);
    }
    if (getenv("OS_S2PUFFTEST") && g_s2_npuff && g_s2_obj[0]) {       /* a test: one puff over the player's car, part-way through */
        scene_object *o = g_s2_puff[g_s2_npuff - 1];
        o->m = &g_s2_smoke[atoi(getenv("OS_S2PUFFTEST")) == 2];
        o->x = g_s2_obj[0]->x; o->y = g_s2_obj[0]->y; o->z = g_s2_obj[0]->z + 400.0f; o->phase = 30000;
        const int c = getenv("OS_S2PUFFCAR") ? atoi(getenv("OS_S2PUFFCAR")) : -1;
        if (c >= 0 && c < S2_CARS && g_s2_obj[c] && g_s2_npuff >= 5)    /* ...or five where car n stands, as its own would */
            for (int k = 0; k < 5; k++) {
                o = g_s2_puff[g_s2_npuff - 1 - k];
                o->m = &g_s2_smoke[atoi(getenv("OS_S2PUFFTEST")) == 2];
                o->x = g_s2_obj[c]->x + (float)(k % 3 - 1) * 300.0f; o->y = g_s2_obj[c]->y + (float)(k / 3) * 300.0f;
                o->z = g_s2_obj[c]->z; o->phase = 20000;
            }
    }
}

/* SCREAMER 2'S RACE PICTURE IS DRAWN BY RALLY'S ENGINE (NOTES2 S2-13, S2-14): in the four software
   programs the engine's machine code is that of Rally's four, but for the addresses, and S2_3DFX's
   (0x7c470, 0x7c574) is STRT3FX's.  Not a picture with more rows or columns than the originals have. */
int s2_draws_as_dos(void) { return software_draws_as_dos() || (os_renderer() && g_s == 2 && g_yd == 1 && !g_tall); }

float s2_half_turn(float a)
{
    while (a >  (float)M_PI) a -= 2 * (float)M_PI;
    while (a < -(float)M_PI) a += 2 * (float)M_PI;
    return a;
}
float s2_between(float a, float b, float t) { return a + (b - a) * t; }
float s2_angle_between(float a, float b, float t) { return a + s2_half_turn(b - a) * t; }
static void s2_race_show_cars(float t);
void s2_race_show(float t)
{
    g_s2_show_t = t;
    s2_race_show_cars(t);
    s2_puffs_show(t);                                   /* (after the cars: some puffs go where their car is drawn) */
}
static void s2_race_show_cars(float t)
{
    for (int i = 0; i < g_s2_on; i++) {
        const s2_car_state *a = &g_s2_was[i], *b = &g_s2_is[i];
        scene_object *o = g_s2_obj[i];
        o->x = s2_between((float)a->x, (float)b->x, t); o->y = s2_between((float)a->y, (float)b->y, t);
        o->z = s2_between((float)a->height, (float)b->height, t);
        o->yaw = s2_angle_between(a->angle[1], b->angle[1], t);
        /* the game's is + nose up, the port's tilt() + tail up */
        o->pitch = -s2_angle_between(a->angle[0], b->angle[0], t);
        o->roll = s2_angle_between(a->angle[2], b->angle[2], t);
        o->phase = b->look;     /* (which picture of each texture: brake lights, wheels' blur, dents -- s2_car_state.look) */
        g_s2_pose[i].env = b->env;                      /* (the reflections' picture) */
        if (getenv("OS_S2LOOKFLAGS")) o->phase = (int)strtol(getenv("OS_S2LOOKFLAGS"), NULL, 16);   /* a test: those flags drawn */
        /* the shadow lies on the ground under the car, at the ground's own slope (0x1f4a8; the
           game also moves it 30 units away from the camera and 2 under the road for its
           back-to-front drawing -- the port's depth test does not need that) */
        if (g_s2_shadow[i]) {
            scene_object *sh = g_s2_shadow[i];
            sh->x = o->x; sh->y = o->y; sh->yaw = o->yaw;
            sh->z = s2_between((float)a->ground, (float)b->ground, t) + 4.0f;
            sh->pitch = -s2_angle_between(a->ground_pitch, b->ground_pitch, t);
            sh->roll = s2_angle_between(a->ground_roll, b->ground_roll, t);
        }
        if (s2_draws_as_dos()) {                        /* (0x16878, 0x1f4a8: 2048ths of a turn, cut) */
            scene_object *const both[2] = { o, g_s2_shadow[i] };
            for (int k = 0; k < 2; k++) if (both[k]) {
                both[k]->yaw = sr_model_angle(both[k]->yaw);
                both[k]->pitch = -sr_model_angle(-both[k]->pitch); both[k]->roll = sr_model_angle(both[k]->roll);
            }
        }
        /* the wheels and the body on its springs, as 0x16878 gives them to the engine */
        car_pose *p = &g_s2_pose[i];
        p->per_wheel = 1;
        p->wheel_anchor = b->wheel_at;
        memset(p->role, 0, sizeof p->role);
        for (int k = 0; k < 4; k++) if (b->body_block[k] >= 0 && b->body_block[k] < 16) p->role[b->body_block[k]] = 1;
        for (int w = 0; w < 4; w++) {
            if (b->wheel_block[w][0] >= 0 && b->wheel_block[w][0] < 16) p->role[b->wheel_block[w][0]] = (unsigned char)(0x10 + w);
            if (b->wheel_block[w][1] >= 0 && b->wheel_block[w][1] < 16) p->role[b->wheel_block[w][1]] = (unsigned char)(0x20 + w);
        }
        /* (the game's turn is + towards the car's +X, as its heading; the port's wheel turns its
           front edge towards -X) */
        p->steer = -s2_angle_between(a->steer_shown, b->steer_shown, t);
        p->body_pitch = s2_angle_between(a->body_pitch, b->body_pitch, t);
        p->body_roll = s2_angle_between(a->body_roll, b->body_roll, t);
        if (s2_draws_as_dos()) { p->body_pitch = sr_model_angle(p->body_pitch); p->body_roll = sr_model_angle(p->body_roll); }
        p->body_drop = -s2_between((float)a->body_lift, (float)b->body_lift, t);
        for (int w = 0; w < 4; w++) {
            p->wheel_spin[w] = s2_angle_between(a->wheel_spin[w], b->wheel_spin[w], t);
            p->wheel_in[w] = s2_between((float)a->wheel_in[w], (float)b->wheel_in[w], t);
        }
        if (!b->shown) {                                /* (time attack's ghost, none to show) */
            o->z = -1.0e7f;
            if (g_s2_shadow[i]) g_s2_shadow[i]->z = -1.0e7f;
        }
    }
}

/* the view as the game's camera routine has it (s2_sim.c s2_view): its place, and its
   three angles -- the heading is a car's (forward = (sin, -cos)), down is negative, and
   the lean is the car's own, the other way round from the port's camera (checked on a
   bank: the ground under the car comes out level in view 2).  From inside the car (views
   2 and 6) the car is not drawn, as in the game (0x2b6b4 takes it off the list for the
   picture). */
const int g_s2_views[5] = { 2, 6, 4, 3, 1 };          /* F1..F4, the game's order (0x132b4) */
int g_s2_view = 0;                                    /* (a race starts in view 2: s2_race_start) */
static void s2_camera_place(camera *cam, const s2_camera_state *a, const s2_camera_state *b, float t)
{
    float angle[3];
    for (int k = 0; k < 3; k++) {
        float from = a->angle[k], to = b->angle[k];
        /* (the engine is given 2048ths of a turn, cut: 0x12bd8) */
        if (s2_draws_as_dos()) { from = sr_model_angle(from); to = sr_model_angle(to); }
        angle[k] = s2_angle_between(from, to, t);
    }
    cam->x = s2_between((float)a->x, (float)b->x, t); cam->y = s2_between((float)a->y, (float)b->y, t);
    cam->z = s2_between((float)a->height, (float)b->height, t);
    cam->yaw = atan2f(-cosf(angle[1]), sinf(angle[1]));
    cam->pitch = s2_half_turn(angle[0]);
    cam->roll = -s2_half_turn(angle[2]);
}
void s2_camera_show(camera *cam, float t)
{
    const s2_camera_state *a = &g_s2_cam_was, *b = &g_s2_cam_is;
    /* a change of view is at once, and so is a cut from one trackside camera to the next */
    if (a->view != b->view || (b->view == 1 && a->shot != b->shot)) t = 1.0f;
    /* the night's and the fog's distances are the view's (0x12d31: nearer in view 1 at night) */
    if (g_fade_on && g_s2_cond && b->fade_far > b->fade_near) { g_fade_near = (float)b->fade_near; g_fade_far = (float)b->fade_far; }
    s2_camera_place(cam, a, b, t);
    g_hide = (b->view == 2 || b->view == 6) ? g_s2_obj[s2_player()] : NULL;
    /* the scene's rows are the view's, the eye line 0.65 of them (0x12dff -> 0x4f6c4): view
       6 draws only down to the dashboard */
    /* (STARTH's rows are the screen's own: 400 is all of it, a wide picture has half of them) */
    const int rows = s2_screen_hi() ? b->rows / 2 : b->rows;
    if (rows > 0 && rows <= 200) {
        if (g_3dfx_rows) {
            /* The rows are the 400-row picture's, on 480; the dashboard's top edge with them. */
            g_vh = (int)((float)(rows * SY) * video_y_scale() + 0.5f); g_cy = EYE_LINE * (float)g_vh;
        }
        else if (rows == 200 || !g_tall) { g_vh = rows * SY + (rows == 200 ? g_tall : 0); g_cy = EYE_LINE * (float)g_vh; }
        else {
            /* a TALLER PICTURE with view 6's dashboard, which is put down by the bottom's HUD margin
               (LAY_BOT): the eye line is the rows above it, and the scene goes on behind it and under
               it to the bottom, as the views go on behind the HUD */
            g_cy = EYE_LINE * (float)(rows * SY + g_tall - g_hud_bot);
            g_vh = FB_H;
        }
    }
}

/*
 * THE MIRROR (s2_sim.c s2_mirror has what the game does).  The port draws the mirror's
 * scene first, into the top rows of the picture, keeps it squeezed and turned round, draws
 * the picture itself, and then lays the kept strip and its frame over it.  R turns it on and
 * off (OS_S2MIRROR=1 starts with it on); the game has it as an option of its menu.
 */
static int g_s2_mirror_have, g_s2_mirror_w, g_s2_mirror_h;
static os_pixel g_s2_mirror_px[(FB_MAXW / 2) * 100];
static int32_t g_s2_mirror_frame[FB_MAXW * FB_MAXH];

/*
 * TWO PLAYERS: THE PICTURE IN TWO HALVES (0x2b873 with the mode's 0x40; the same routine in the
 * five programs).  The first player's camera and the world, then the screen moved on by half its
 * rows and the second's, then two black rows.  A half view is the camera's rows halved less 2
 * (0x12dff with the camera's flag 0x20: 98 of 200, 198 of 400), the eye's line 0.65 of them cut to
 * a whole number (63, 128); the engine draws one row more than it is told (DOS: rows 0..98 hold
 * the scene), as Rally's two views (sr_battle_render_views, the same sums).  From inside a car
 * (view 2) that camera's car is not drawn.  No mirror, no "1ST" over the leader.
 * The black rows: 99 and 199 of 200; 198 and 398 of 400 -- the rows after them, 199 and 399, are
 * the track's background colour there (seen in DOS; the 256-colour program) -- and in the 3Dfx
 * program 198..201 and 398..399 of its 400 rows (237..241 and 477..479 of the screen's 480, seen in DOS).
 */
/* one view, `limit` the engine's last row where that is fewer than the screen's */
static void s2_render_view(const camera *cam, const sky *sk, int limit)
{
    if (!g_s2_on || !s2_draws_as_dos()) { render_frame(cam, sk); return; }
    const int projection = g_rally_race_projection, centre = g_rally_projection_centre, rows = g_rally_backdrop_rows, far_ = g_rally_track_far;
    const int height = g_rally_projection_rows;
    if (os_renderer()) {
        /* 400 rows for the engine, 480 on the screen; the mirror has its own (sr_draw_projection.h) */
        const int two = limit < 200 * g_s, seen = two ? limit : (int)lrintf((float)g_vh * 200.0f * (float)g_s / (float)FB_H);
        g_rally_race_projection = RALLY_PROJECT_GLIDE;
        g_rally_projection_centre = (int)(seen * .65);
        g_rally_projection_rows = two ? FB_H * 2 : FB_H;
        g_rally_backdrop_rows = seen < 200 * g_s ? seen : 400;
    } else {
        g_rally_race_projection = g_mirror_pass ? RALLY_PROJECT_SOFTWARE_MIRROR : RALLY_PROJECT_SOFTWARE;
        g_rally_projection_centre = (int)g_cy;
        g_rally_backdrop_rows = limit < 200 * g_s ? limit : g_vh < 200 * g_s ? g_vh : 400;
    }
    g_rally_track_far = g_far_z > 0.0f ? (int)g_far_z : (int)DRAWDIST_FAR;
    render_frame(cam, sk);
    g_rally_race_projection = projection; g_rally_projection_centre = centre; g_rally_backdrop_rows = rows; g_rally_track_far = far_; g_rally_projection_rows = height;
}

static void s2_render_two(const camera *cam, const sky *sk)
{
    os_pixel *surface = fb;
    const int height = FB_H, rows_was = g_vh;
    const float eye_was = g_cy;
    const scene_object *const hid = g_hide;
    const int logical_half = 100 * g_s, half = height / 2, extent = logical_half - 2, eye = (int)(extent * .65);
    camera second = *cam;
    {
        const s2_camera_state *a = &g_s2_cam2_was, *b = &g_s2_cam2_is;
        float t = g_s2_show_t;
        if (a->view != b->view || (b->view == 1 && a->shot != b->shot)) t = 1.0f;
        s2_camera_place(&second, a, b, t);
    }
    FB_H = half;
    g_vh = (extent + 1) * half / logical_half;
    g_cy = (float)eye * (float)half / (float)logical_half;
    for (int p = 0; p < 2; p++) {
        const int view = p ? g_s2_cam2_is.view : g_s2_cam_is.view, car = g_s2_cam_car[p];
        fb = surface + (size_t)p * (size_t)half * (size_t)FB_W;
        g_hide = (view == 2 || view == 6) && car >= 0 && car < S2_CARS ? g_s2_obj[car] : NULL;
        s2_render_view(p ? &second : cam, sk, extent);
    }
    fb = surface; FB_H = height; g_vh = rows_was; g_cy = eye_was; g_hide = hid;
    for (int y = 0; y < height; y++) {
        const int row = y * 200 * g_s / height;
        const int black = g_s == 1 ? row == 99 || row == 199
                        : os_renderer() ? (y >= 198 * height / 400 && y <= 201 * height / 400) || y >= 398 * height / 400
                        : row == 198 || row == 398;
        if (black) os_pixels_fill(fb + (size_t)y * FB_W, os_highcolor() ? os_pixel565(0) : 0, (size_t)FB_W);
        else if (g_s == 2 && !os_renderer() && (row == 199 || row == 399)) os_pixels_fill(fb + (size_t)y * FB_W, g_ground_colour >= 0 ? (os_pixel)g_ground_colour : 0, (size_t)FB_W);
    }
}

void s2_render(const camera *cam, const sky *sk)
{
    g_s2_mirror_have = 0;
    if (g_s2_on && s2_two_players()) { s2_render_two(cam, sk); return; }
    if (g_s2_on && g_s2_mirror_on && g_s2_mir_is_ok) {
        const s2_camera_state m = g_s2_mir_is, *b = &g_s2_mir_is, *a = g_s2_mir_was_ok ? &g_s2_mir_was : b;
        const float t = g_s2_show_t;
        camera mc = *cam;
        const scene_object *hid = g_hide;
        const int vh = g_vh, extra_rows = g_3dfx_rows; const float cy = g_cy, fy = g_focal_y;
        float shadow_z = 0.0f;
        s2_camera_place(&mc, a, b, t);
        g_focal_y /= video_y_scale(); g_3dfx_rows = 0; /* the mirror's own fixed artwork viewport */
        g_vh = s2_screen_hi() ? m.rows / g_yd : m.rows * SY; g_cy = EYE_LINE * (float)g_vh;
        const int glide = os_renderer() && s2_draws_as_dos();  /* (its own columns and rows, as Rally's: sr_glide_viewport) */
        if (glide) { g_vh = 84; g_cy = (28 + 45) * 1.2f - 34; }
        g_hide = g_s2_obj[s2_player()];                       /* (0x2b6b4: the car and its shadow are not in it) */
        if (g_s2_shadow[0]) { shadow_z = g_s2_shadow[0]->z; g_s2_shadow[0]->z = -1.0e6f; }
        g_mirror_pass = 1;
        s2_render_view(&mc, sk, 200 * g_s);
        g_mirror_pass = 0;
        g_s2_mirror_w = FB_W / 2; g_s2_mirror_h = g_vh;
        for (int y = 0; y < g_s2_mirror_h && y < 100; y++)
            for (int x = 0; x < g_s2_mirror_w; x++)
                g_s2_mirror_px[y * (FB_MAXW / 2) + x] = fb[y * FB_W + (glide ? x : FB_W - 2 - 2 * x)];
        g_s2_mirror_have = 1;
        if (g_s2_shadow[0]) g_s2_shadow[0]->z = shadow_z;
        g_hide = hid; g_vh = vh; g_cy = cy; g_focal_y = fy; g_3dfx_rows = extra_rows;
    }
    s2_render_view(cam, sk, 200 * g_s);
    if (g_s2_mirror_have) {
        LAY_TOP();                                            /* (the mirror is with the top's things in a taller picture) */
        const int x0 = 80 * g_s + s2_draws_as_dos(), y0 = (os_renderer() && s2_draws_as_dos() ? 34 : 14 * SY) + g_oy;   /* (columns 81 to 240, as Rally's) */
        for (int y = 0; y < g_s2_mirror_h && y0 + y < FB_H; y++)
            for (int x = 0; x < g_s2_mirror_w && x0 + x < FB_W; x++)
                fb[(y0 + y) * FB_W + x0 + x] = g_s2_mirror_px[y * (FB_MAXW / 2) + x];
        if (g_s2_mirror_frame_ok < 0) { g_s2_mirror_frame_ok = pkc_load(s2_screen_hi() ? "build/dec/GAME1/MIRROR_H.PKC" : "build/dec/GAME1/MIRROR_L.PKC", g_s2_mirror_frame); g_pkc_loads++; }
        if (g_s2_mirror_frame_ok > 0 && os_renderer() && s2_draws_as_dos()) {
            for (int y = 0; y < FB_H; y++) {                  /* (the 400 rows of the picture on the screen's, as the dashboard's) */
                const int32_t *from = g_s2_mirror_frame + sr_glide_sprite_row(y, ART_H, FB_H) * ART_W;
                for (int x = 0; x < ART_W && x < FB_W; x++) if (from[x] >= 0) fb[y * FB_W + x] = (os_pixel)from[x];
            }
        } else if (g_s2_mirror_frame_ok > 0) { LAY_TOP(); pkc_draw(g_s2_mirror_frame); }
    }
}

/* SCREAMER 2's TRACK_DATA (MAPnDAT.DTR): how far it is drawn (a negative depth), the
   background as red, green, blue, and as a palette entry -- the first five numbers */
/*
 * SCREAMER 2'S SEE-THROUGH TABLE (0x504f2, 0x508be, 0x503a1; called at 0x2ee76 when a race is
 * set up).  The program reads no .SMG file: it makes the table from the palette (its 6-bit
 * values) and two colours of the track's TRACK_DATA.  A row is, for each of the 256 colours,
 * the palette's nearest (the first of equals, by the squares of the three differences) to a
 * mixture; the texel of a see-through face (routine 208) picks the row:
 *    0 ..  31   towards "asmoke" (its rgb / 4), row i by i / 31         the smoke on the road
 *   32 ..  47   towards black, by i / 15                                 the cars' shadow
 *   48 ..  79   towards "a2smoke", by i / 31                             the dust off the road
 *   80 ..  95   brighter, x (1 + i / 15), no more than 63
 *   96 .. 111   towards white (63), by i / 15
 * (MAPn.SMG, which the files do have for six tracks, has black where the smoke's rows are.)
 */
static void s2_blend_rows(int first, int n, float r, float g, float b, int brighten)
{
    for (int row = 0; row < n; row++) {
        /* STARTL 0x443e4 and Italian S2 0x50850 round once, after adding 1. */
        const float t = brighten ? (float)(1.0 + (double)row / 15.0) : (float)row / (float)(n - 1);
        for (int i = 0; i < 256; i++) {
            float c[3] = { (float)(g_pal[i] >> 18 & 63), (float)(g_pal[i] >> 10 & 63), (float)(g_pal[i] >> 2 & 63) };
            const float to[3] = { r, g, b };
            for (int k = 0; k < 3; k++) {
                if (brighten) { c[k] = c[k] * t; if (c[k] > 63.0f) c[k] = 63.0f; }
                else c[k] = (float)(((double)to[k] - c[k]) * t + c[k]);
            }
            float least = 5e6f; int best = 0;
            for (int q = 0; q < 256; q++) {
                /* The x87 loop stores a float after accumulating each colour
                 * channel. Differences and squares are evaluated before that store. */
                const double dr = (double)(g_pal[q] >> 18 & 63) - c[0];
                const double dg = (double)(g_pal[q] >> 10 & 63) - c[1];
                const double db = (double)(g_pal[q] >> 2 & 63) - c[2];
                float d = (float)(dr * dr);
                d = (float)(dg * dg + d);
                d = (float)(db * db + d);
                if (d < least) { least = d; best = q; }
            }
            g_smg[(first + row) * 256 + i] = (uint8_t)best;
        }
    }
}
void s2_blend_make(const int smoke[3], const int dust[3])
{
    for (int row = 0; row < 112; row++) for (int i = 0; i < 256; i++) g_smg[row * 256 + i] = (uint8_t)i;
    /* (0x504f2: with all three of asmoke's below 0 only the shadow's rows -- the menu's rooms) */
    const int all = !(smoke[0] < 0 && smoke[1] < 0 && smoke[2] < 0);
    if (all) s2_blend_rows(0, 32, (float)(smoke[0] >> 2), (float)(smoke[1] >> 2), (float)(smoke[2] >> 2), 0);
    s2_blend_rows(32, 16, 0.0f, 0.0f, 0.0f, 0);
    if (all) {
        s2_blend_rows(48, 32, (float)(dust[0] >> 2), (float)(dust[1] >> 2), (float)(dust[2] >> 2), 0);
        s2_blend_rows(80, 16, 0.0f, 0.0f, 0.0f, 1);
        s2_blend_rows(96, 16, 63.0f, 63.0f, 63.0f, 0);
    }
    for (int i = 0; i < 80; ++i) {
        unsigned family = (unsigned)i >> 4;
        const int *rgb = family == 1 ? smoke : dust;
        g_high565_to[i] = family == 0 || family == 3 ? 0xff000000u : family == 4 ? 0xffffffffu :
            0xff000000u | (unsigned)(rgb[0] & 255) << 16 | (unsigned)(rgb[1] & 255) << 8 | (unsigned)(rgb[2] & 255);
        g_high565_amount[i] = all || family == 0 ? (float)(i & 15) / 15.0f : 0;
    }
    g_smg_rows = 112;
}
/* HIGH RESOLUTION (STARTH, docs/NOTES2.md S2-9): the menu at 640 x 400 with the H set; the game's
   routines then give every place in the screen's own pixels, and these draw them as given.  A WIDE
   picture (640 x 200 / 240: g_yd = 2) is the same game, the H set and STARTH's places,
   with every second row of its 400 (hud_put, pkc_draw, s2_menu_picture, s2_menu_dark, the clips halve the
   row) -- so this is "the H set", not "400 rows" */
int s2_screen_hi(void) { return g_s == 2; }

/*
 * THE STATE OF WHAT A RACE IS DRAWN FROM (engine/state.h): the mirror, the reflections' slide,
 * how far between the game's two frames the picture is, and the sparks, obstacles and
 * animations as those two frames left them -- their names are addresses on the routines' side
 * (s2_name_state).  The objects themselves are placed again for every picture (s2_race_show).
 */
void s2_draw_state_list(os_state *io)
{
    os_state_var(io, g_s2_slide); os_state_var(io, g_s2_reflection);
    os_state_var(io, g_s2_mirror_on);
    os_state_var(io, g_s2_mir_was); os_state_var(io, g_s2_mir_is); os_state_var(io, g_s2_mir_was_ok); os_state_var(io, g_s2_mir_is_ok);
    os_state_var(io, g_s2_show_t); os_state_var(io, g_s2_view);
    os_state_var(io, g_s2_spark_was); os_state_var(io, g_s2_spark_is);
    /* the obstacles' models are read when the game first names one (s2_obst_mesh): which they
       are, in the order they came -- reading makes that list again, keeping what is the same */
    {
        int32_t kinds = g_s2_obst_kinds;
        char name[S2_OBST_KINDS][16];
        memcpy(name, g_s2_obst_name, sizeof name);
        for (int k = kinds < 0 ? 0 : kinds; k < S2_OBST_KINDS; k++) memset(name[k], 0, sizeof name[k]);
        os_state_number(io, &kinds); os_state_var(io, name);
        if (os_state_reading(io) && g_s2_obst_base >= 0) {
            int same = 0;
            if (kinds < 0) kinds = 0; else if (kinds > S2_OBST_KINDS) kinds = S2_OBST_KINDS;
            while (same < kinds && same < g_s2_obst_kinds && !memcmp(name[same], g_s2_obst_name[same], sizeof name[same])) same++;
            for (int k = same; k < S2_OBST_KINDS; k++) { memset(g_s2_obst_name[k], 0, sizeof g_s2_obst_name[k]); memset(&g_s2_obst_mesh[k], 0, sizeof g_s2_obst_mesh[k]); }
            g_s2_obst_kinds = same;
            for (int k = same; k < kinds; k++) { name[k][sizeof name[k] - 1] = 0; s2_obst_mesh(name[k]); }
        }
    }
    /* the models of the puffs, sparks, obstacles and animations' objects: each is given its own
       when it is next shown, and one not shown keeps the last */
    {
        scene_object **const pool[4] = { g_s2_puff, g_s2_spark, g_s2_obst, g_s2_anim };
        const int count[4] = { g_s2_npuff, g_s2_nspark, g_s2_nobst, g_s2_nanimobj };
        const int most[4] = { S2_PUFFS, S2_SPARKS, S2_OBST, S2_ANIMS };     /* (a state is as long whatever the race has of them) */
        mesh *const table[3] = { g_s2_smoke, g_s2_tri, g_s2_obst_mesh };
        const int size[3] = { 2, 2, S2_OBST_KINDS };
        for (int p = 0; p < 4; p++)
            for (int i = 0; i < most[p]; i++) {
                scene_object *o = i < count[p] ? pool[p][i] : NULL;
                int32_t of = -1, at = 0;
                for (int t = 0; t < 3 && o && os_state_writing(io); t++)
                    if (o->m >= table[t] && o->m < table[t] + size[t]) { of = t; at = (int32_t)(o->m - table[t]); }
                os_state_number(io, &of); os_state_number(io, &at);
                if (os_state_reading(io) && o && of >= 0 && of < 3 && at >= 0 && at < size[of]) o->m = &table[of][at];
            }
    }
    for (int pass = 0; pass < 2; pass++) {
        struct s2_obst_was *o = pass ? g_s2_obst_is : g_s2_obst_was;
        struct s2_anim_was *a = pass ? g_s2_anim_is : g_s2_anim_was;
        for (int i = 0; i < S2_OBST; i++) {
            const char *name = o[i].s.name;
            o[i].s.name = NULL;                         /* (no address goes into a state) */
            os_state_var(io, o[i]);
            o[i].s.name = name;
            s2_name_state(io, &o[i].s.name);
        }
        for (int i = 0; i < 40; i++) {
            const char *name = a[i].s.name;
            a[i].s.name = NULL;
            os_state_var(io, a[i]);
            a[i].s.name = name;
            s2_name_state(io, &a[i].s.name);
        }
    }
}
