/*
 * s1_draw_world.c - Screamer's walk through the scene as its DOS program does it: the cells in
 * front of the eye, the objects that can be seen, and their order from the furthest to the nearest.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/track.h"
#include "common/view.h"
#include "screamer/s1_draw_order.h"
#include "screamer/s1_draw_transform.h"
#include "screamer/s1_draw_world.h"
#include "screamer/s1_race.h"
#include "screamer/s1_sim_player.h"
#include "common/draw_order.h"
#include "common/draw_visibility.h"
#include "engine/state.h"

/* where a thing is and how it is turned, in the engine's own whole numbers: x, height, z; 2048 a turn */
typedef struct { int at[3], turn[3]; } s1_pose;

enum { S1_MENU_FAR = 43808 };              /* 0xd7a20, in the menu too */

static int s1_angle(float radians) { return (int)((double)radians * (1024.0 / M_PI)) & 2047; }  /* (towards 0, as 0x15c0c) */

/* the camera as the engine has it: cut to 1/2048 of a turn, for the backdrop too */
static camera s1_dos_camera(const camera *cam)
{
    const float step = (float)M_PI / 1024.0f;
    camera out = *cam;
    out.pitch = wrap_pi((float)s1_heading(cam->pitch) * step);
    out.yaw = (float)s1_heading(cam->yaw + (float)M_PI * .5f) * step - (float)M_PI * .5f;
    out.roll = -wrap_pi((float)s1_heading(-cam->roll) * step);
    return out;
}

typedef struct { draw_rotation view; int at[3], turn[3], far_z; } s1_eye;

/* the cars' reflections slide with what each moved since it was last drawn (0xc1fc0) */
static rally_reflection_motion s1_reflection[MAX_CARS];

void s1_draw_world_reset(void) { memset(s1_reflection, 0, sizeof s1_reflection); }

static s1_pose s1_where(const scene_object *so, int piece, const s1_eye *eye)
{
    s1_pose p = { { (int)so->x, (int)so->z, (int)so->y }, { 0, so->t, 0 } };
    if (piece) return p;                                /* (as stored: the port's own snap is not the game's) */
    if (so->shadow_owner) {
        /* 2 under the road; the player's is 20 further from the camera than the car as well (0x18cbc) */
        p.at[1] = (int)(so->z - 6.0f);
        if (so->shadow_owner == g_pobj) {
            const double dx = eye->at[0] - p.at[0], dz = eye->at[2] - p.at[2], d = sqrt(dx * dx + dz * dz);
            if (d > 0.0) { p.at[0] = (int)(p.at[0] - dx / d * 20.0); p.at[2] = (int)(p.at[2] - dz / d * 20.0); }
        }
    }
    p.turn[0] = s1_angle(-so->pitch); p.turn[1] = s1_heading(so->yaw); p.turn[2] = s1_angle(so->roll);
    if (so->sprite) {                                   /* 0x4bca0: turned to the camera */
        p.turn[0] = -eye->turn[0] & 2047; p.turn[1] = (eye->turn[1] - 1024) & 2047; p.turn[2] = 2047 - eye->turn[2];
    }
    return p;
}

/* a block's own place in its object, and its turn: a car's wheels, springs and lean (0x15c0c, 0x1c83c) */
static s1_pose s1_block_pose(const scene_object *so, const struct mesh_block *b)
{
    s1_pose p = { { (int)b->ox, (int)b->oy, (int)b->oz }, { b->bind_angles[0], b->bind_angles[1], b->bind_angles[2] } };
    const car_pose *car = so->pose;
    if (!car) return p;
    if (b->ox != 0.0f) {
        if (b->oz < 0.0f) p.turn[1] = s1_angle(car->steer);
        if (b->flags & 0x800) p.turn[0] = s1_angle(car->spin) & 0x7fe;
    } else {
        p.turn[0] = s1_angle(car->body_pitch); p.turn[2] = s1_angle(car->body_roll);
        p.at[1] = (int)(b->oy - car->body_drop);
    }
    return p;
}

typedef struct {
    const mesh *m;                      /* the version for its distance */
    int index, weight, flipped;
    int32_t matrix[12];                 /* the block to the camera: three rows and the place */
    int eye[3];                         /* the camera's place from the block's middle */
} s1_block;

static draw_rotation s1_frame_turn(const int16_t f[12])
{
    return (draw_rotation){{ { f[0], f[1], f[2] }, { f[3], f[4], f[5] }, { f[6], f[7], f[8] } }};
}

/* a block with frames, as it was modelled (mesh.c keeps its corners as the last frame placed them) */
static const struct mesh_part *s1_moving_part(const mesh *m, const struct mesh_block *b)
{
    for (int k = 0; k < m->nparts; k++) if (m->part[k].vbase == b->vbase && m->part[k].back) return &m->part[k];
    return NULL;
}

/* 0x8ad4c, 0x8ae38: one block made ready; 0 where that version has nothing */
static int s1_block_ready(s1_block *out, const scene_object *so, int bi, int piece,
                          const s1_eye *eye, const draw_rotation *actor, const draw_rotation *back, const int relative[3])
{
    const mesh *m = so->m;
    const struct mesh_block *b = &m->block[bi];
    const struct mesh_part *part = s1_moving_part(m, b);
    if (part) {
        /* a moving part: the frame has the turn, the place and the way back */
        const int f = m->nframes * (g_anim_clock & 0xffff) >> 16;
        const int16_t *go = part->frame + 12 * f, *home = part->back + 12 * f;
        const draw_rotation turn = s1_frame_turn(go), undo = s1_frame_turn(home);
        const int at[3] = { go[9], go[10], go[11] }, none[3] = { 0, 0, 0 };
        part_transform(&turn, actor, &eye->view, relative, at, out->matrix);
        eye_of_block_by(back, &undo, relative, none, out->eye);
        for (int i = 0; i < 3; i++) out->eye[i] += home[9 + i];
    } else {
        const s1_pose p = s1_block_pose(so, b);
        const draw_rotation undo = s1_rotation_inverse(p.turn);
        body_transform(actor, &eye->view, relative, p.at, p.turn, out->matrix);
        eye_of_block_by(back, &undo, relative, p.at, out->eye);
    }
    const int middle[3] = { (int)(b->center.x - b->ox), (int)(b->center.y - b->oy), (int)(b->center.z - b->oz) };
    const int distance = (int)mesh_rally_block_distance(middle, out->matrix);
    out->weight = piece ? -(distance >> 1) + (b->painter_near ? 0x2000 : 0) : -distance;
    out->m = m; out->index = bi; out->flipped = part != NULL;
    const int version = s1_block_version(out->weight, piece);
    if (version && m->detail) out->m = m->detail + version - 1;
    if (!piece) out->weight += b->painter_offset;
    if (eye->far_z <= 43808) out->weight = (int16_t)out->weight;    /* (ULTRA sees further than 16 bits) */
    b = &out->m->block[bi];
    if (bi >= out->m->nblock || !b->fcount) return 0;
    const int centre[3] = { (int)(b->center.x - b->ox), (int)(b->center.y - b->oy), (int)(b->center.z - b->oz) };
    for (int i = 0; i < 3; i++) out->eye[i] += centre[i];
    return 1;
}

/* 0xc1fc0: how far the reflections have slid */
static void s1_reflection_slide(rally_reflection_motion *motion, const int at[3], const draw_rotation *view, int slide[2])
{
    for (int k = 0; k < 2; k++) {
        double moved = 0;
        for (int i = 0; i < 3; i++) moved += (double)(at[i] - motion->last[i]) * ((float)view->axis[i][2 * k] * .000061035f);
        const double sum = (double)motion->sum[k] + (double)(float)moved * motion->rate;
        motion->sum[k] = (float)sum;
        slide[k] = (int)lrint(sum) & 255;
    }
    memcpy(motion->last, at, sizeof motion->last);
}

/* 0xc2230: the corner's place in the reflected picture */
static void s1_reflected(const int32_t v[3], const float n[3], const int slide[2], vtx *out)
{
    const double length = sqrt((double)v[0] * v[0] + (double)v[1] * v[1] + (double)v[2] * v[2]);
    const float x = (float)(v[0] / length), y = (float)(v[1] / length), z = (float)(v[2] / length);
    const double twice = 2.0 * ((double)x * n[0] + (double)y * n[1] + (double)z * n[2]);
    out->u = (float)(127 + (int)lrint((twice * n[0] - x) * 127.0) - slide[0]);
    out->v = (float)(127 + (int)lrint((twice * n[2] - z) * 127.0) - slide[1]);
}

static void s1_draw_block(const s1_block *b, int id, const int slide[2])
{
    static vtx seen[MESH_MAX_VERT];
    static float on_screen[MESH_MAX_VERT][3];
    static unsigned seen_at[MESH_MAX_VERT], stamp;
    static unsigned char out_of[MESH_MAX_VERT];
    const mesh *m = b->m;
    const struct mesh_block *blk = &m->block[b->index];
    const int32_t *M = b->matrix;
    const struct mesh_part *part = s1_moving_part(m, blk);
    const int origin[3] = { part ? 0 : (int)blk->ox, part ? 0 : (int)blk->oy, part ? 0 : (int)blk->oz };
    const vec3 *corners = part ? part->rest_vert - blk->vbase : m->vert, *normals = part ? part->rest_normal - blk->fbase : m->normal;
    int eye[3];
    memcpy(eye, b->eye, sizeof eye);
    s1_eye_stretch(eye);
    float turned[9];
    for (int i = 0; i < 9; i++) turned[i] = (float)M[i] * .000061035f;
    const int close = -M[11] <= blk->visibility_radius + 8;
    const unsigned row = mesh_rally_body_view(eye[0], eye[1], eye[2]);
    const int first = m->face_rows ? (int)m->face_rows[b->index].start[row] : blk->fbase;
    const int last = m->face_rows ? (int)m->face_rows[b->index].start[row + 1] : blk->fbase + blk->fcount;
    stamp++;
    for (int at = first; at < last; at++) {
        const int fi = m->face_rows ? m->ordered_faces[at] : at, nc = m->ncorner[fi], mi = m->material[fi] / 16;
        if (nc < 3 || mi < 0 || mi >= g_nmat || m->idx[fi][0] < 0) continue;
        const material *mat = &g_mat[mi];
        if (!mat->page && mat->type != 128) continue;
        const vec3 *corner = &corners[m->idx[fi][0]], *nr = &normals[fi];
        const int vertex[3] = { (int)corner->x - origin[0], (int)corner->y - origin[1], (int)corner->z - origin[2] };
        const int normal[3] = { (int)(nr->x * 16384), (int)(nr->y * 16384), (int)(nr->z * 16384) };
        if (g_cull && face_front(vertex, eye, normal) == b->flipped) continue;
        vtx in[4];
        float prj[4][3];
        unsigned all = 0x3f, any = 0;
        int k;
        for (k = 0; k < nc; k++) {
            const int vi = m->idx[fi][k];
            if (vi < 0) break;
            if (seen_at[vi] != stamp) {
                const vec3 *l = &corners[vi];
                const int32_t v[3] = { (int)l->x - origin[0], (int)l->y - origin[1], (int)l->z - origin[2] };
                int32_t o[3];
                for (int j = 0; j < 3; j++) o[j] = ((v[0] * M[j] + v[1] * M[3 + j] + v[2] * M[6 + j]) >> 14) + M[9 + j];
                seen[vi].x = (float)-o[0]; seen[vi].y = (float)o[1]; seen[vi].z = (float)-o[2];
                if (blk->has_vnormal) {
                    const vec3 *n = &m->vnormal[vi];
                    float t[3];
                    for (int j = 0; j < 3; j++) t[j] = (float)((double)n->x * turned[j] + (double)n->y * turned[3 + j] + (double)n->z * turned[6 + j]);
                    s1_reflected(o, t, slide, &seen[vi]);
                }
                out_of[vi] = (unsigned char)rally_project_cached(seen[vi].x, seen[vi].y, seen[vi].z, on_screen[vi]);
                seen_at[vi] = stamp;
            }
            in[k] = seen[vi];
            if (mat->type != 160) {
                in[k].u = (float)m->uv[vi][0] * (float)mat->su / 256.0f;
                in[k].v = (float)m->uv[vi][1] * (float)mat->sv / 256.0f;
            }
            memcpy(prj[k], on_screen[vi], sizeof prj[k]);
            all &= out_of[vi]; any |= out_of[vi];
        }
        if (k < nc || (close && rally_reject_near_face(in, nc, m->face_radius[fi]))) continue;
        if ((all & 3) || (!(any & 1) && (all & 0x3c))) continue;
        g_flat_colour = mat->page ? -1 : m->colour[fi] & 255;
        emit_face(in, prj, nc, any, mat, id);
        g_flat_colour = -1;
    }
}

static void s1_draw_one(const scene_object *so, int id, int piece, const s1_eye *eye)
{
    const s1_pose p = s1_where(so, piece, eye);
    const draw_rotation actor = rotation_make(p.turn), back = s1_rotation_inverse(p.turn);
    int relative[3];
    for (int i = 0; i < 3; i++) relative[i] = p.at[i] - eye->at[i];
    g_tex_phase = so->phase < 0 ? g_anim_clock & 0x3fff : so->phase >> 2;
    g_env_phase = so->pose ? so->pose->env : 0;
    g_obj_zbias = 1.0f; g_obj_sprite = g_obj_over = 0;
    memset(&g_obj_painter[id], 0, sizeof g_obj_painter[id]);
    s1_block blocks[MESH_MAX_PARTS];
    int order[MESH_MAX_PARTS], count = 0, slid = 0, slide[2] = { 0, 0 };
    for (int bi = 0; bi < so->m->nblock; bi++) {
        if (!s1_block_ready(&blocks[count], so, bi, piece, eye, &actor, &back, relative)) continue;
        int slot = count;
        while (slot && blocks[order[slot - 1]].weight > blocks[count].weight) { order[slot] = order[slot - 1]; slot--; }
        order[slot] = count++;
    }
    for (int i = 0; i < count; i++) {
        const s1_block *b = &blocks[order[i]];
        if (!slid && !piece && so->pose && b->m->block[b->index].has_vnormal) {
            rally_reflection_motion *motion = &s1_reflection[id - g_scene->count];
            /* 0x1813c: the player's, for all; the introduction and the menu have no player, and what the
               program starts with */
            motion->rate = g_intro || so < g_car || so >= g_car + MAX_CARS ? .008f : g_ppose.env ? .03f : .002f;
            s1_reflection_slide(motion, p.at, &eye->view, slide);
            slid = 1;
        }
        s1_draw_block(b, id, slide);
    }
}

typedef struct { int id, tie, weight; } s1_draw_entry;

static int s1_draw_order(const void *left, const void *right)
{
    const s1_draw_entry *a = left, *b = right;
    return a->weight == b->weight ? a->tie - b->tie : a->weight < b->weight ? -1 : 1;
}

/* the box the eye's own cell can carry (0x82ee0: x, height, z of two corners) */
static const int *s1_cell_box(const camera *cam, int box[4])
{
    const uint8_t *at;
    if (!scene_rally_visible_cells(g_scene, (int)cam->x, (int)cam->y, &at) ||
        (size_t)(at - g_scene->rally_map) + 24 > g_scene->rally_map_size) return NULL;
    static const int place[4] = { 0, 8, 12, 20 };
    for (int k = 0; k < 4; k++) box[k] = (int)scene_cell_word(at + place[k]);
    return box;
}

/* the scene's pieces, and the `n` things that move over them */
static void s1_draw_scene(const camera *cam, const scene_object *thing, int n)
{
    static s1_draw_entry entries[SCENE_MAX_OBJ + MAX_CARS];
    s1_eye eye = { .at = { (int)cam->x, (int)cam->z, (int)cam->y }, .far_z = g_rally_track_far,
                   .turn = { rally_turn_index(cam->pitch), rally_turn_index(cam->yaw + (float)M_PI * .5f), rally_turn_index(-cam->roll) } };
    eye.view = s1_rotation_inverse(eye.turn);
    const int far_z = eye.far_z, bottom = rally_view_bottom();
    /* The DOS program looks as far at every DETAIL: 52000 for an object's place, and cells to 56096
       ahead and 57433 to each side.  Only the port's ULTRA, whose far plane is beyond that, looks further. */
    const int depth = far_z > 43808 ? far_z + 12288 : 56096, width = far_z > 43808 ? (int)(depth * 1.0238341) : 57433;
    const int64_t reach = (int64_t)(depth - 4096) * (depth - 4096) >> 2;
    int box[4];
    const s1_scan scan = s1_scan_cells((int)cam->x, (int)cam->y, eye.turn[1], depth, width, s1_cell_box(cam, box));
    int count = 0;
    for (int id = 0; id < g_scene->count + n; id++) {
        const int moves = id >= g_scene->count;
        const scene_object *so = moves ? &thing[id - g_scene->count] : &g_scene->obj[id];
        if (!so->m || (moves ? so == g_hide || (g_hide && so->shadow_owner == g_hide) : !layer_wanted(so))) continue;
        if (so->z <= -1.0e6f) continue;                 /* (put away until it is wanted) */
        const s1_pose p = s1_where(so, !moves, &eye);
        const int x = p.at[0], y = p.at[2];
        if (moves) {
            if (x < scan.low[0] || x > scan.high[0] || y < scan.low[1] || y > scan.high[1]) continue;
        } else {
            const int column = so->cell & 255, row = so->cell >> 8;
            if (column < scan.first[0] || column > scan.last[0] || row < scan.first[1] || row > scan.last[1]) continue;
        }
        const int delta[3] = { x - eye.at[0], p.at[1] - eye.at[1], y - eye.at[2] };
        const int64_t units = s1_scene_distance(delta[0], delta[1], delta[2]);
        if (units >= reach || !sphere_in_view(delta, &eye.view, so->m->rally_scene_radius, far_z, g_s, 0,
                                                 g_rally_projection_centre >> 1, bottom >> 1)) continue;
        /* Equal ones as they were put in the list: cell by cell, layer 1 before layer 0; then what
           moves -- props and scenery, each car after its shadow, the smoke. */
        int tie;
        if (!moves) tie = so->cell * (2 * SCENE_MAX_OBJ) + (1 - so->layer) * SCENE_MAX_OBJ + id;
        else {
            const scene_object *owner = so->shadow_owner;
            const int slot = id - g_scene->count;
            tie = INT32_MAX - 4 * MAX_CARS + (owner ? MAX_CARS + 2 * (int)(owner - g_car) :
                  so->pose ? MAX_CARS + 2 * slot + 1 : so->sprite ? 3 * MAX_CARS + slot : slot);
        }
        entries[count++] = (s1_draw_entry){ id, tie, s1_scene_weight(units, so->m->rally_scene_bias, moves) };
    }
    qsort(entries, (size_t)count, sizeof *entries, s1_draw_order);
    for (int i = 0; i < count; i++) {
        const int id = entries[i].id;
        const int piece = id < g_scene->count;
        s1_draw_one(piece ? &g_scene->obj[id] : &thing[id - g_scene->count], id, piece, &eye);
    }
}

void s1_draw_world(const camera *cam) { s1_draw_scene(cam, g_car, g_ncar); }

/* one picture of the race */
void s1_render_race(const camera *cam, const sky *backdrop)
{
    if (!software_draws_as_dos()) { render_frame(cam, backdrop); return; }
    const camera eye = s1_dos_camera(cam);
    g_rally_race_projection = RALLY_PROJECT_SOFTWARE;
    g_rally_projection_centre = (int)g_cy;
    g_rally_backdrop_rows = g_vh < 200 * g_s ? g_vh : 400;
    g_rally_track_far = g_far_z > 0.0f ? (int)g_far_z : (int)DRAWDIST_FAR;
    render_frame(&eye, backdrop);
    g_rally_race_projection = RALLY_PROJECT_OFF;
}

/* 0x81830: the menu's picture, a list of things with no track under them.  Each counts as what moves in a
   race does; the far plane is the race's. */
void s1_draw_things(const camera *cam, const scene_object *thing, int n)
{
    const camera eye = s1_dos_camera(cam);
    const float far_z = g_far_z;
    g_rally_race_projection = RALLY_PROJECT_SOFTWARE;
    g_rally_projection_centre = (int)g_cy;
    g_rally_backdrop_rows = 400;
    g_rally_track_far = S1_MENU_FAR; g_far_z = (float)S1_MENU_FAR;
    g_lanes = 4;
    view_setup(&eye);
    g_tri_listing = 1;
    g_rally_paint_world = 1;
    s1_draw_scene(&eye, thing, n);
    raster_flush();
    g_rally_paint_world = 0;
    g_tri_listing = 0;
    g_far_z = far_z;
    g_rally_race_projection = RALLY_PROJECT_OFF;
}

/* THE RACE PICTURE'S STATE (engine/state.h): how far each car's reflections have slid */
void s1_world_state_list(os_state *io)
{
    os_state_var(io, s1_reflection);
}
