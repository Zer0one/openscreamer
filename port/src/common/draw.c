/*
 * draw.c - an object of the scene: placed, turned, its faces sent to the filler.
 */

#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "common/detail.h"
#include "common/draw.h"
#include "common/draw_frame.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/reflection_uv.h"
#include "common/scene.h"
#include "common/shadows.h"
#include "common/view.h"
#include "common/draw_clip.h"
#include "common/draw_column.h"
#include "common/draw_order.h"
#include "common/draw_projection.h"
#include "common/draw_transform.h"
#include "common/draw_visibility.h"
#include "screamerrally/sr_sim_drive.h"
#include "engine/state.h"

int   g_vehicle_reach = 1;
int   g_layer    = 3;      /* 0 / 1 = only that record run, 3 = both, 2 = none */

static void rally_reflection_slide(const scene_object *so,const draw_rotation *view,float *env_u,float *env_v)
{
    rally_reflection_motion *motion=so->rally_reflection;
    const int pos[3]={(int)so->x,(int)so->z,(int)so->y};
    float *output[2]={env_u,env_v};
    /* STRT3FX 0xbb3e0 reads the camera's float copy of its Q14
     * inverse, then stores the rotated delta as float before scaling. */
    for(int k=0;k<2;k++){
        double delta=0;
        for(int i=0;i<3;i++){
            float coefficient=(float)view->axis[i][2*k]*.000061035f;
            delta+=(double)(pos[i]-motion->last[i])*coefficient;
        }
        double sum=(double)motion->sum[k]+(double)(float)delta*motion->rate;
        motion->sum[k]=(float)sum;
        *output[k]=(float)(lrint(sum)&255);
    }
    memcpy(motion->last,pos,sizeof pos);
}


/* Clip far first so an inserted near vertex is projected only once. */
static void rally_project_vertex(float x,float y,float z,int crossing,float out[3])
{
    if(g_rally_race_projection==RALLY_PROJECT_SOFTWARE_MIRROR)project_software_mirror(x,y,z,crossing,g_s,os_highcolor(),out);
    else if(g_rally_race_projection==RALLY_PROJECT_SOFTWARE){
        project_software(x,y,z,crossing,g_s,g_rally_projection_centre,os_highcolor(),out);
        /* Screamer's STARTH doubles the row it has already cut, not the sum (0x8366e) */
        if(os_game()==OS_GAME_SCREAMER && g_s==2 && !crossing)
            out[1]=(float)(low_row(y,z)*2+g_rally_projection_centre);
    }
    else glide_project_logical(x,y,z,crossing,g_mirror_pass,g_mirror_pass?45:g_rally_projection_centre,out);
}

static void rally_draw_polygon(const vtx *in, int n, const material *m, int id)
{
    vtx far_cut[12], vertices[14];
    float projected[14][3];
    int far_crossing[12] = {0};
    int far_z = (int)lrintf(g_far_z);
    int glide = g_rally_race_projection==RALLY_PROJECT_GLIDE;
    int mirror = g_mirror_pass;
    int centre = mirror ? (glide ? 45 : (int)g_cy) : g_rally_projection_centre;
    int scale = glide ? 2 : g_s;
    int highcolour = glide || os_highcolor();
    float unit_u = packet_unit(glide,m->su), unit_v = packet_unit(glide,m->sv);
    if (far_z > 0) {
        int count = 0;
        for (int i = 0; i < n; ++i) {
            const vtx *a = &in[i], *b = &in[(i + 1) % n];
            int64_t za = llrintf(a->z), zb = llrintf(b->z);
            int inside = za <= far_z;
            if (inside) far_cut[count++] = *a;
            if (inside == (zb <= far_z)) continue;
            const vtx *p = inside ? a : b, *q = inside ? b : a;
            int64_t distance = far_z - (inside ? za : zb);
            int64_t span = inside ? zb-za : za-zb;
            int64_t x = llrintf(p->x), y = llrintf(p->y);
            far_crossing[count] = 1;
            far_cut[count++] = (vtx){
                (float)plane_coordinate(x,llrintf(q->x)-x,distance,span),
                (float)plane_coordinate(y,llrintf(q->y)-y,distance,span),
                (float)far_z, plane_texel(p->u,q->u,unit_u,distance,span),
                plane_texel(p->v,q->v,unit_v,distance,span)
            };
        }
        n = count;
        in = far_cut;
    }
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const vtx *a = &in[i], *b = &in[(i + 1) % n];
        int64_t za = llrintf(a->z), zb = llrintf(b->z);
        if (za >= 0) {
            if (far_crossing[i]) {
                int x = (int)a->x;
                material_far(m->type,highcolour,glide && mirror ? -x : x,(int)a->y,
                                   far_z,scale,mirror,centre,projected[count]);
            } else rally_project_vertex(a->x,a->y,a->z,0,projected[count]);
            vertices[count++] = *a;
        }
        if ((za >= 0) == (zb >= 0)) continue;
        const vtx *inside = za >= 0 ? a : b, *outside = za >= 0 ? b : a;
        int64_t zi = za >= 0 ? za : zb, zo = za >= 0 ? zb : za;
        vtx cut = {
            (float)near_coordinate(inside->x, outside->x, zi, zo),
            (float)near_coordinate(inside->y, outside->y, zi, zo), 0,
            plane_texel(inside->u,outside->u,unit_u,zi,zi-zo),
            plane_texel(inside->v,outside->v,unit_v,zi,zi-zo)
        };
        int x=(int)cut.x;
        if(!material_near(m->type,highcolour,glide && mirror?-x:x,
                                (int)cut.y,scale,mirror,centre,projected[count]))return;
        vertices[count++] = cut;
    }
    if (count >= 3) emit_face(vertices, projected, count, 0, m, id);
}

/* The DOS lower clipping plane is inclusive. Presentation clips the
 * extra scanline to the allocated buffer afterwards. */
int rally_view_bottom(void)
{
    if (g_mirror_pass) return 35*g_s;
    return g_rally_backdrop_rows<400 ? g_rally_backdrop_rows : 200*g_s;
}

unsigned rally_project_cached(float x, float y, float z, float projected[3])
{
    if (rintf(z) <= 0.f) return 1;
    rally_project_vertex(x,y,z,0,projected);
    return ((g_far_z > 0.f && rintf(z) >= rintf(g_far_z)) << 1) |
           ((projected[0] > 320*g_s-1) << 2) | ((projected[0] < 0.f) << 3) |
           ((projected[1] < 0.f) << 4) | ((projected[1] > rally_view_bottom()) << 5);
}

/* ------------------------------------------------------------------- scene */

/* a mesh corner in world space; local Y is up, local X/Z are on the ground */
/* tilt a local vector: pitch lifts the nose (+Z), roll lifts the +X side */
static vec3 tilt(const scene_object *so, const vec3 *l)
{
    /* (the sines of the last tilt asked for are kept: a car's every corner asks for the same) */
    static float of_pitch, of_roll, cp = 1.0f, sp, cr = 1.0f, sr;
    vec3 r = *l;
    if (so->pitch != 0.0f) {
        if (so->pitch != of_pitch) { of_pitch = so->pitch; cp = cosf(of_pitch); sp = sinf(of_pitch); }
        float y = r.y * cp + r.z * sp, z = r.z * cp - r.y * sp;
        r.y = y; r.z = z;
    }
    if (so->roll != 0.0f) {
        if (so->roll != of_roll) { of_roll = so->roll; cr = cosf(of_roll); sr = sinf(of_roll); }
        float x = r.x * cr - r.y * sr, y = r.y * cr + r.x * sr;
        r.x = x; r.y = y;
    }
    return r;
}

void place(const scene_object *so, float c, float s, const vec3 *l,
                  float out[3])
{
    vec3 t = tilt(so, l);
    out[0] = so->x + t.x * c - t.z * s;
    out[1] = so->y + t.x * s + t.z * c;
    out[2] = so->z + t.y;
}

/* the faces the column writers are given: jobs can be read by the row worker until raster_flush
   returns, so they stand here, one after another and round again */
static rally_soft_face soft_faces[2048];
static size_t soft_next;

/*
 * A face whose corners are in view space AND on the screen already (prj: x, y
 * and 1/depth, worked out once a corner however many faces share it).  One
 * that crosses the near or the far plane goes the long way, to be cut.  Of
 * the rest, those with no pixel's centre in them are dropped here -- at a
 * distance that is half of all there are -- and the others listed as they
 * are, with no more dividing.
 */
void emit_face(const vtx *in, float prj[][3], int nc, unsigned any, const material *m, int id)
{
    if (any & 3) { rally_draw_polygon(in, nc, m, id); return; }
    vtx clipped[CLIP_CAPACITY];
    float screen[CLIP_CAPACITY][3];
    fade_for(in,nc);
    {
        int glide = g_rally_race_projection == RALLY_PROJECT_GLIDE;
        int highcolour = glide || os_highcolor();
        int flat = m->type == 128;
        face_bounds bounds;
        if (!face_extents_visible(prj,nc,m->type,highcolour,g_s==2,&bounds)) return;
        /* Screamer drops a face that reaches this far out, and cuts the others along the screen, without
         * their depth (STARTL 0xdb517 and the clippers after it). */
        const int first = os_game() == OS_GAME_SCREAMER;
        const int reach = g_s == 2 ? 23000 : 16000;     /* STARTH's fillers, STARTL's */
        if (first && (bounds.left<=-reach || bounds.top<=-reach || bounds.right>reach || bounds.bottom>reach)) return;
        int right = 320*g_s-1, bottom = rally_view_bottom();
        int limit = right - (g_s==2 && highcolour);
        /* The textured writers compare a packed X:Y to X:0. The flat
         * writer clears the low words before the viewport comparisons. */
        int on_right = !flat && (uint16_t)bounds.bottom != 0;
        if (bounds.left==bounds.right || bounds.right<0 || bounds.left>limit ||
            (bounds.left==limit && on_right) || bounds.bottom<0 || bounds.top>bottom) return;
        if (bounds.left<0 || bounds.top<0 || bounds.bottom>bottom ||
            bounds.right>limit || (bounds.right==limit && on_right)) {
            float unit_u = packet_unit(glide,m->su), unit_v = packet_unit(glide,m->sv);
            screen_vertex points[CLIP_CAPACITY];
            for (int k = 0; k < nc; k++)
                points[k] = (screen_vertex){{(int)prj[k][0],(int)prj[k][1]},
                    (int16_t)(int)(unit_u ? floorf(in[k].u/unit_u) : 0),
                    (int16_t)(int)(unit_v ? floorf(in[k].v/unit_v) : 0),-rintf(in[k].z)};
            nc=screen_clip(points,nc,flat?limit:right,bottom,flat,first);
            if (nc<3) return;
            for (int k = 0; k < nc; k++) {
                float depth = -rintf(points[k].z);
                clipped[k]=(vtx){.z=depth,.u=rintf(points[k].u)*unit_u,.v=rintf(points[k].v)*unit_v};
                screen[k][0]=(float)points[k].xy[0];
                screen[k][1]=(float)points[k].xy[1];
                screen[k][2]=1.f/(depth+128.f);
            }
            prj=screen;
            in=clipped;
        }
        if (glide ? !g_mirror_pass && id >= 0 && g_obj_vehicle[id] : 1)
            if (face_turned_away(prj,nc,glide)) return;
        if (glide) for (int k = 0; k < nc; k++)
            glide_viewport(prj[k],g_mirror_pass,FB_W,g_rally_projection_rows);
    }
    float x0 = prj[0][0], x1 = x0, y0 = prj[0][1], y1 = y0;
    for (int k = 1; k < nc; k++) {
        if (prj[k][0] < x0) x0 = prj[k][0];
        if (prj[k][0] > x1) x1 = prj[k][0];
        if (prj[k][1] < y0) y0 = prj[k][1];
        if (prj[k][1] > y1) y1 = prj[k][1];
    }
    if (!(x1 >= 0 && x0 <= FB_W && y1 >= 0 && y0 <= FB_H)) return;
    if (x1 - x0 < 1.0f && iceil(x0 - 0.5f) > ifloor(x1 - 0.5f)) return;       /* between two columns of centres */
    if (y1 - y0 < 1.0f && iceil(y0 - 0.5f) > ifloor(y1 - 0.5f)) return;       /* between two rows */
    tri_job j;
    j.soft_face = NULL;
    j.m = m; j.id = id;
    j.flat = g_flat_colour; j.fade = g_fade_row;
    j.tex_phase = g_tex_phase; j.env_phase = g_env_phase;
    if ((m->type == 160 || m->type == 16 || m->type == 64 || material_blends(m->type) ||
         (m->type == 128 && os_game() == OS_GAME_SCREAMER)) && !os_renderer() &&
        nc <= CLIP_CAPACITY && x0 >= -32768 && x1 < 32768 && y0 >= -32768 && y1 < 32768) {
        /* Jobs can be read by the row worker until raster_flush returns. */
        if (soft_next == sizeof soft_faces / sizeof soft_faces[0]) { raster_flush(); soft_next = 0; }
        rally_soft_face *face = &soft_faces[soft_next++];
        face->count = nc;
        face->min_x = (int)lrintf(x0);
        face->max_x = (int)lrintf(x1);
        for (int k = 0; k < nc; ++k)
            face->vertex[k] = (column_vertex){(int)lrintf(prj[k][0]),(int)lrintf(prj[k][1]),
                (int)floorf(in[k].u*8),(int)floorf(in[k].v*8),prj[k][2]};
        j.soft_face = face;
        raster_list(&j);
        return;
    }
    if (g_rally_race_projection != RALLY_PROJECT_GLIDE) {
        /* The DOS writers sample at whole columns and rows, ends included,
         * where the loops below test the centre of each pixel. */
        for (int k = 0; k < nc; k++) { prj[k][0] += .5f; prj[k][1] += .5f; }
    }
    j.ax = prj[0][0]; j.ay = prj[0][1]; j.ia = prj[0][2]; j.au = in[0].u; j.av = in[0].v;
    for (int k = 1; k + 1 < nc; k++) {
        j.bx = prj[k][0]; j.by = prj[k][1]; j.ib = prj[k][2]; j.bu = in[k].u; j.bv = in[k].v;
        j.cx = prj[k + 1][0]; j.cy = prj[k + 1][1]; j.ic = prj[k + 1][2]; j.cu = in[k + 1].u; j.cv = in[k + 1].v;
        raster_list(&j);
    }
}

int layer_wanted(const scene_object *so)
{
    if (g_layer == 3) return 1;
    return so->layer == g_layer;
}
scene_object g_car[MAX_CARS];
int          g_ncar;
const scene_object *g_hide;     /* not drawn: the player's car, seen from inside */

static int32_t *rally_vis_table;

int rally_load_visibility(void)
{
    if(rally_vis_table)return 1;
    FILE *f=os_visibility_table_open();
    if(!f)return 1; /* Some installations omit the tabulated 81/128 ramp. */
    rally_vis_table=malloc(VIS_COUNT*sizeof *rally_vis_table);
    if(!rally_vis_table){fclose(f);return 0;}
    unsigned char bytes[4];
    int i=0;
    while(i<VIS_COUNT && fread(bytes,1,4,f)==4){
        uint32_t word=(uint32_t)os_read16(bytes)|((uint32_t)os_read16(bytes+2)<<16);
        rally_vis_table[i++]=(int32_t)word;
    }
    int ok=i==VIS_COUNT && fgetc(f)==EOF && !ferror(f);
    if(!ok){free(rally_vis_table);rally_vis_table=NULL;}
    fclose(f);
    return ok;
}

int rally_reject_near_face(const vtx *in,int count,int radius)
{
    int32_t point[4][3];
    for(int i=0;i<4;i++){
        const vtx *v=&in[i<count?i:0];
        point[i][0]=-(int32_t)lrintf(v->x);
        point[i][1]=(int32_t)lrintf(v->y);
        point[i][2]=-(int32_t)lrintf(v->z);
    }
    return visibility_decision(rally_vis_table,radius,point)==0;
}

int rally_turn_index(float quantized)
{
    return (int)lrintf(quantized*(1024.f/(float)M_PI))&2047;
}

static void rally_block_view_axes(float out[4][3],int m[12],int eye[3],const scene_object *object,const struct mesh_block *block,int index,int role,
                                 const draw_rotation *actor,const draw_rotation *view,const int32_t relative[3])
{
    int angles[3];
    memcpy(angles,index<object->nblock_record?&object->block_record[index][2]:block->bind_angles,sizeof angles);
    int32_t origin[3]={(int)block->ox,(int)block->oy,(int)block->oz};
    if(object->pose && (role & 0x30) && role>=0 && object->pose->wheel_anchor){
        const car_pose *pose=object->pose;
        int w=role & 3;
        sr_wheel_block_pose(role,pose->wheel_anchor[w],(int)pose->wheel_in[w],
                              pose->wheel_spin[w],-pose->steer,angles,origin);
    }else if(object->pose && role==1){
        angles[0]=rally_turn_index(object->pose->body_pitch);
        angles[1]=0;
        angles[2]=rally_turn_index(object->pose->body_roll);
        origin[1]-=(int)object->pose->body_drop;
    }
    eye_of_block(actor,relative,origin,angles,eye);
    body_transform(actor,view,relative,origin,angles,m);
    for(int k=0;k<3;k++){
        /* The host uses positive camera depth and opposite transverse X. */
        int sign=k==1?1:-1;
        for(int i=0;i<3;i++)out[i][k]=(float)(sign*m[i*3+k])/16384.f;
        out[3][k]=(float)(sign*m[9+k])-
            (block->ox*out[0][k]+block->oy*out[1][k]+block->oz*out[2][k]);
    }
}

void draw_object(const scene_object *so, int id, const camera *cam)
{
    scene_object placed;
    const int piece = g_scene && id >= 0 && id < g_scene->count && so == &g_scene->obj[id];
    if (so->shadow_owner) {
        if (!place_scene_shadow(&placed, so, cam)) return;
        so = &placed;
    }
    const mesh *mm = so->m;
    const int authored_vehicle = mm->detail && mm->face_rows && !so->sprite && !piece;
    const int ordered_faces = mm->face_rows && !so->sprite;
    g_tex_phase = (so->phase < 0) ? (g_anim_clock & 0x3fff) : so->phase >> 2;
    g_env_phase = so->pose ? so->pose->env : 0;
    float dx = so->x - cam->x, dy = so->y - cam->y, dz = so->z - cam->z;
    if (id >= 0 && id < (int)(sizeof g_obj_vehicle / sizeof g_obj_vehicle[0])) g_obj_vehicle[id] = (unsigned char)authored_vehicle;
    float centre[3] = { so->x, so->y, so->z };
    vtx vc;
    to_view(centre, &vc);
    const float c = cosf(so->yaw), sn = sinf(so->yaw);
    /*
     * THE TRACK'S PIECES, QUICKLY (2026-10-11: on a small ARM a triangle cost
     * four microseconds before it was even filled).  A piece has no wheels,
     * no suspension, no tilt and no reflections, so:
     *  - a face turned away is dropped FIRST, by its normal and the eye's
     *    place in the piece's own frame -- nothing of it is worked out;
     *  - a corner goes from the piece's frame to the view in one step (three
     *    rows of three numbers), once however many faces share it;
     *  - a face wholly behind the eye, beyond the far plane or off one side
     *    of the picture is dropped before it is cut and set up.
     * Faces are drawn in the same order as below, to the same picture.
     */
    /* (the other actors of the engine's list: shadow, obstacles, sparks, the track's animations: whole numbers throughout) */
    const int fixed_plain=!os_renderer() && !piece && !so->pose && !so->mat && !mm->nframes;
    const int sprite = so->sprite && !fixed_plain;       /* (a puff of smoke in whole numbers is a model turned to the camera) */
    int plain_piece = !fixed_plain && !ordered_faces && !so->pose && !so->sprite && ((so->pitch == 0.0f && so->roll == 0.0f) || so->mat) && mm->nvert <= MESH_MAX_VERT;
    for (int i = 0; plain_piece && i < mm->nblock && !so->mat; i++) if (mm->block[i].has_vnormal) plain_piece = 0;
    if (plain_piece) {
        static vtx seen[MESH_MAX_VERT];
        static unsigned seen_at[MESH_MAX_VERT], stamp;
        static unsigned char seen_out[MESH_MAX_VERT];    /* which sides of the picture the corner is outside of */
        static float seen_prj[MESH_MAX_VERT][3];         /* where on the screen it is, and 1 / its depth */
        float ax_[3][3];                                 /* where the piece's x, y (up) and z point, in view space */
        float dirs[3][3] = { { c, sn, 0.0f }, { 0.0f, 0.0f, 1.0f }, { -sn, c, 0.0f } };
        if (so->mat) for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) dirs[a][b] = so->mat[a * 3 + b];
        for (int a = 0; a < 3; a++) {
            const float fx = g_vc * dirs[a][0] + g_vs * dirs[a][1];
            const float x = g_vs * dirs[a][0] - g_vc * dirs[a][1];
            const float y = g_vcp * dirs[a][2] - g_vsp * fx;
            ax_[a][0] = x * g_vcr + y * g_vsr;
            ax_[a][1] = y * g_vcr - x * g_vsr;
            ax_[a][2] = g_vsp * dirs[a][2] + g_vcp * fx;
        }
        /* the eye, in the piece's frame (each of its axes' share of the way to the eye) */
        const float ex_ = -(dirs[0][0] * dx + dirs[0][1] * dy + dirs[0][2] * dz),
                    ey_ = -(dirs[1][0] * dx + dirs[1][1] * dy + dirs[1][2] * dz),
                    ez_ = -(dirs[2][0] * dx + dirs[2][1] * dy + dirs[2][2] * dz);
        const int   culling = g_cull;
        stamp++;
        for (int fi = 0; fi < mm->nface; fi++) {
            const int nc = mm->ncorner[fi];
            if (nc < 3) continue;
            const int mi = mm->material[fi] / 16;
            if (mi < 0 || mi >= g_nmat) continue;
            const material *mat = &g_mat[mi];
            g_flat_colour = -1;
            if (!mat->page) {
                if (mat->type != 128) continue;
                g_flat_colour = mm->colour[fi] & (os_highcolor() ? 65535 : 255);
            }
            const int v0 = mm->idx[fi][0];
            if (v0 < 0) continue;
            if (culling) {
                const vec3 *nr = &mm->normal[fi], *l0 = &mm->vert[v0];
                if ((nr->x != 0.0f || nr->y != 0.0f || nr->z != 0.0f) &&
                    (l0->x - ex_) * nr->x + (l0->y - ey_) * nr->y + (l0->z - ez_) * nr->z < 0.0f) continue;
            }
            vtx in[4];
            float prj[4][3];
            int ok = 1;
            unsigned all = 0x3f, any = 0;                /* bits: 1 behind the eye, 2 beyond the far plane, 4 8 16 32 off a side */
            const float su = (float)mat->su * (1.0f / 256.0f), sv = (float)mat->sv * (1.0f / 256.0f);
            for (int k = 0; k < nc; k++) {
                const int vi = mm->idx[fi][k];
                if (vi < 0) { ok = 0; break; }
                if (seen_at[vi] != stamp) {
                    const vec3 *l = &mm->vert[vi];
                    const float x = vc.x + l->x * ax_[0][0] + l->y * ax_[1][0] + l->z * ax_[2][0];
                    const float y = vc.y + l->x * ax_[0][1] + l->y * ax_[1][1] + l->z * ax_[2][1];
                    const float z = vc.z + l->x * ax_[0][2] + l->y * ax_[1][2] + l->z * ax_[2][2];
                    seen[vi].x = x; seen[vi].y = y; seen[vi].z = z;
                    seen_out[vi] = rally_project_cached(x, y, z, seen_prj[vi]);
                    seen_at[vi] = stamp;
                }
                const vtx *v = &seen[vi];
                in[k].x = v->x; in[k].y = v->y; in[k].z = v->z;
                in[k].u = (float)mm->uv[vi][0] * su;
                in[k].v = (float)mm->uv[vi][1] * sv;
                if (mat->type == 160 && so->mat && mm->face_block[fi] >= 0 && mm->block[mm->face_block[fi]].has_vnormal) {
                    /* a reflecting face of an object the engine turns (Screamer 2's menu: the cars):
                       the same sum as below, the corner's normal turned as the object is; no slide */
                    const vec3 *nv = &mm->vnormal[vi];
                    const float nx = nv->x * ax_[0][0] + nv->y * ax_[1][0] + nv->z * ax_[2][0];
                    const float ny = nv->x * ax_[0][1] + nv->y * ax_[1][1] + nv->z * ax_[2][1];
                    const float nz = nv->x * ax_[0][2] + nv->y * ax_[1][2] + nv->z * ax_[2][2];
                    const int refl_profile = reflection_profile();
                    float direction[2];
                    os_reflection_direction(v->x,v->y,v->z,nx,ny,nz,g_vcr,g_vsr,refl_profile,direction);
                    in[k].u = os_reflection_texel(direction[0],0,mat->su,refl_profile);
                    in[k].v = os_reflection_texel(direction[1],0,mat->sv,refl_profile);
                }
                prj[k][0] = seen_prj[vi][0]; prj[k][1] = seen_prj[vi][1]; prj[k][2] = seen_prj[vi][2];
                all &= seen_out[vi]; any |= seen_out[vi];
            }
            if(ok && mm->face_radius){
                const struct mesh_block *block=&mm->block[mm->face_block[fi]];
                float origin=vc.z+block->ox*ax_[0][2]+block->oy*ax_[1][2]+block->oz*ax_[2][2];
                if(lrintf(origin)<=block->visibility_radius+8LL &&
                   rally_reject_near_face(in,nc,mm->face_radius[fi]))continue;
            }
            /* every corner behind the eye, or beyond the far plane; or none behind and all off one side */
            if (!ok || (all & 3) || (!(any & 1) && (all & 0x3c))) { g_flat_colour = -1; continue; }
            emit_face(in, prj, nc, any, mat, id);
            g_flat_colour = -1;
        }
        return;
    }

    static vtx q_seen[MESH_MAX_VERT];                 /* the quick way's corners in view space, and each block's turn and shift */
    static unsigned q_seen_at[MESH_MAX_VERT], q_stamp;
    static unsigned char q_out[MESH_MAX_VERT];
    static float q_prj[MESH_MAX_VERT][3];
    static float q_ref[MESH_MAX_VERT][2];             /* a reflecting corner's place in the reflected picture */
    static unsigned q_ref_at[MESH_MAX_VERT];
    static float q_m[32][4][3], q_eye[32][3];
    q_stamp++;
    /* a car's sines, once for all its faces */
    float pose_bpc = 1.0f, pose_bps = 0.0f, pose_brc = 1.0f, pose_brs = 0.0f;
    float pose_scs = 1.0f, pose_ssn = 0.0f;
    if (so->pose) {
        pose_bpc = cosf(so->pose->body_pitch); pose_bps = sinf(so->pose->body_pitch);
        pose_brc = cosf(so->pose->body_roll);  pose_brs = sinf(so->pose->body_roll);
        pose_scs = cosf(so->pose->steer);      pose_ssn = sinf(so->pose->steer);
    }
    int fixed_actor=authored_vehicle &&
                    ((so->pose && !so->mat) || so->rally_menu_angles);
    draw_rotation actor_axes,view_axes;
    int32_t relative[3];
    int fixed_scenery=piece && ordered_faces && !mm->nframes;
    if(fixed_actor || fixed_scenery || fixed_plain){
        int angles[3]={rally_turn_index(-so->pitch),rally_turn_index(so->yaw),rally_turn_index(so->roll)};
        int camera_angles[3]={rally_turn_index(cam->pitch),rally_turn_index(cam->yaw+(float)M_PI*.5f),rally_turn_index(-cam->roll)};
        if(so->sprite){angles[0]=-camera_angles[0]&2047;angles[1]=(camera_angles[1]-1024)&2047;angles[2]=(2047-camera_angles[2])&2047;}
        actor_axes=rotation_make(so->rally_menu_angles?so->rally_menu_angles:angles);
        draw_rotation camera_axes=rotation_make(camera_angles);
        view_axes=rotation_inverse(&camera_axes);
        relative[0]=(int)so->x-(int)cam->x;
        relative[1]=(int)so->z-(int)cam->z;
        relative[2]=(int)so->y-(int)cam->y;
    }
    const mesh *primary = mm;
    struct prepared_block {
        const mesh *model;
        int index, first, stop, weight, fixed_transform;
    } blocks[MESH_MAX_PARTS];
    int order[MESH_MAX_PARTS], block_count = 0;
    for (int first = 0, next; first < primary->nface; first = next) {
        const int bi = primary->face_block[first];
        next = first + 1;
        while (next < primary->nface && primary->face_block[next] == bi) next++;
        mm = primary;
        /* a car's wheel block: turned about its own axle, the front ones
           steered as well (0x15c0c writes these angles into the block records) */
        const struct mesh_block *blk = &primary->block[bi];
        const int role = (so->pose && bi < 16) ? so->pose->role[bi] : -1;
        const int wheel = role >= 0 ? (role & 0x30) != 0 : (so->pose && blk->ox != 0.0f);
        const int body = (so->pose && !wheel && (role < 0 || role == 1) &&
                          (so->pose->body_pitch != 0.0f || so->pose->body_roll != 0.0f ||
                           so->pose->body_drop != 0.0f));
        const float bpc = body ? pose_bpc : 1.0f, bps = body ? pose_bps : 0.0f;
        const float brc = body ? pose_brc : 1.0f, brs = body ? pose_brs : 0.0f;
        float wcs = 1.0f, wsn = 0.0f, scs = 1.0f, ssn = 0.0f, wup = 0.0f;
        if (wheel) {
            /* SCREAMER 2 (0x16878): every wheel has its own turning and its own spring */
            const int w = role & 3;
            if (role & 0x10) { wcs = cosf(so->pose->wheel_spin[w]); wsn = sinf(so->pose->wheel_spin[w]); }
            if (w == 0 || w == 2) { scs = pose_scs; ssn = pose_ssn; }      /* (0x16878: wheels 0 and 2 steer) */
            wup = -so->pose->wheel_in[w];
        }

        int fixed_block=fixed_scenery || fixed_plain || (fixed_actor && (role>=0 || so->rally_menu_angles));
        int dos_matrix[12], local_eye[3];
        if(fixed_block){
            rally_block_view_axes(q_m[bi],dos_matrix,local_eye,so,blk,bi,role,&actor_axes,&view_axes,relative);
        }else if (!sprite) {
            static const float unit[4][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            /* A unit vector translated to a distant world position loses low bits before
             * subtraction: the three basis vectors are rotated directly, only the origin is a point. */
            float img[4][3];
            for (int a = 0; a < 4; a++) {
                const int vector = a != 0;
                vec3 lv = { unit[a][0], unit[a][1], unit[a][2] };
                if (wheel) {
                    float ox = vector ? 0 : blk->ox, oy = vector ? 0 : blk->oy, oz = vector ? 0 : blk->oz;
                    float x = lv.x - ox, y = lv.y - oy, z = lv.z - oz;
                    float y2 = y * wcs - z * wsn, z2 = z * wcs + y * wsn;
                    lv.x = ox + x * scs + z2 * ssn;
                    lv.y = oy + y2 + (vector ? 0 : wup);
                    lv.z = oz + z2 * scs - x * ssn;
                }
                if (body) {
                    float y = lv.y * bpc - lv.z * bps, z = lv.z * bpc + lv.y * bps;
                    float x = lv.x * brc - y * brs;
                    lv.y = y * brc + lv.x * brs - (vector ? 0 : so->pose->body_drop);
                    lv.x = x; lv.z = z;
                }
                vtx o;
                if (ordered_faces && so->mat) {
                    /* The menu has already built the actor's three world axes.
                     * Its yaw field stays zero. Apply the axes to points and
                     * normals before the authored face and block ordering. */
                    const float *m = so->mat;
                    float world[3];
                    for (int k = 0; k < 3; ++k)
                        world[k] = lv.x*m[k] + lv.y*m[3+k] + lv.z*m[6+k];
                    if (vector) view_direction(world[0],world[1],world[2],&o);
                    else {
                        world[0] += so->x; world[1] += so->y; world[2] += so->z;
                        to_view(world,&o);
                    }
                } else if (vector) {
                    vec3 t = tilt(so, &lv);
                    view_direction(t.x*c - t.z*sn, t.x*sn + t.z*c, t.y, &o);
                } else {
                    float wp[3];
                    place(so, c, sn, &lv, wp);
                    to_view(wp, &o);
                }
                img[a][0] = o.x; img[a][1] = o.y; img[a][2] = o.z;
            }
            for (int a = 0; a < 3; a++) {
                for (int j = 0; j < 3; j++)
                    q_m[bi][a][j] = img[a+1][j];
                q_m[bi][3][a] = img[0][a];
            }
        }
        if(fixed_block){
            q_eye[bi][0]=local_eye[0]+blk->ox;
            q_eye[bi][1]=local_eye[1]+blk->oy;
            q_eye[bi][2]=local_eye[2]+blk->oz;
        }else if(!sprite){
            /* the eye's place in the block's own frame (the turn undone: its rows are at right angles) */
            for (int a = 0; a < 3; a++)
                q_eye[bi][a] = -(q_m[bi][a][0] * q_m[bi][3][0] + q_m[bi][a][1] * q_m[bi][3][1] + q_m[bi][a][2] * q_m[bi][3][2]);
        }
        int begin = first, stop = next, weight = 0;
        const vec3 center = primary->block[bi].center;
        const float (*m)[3] = q_m[bi];
        uint32_t block_distance=0;
        if (ordered_faces) {
            int local[3] = {(int)(center.x-blk->ox), (int)(center.y-blk->oy), (int)(center.z-blk->oz)};
            if (!fixed_block) {
                for (int axis=0; axis<3; axis++) {
                    int sign=axis==1?1:-1;
                    for (int k=0; k<3; k++) dos_matrix[3*k+axis]=sign*(int)lrintf(m[k][axis]*16384.f);
                    dos_matrix[9+axis]=sign*(int)lrintf(blk->ox*m[0][axis]+blk->oy*m[1][axis]+blk->oz*m[2][axis]+m[3][axis]);
                }
            }
            block_distance=mesh_rally_block_distance(local,dos_matrix);
            weight=mesh_rally_weight_from_distance(block_distance,blk->painter_offset);
        }
        if (primary->detail && (so->pose || authored_vehicle) && !sprite) {
            const int far_distance = (os_game() == OS_GAME_SCREAMER2 && !os_renderer() ? 6000 : 8000) * g_vehicle_reach;
            const int near_distance = 2000 * g_vehicle_reach;
            int bank;
            if(ordered_faces) {
                bank = block_distance >= (unsigned)far_distance ? 2 : (g_mirror_pass || block_distance >= (unsigned)near_distance);
            }else{
                float xyz[3];
                for (int axis=0; axis<3; axis++)
                    xyz[axis] = center.x*m[0][axis] + center.y*m[1][axis] + center.z*m[2][axis] + m[3][axis];
                bank = mesh_vehicle_detail(xyz[0], xyz[1], xyz[2], g_mirror_pass, near_distance, far_distance);
            }
            if (bank) mm = primary->detail + bank - 1;
            blk = &mm->block[bi];
            if (ordered_faces && !blk->fcount) continue;             /* (a version the model has not: 0x7e41c) */
            begin = blk->fbase;
            stop = begin + blk->fcount;
        } else if (primary->detail && piece && ordered_faces) {
            weight = mesh_scenery_weight(block_distance, blk->painter_near);
            const int bank = mesh_scenery_bank(weight, g_mirror_pass);
            if (!g_ultra) weight = (int16_t)weight;         /* (it sees further than 16 bits) */
            if (bank) mm = primary->detail + bank - 1;
            blk = &mm->block[bi];
            if (!blk->fcount) continue;
            begin = blk->fbase;
            stop = begin + blk->fcount;
        }
        struct prepared_block *out = &blocks[block_count];
        *out = (struct prepared_block){mm, bi, begin, stop, weight, fixed_block};
        int slot = block_count;
        /* Blocks arrive in ascending index order, the original tie-breaker. */
        while (ordered_faces && slot && blocks[order[slot-1]].weight > weight) {
            order[slot] = order[slot-1];
            slot--;
        }
        order[slot] = block_count++;
    }
    float env_u=so->pose?so->pose->env_u:0, env_v=so->pose?so->pose->env_scroll:0;
    int reflection_updated=0;
    for (int n = 0; n < block_count; n++) {
        const struct prepared_block *part = &blocks[order[n]];
        const int bi=part->index;
        mm = part->model;
        const struct mesh_block *blk = &mm->block[bi];
        if (fixed_actor && blk->has_vnormal && so->rally_reflection && !reflection_updated) {
            /* STRT3FX 0xbb3b3..0xbb59b. The previous position starts at
             * zero and belongs to the drawn actor across all viewports. */
            rally_reflection_slide(so,&view_axes,&env_u,&env_v);
            reflection_updated=1;
        }
        int begin=part->first, stop=part->stop;
        if (primary->detail) q_stamp++; /* Vertex indices are local to the selected mesh. */
        const uint16_t *face_order = NULL;
        int face_eye[3]={0};
        if (ordered_faces || part->fixed_transform) {
            /* Original block-space eye plus the signed center at block+4.
             * The mesh coordinates already include the block translation. */
            face_eye[0]=(int)lrintf(q_eye[bi][0]-blk->ox)+(int)(blk->center.x-blk->ox);
            face_eye[1]=(int)lrintf(q_eye[bi][1]-blk->oy)+(int)(blk->center.y-blk->oy);
            face_eye[2]=(int)lrintf(q_eye[bi][2]-blk->oz)+(int)(blk->center.z-blk->oz);
        }
        if (ordered_faces) {
            unsigned view=mesh_rally_body_view(face_eye[0],face_eye[1],face_eye[2]);
            face_order = mm->ordered_faces;
            begin = (int)mm->face_rows[bi].start[view];
            stop = (int)mm->face_rows[bi].start[view+1];
        }
        for (int at = begin; at < stop; at++) {
            int fi = face_order ? face_order[at] : at;
            int nc = mm->ncorner[fi];
            if (nc < 3) continue;
            int mi = mm->material[fi] / 16;
            if (mi < 0 || mi >= g_nmat) continue;
            const material *mat = &g_mat[mi];
            /*
             * ROUTINE 128 IS A FLAT COLOUR, not a blank (0xd8844): the face is
             * filled with the palette index in its own record, +0x02.  The cars'
             * TYRES are made of it -- so is the underside -- and until this was
             * drawn a wheel was only its hub disc, a cardboard circle (Danik).
             */
            g_flat_colour = -1;
            if (!mat->page) {
                if (mat->type != 128) continue;
                g_flat_colour = mm->colour[fi] & (os_highcolor() ? 65535 : 255);
            }
            const int mirror = (mat->type == 160 && blk->has_vnormal);
            if (!sprite) {
                const float (*M)[3] = q_m[bi];
                if (g_cull) {
                    /* turned away: dropped before anything of it is worked out (half of a car's faces) */
                    const vec3 *nr = &mm->normal[fi];
                    const int v0 = mm->idx[fi][0];
                    if (v0 >= 0 && v0 < MESH_MAX_VERT && (nr->x != 0.0f || nr->y != 0.0f || nr->z != 0.0f)) {
                        const vec3 *l0 = &mm->vert[v0];
                        int facing;
                        if(part->fixed_transform){
                            int vertex[3]={(int)(l0->x-blk->ox),(int)(l0->y-blk->oy),(int)(l0->z-blk->oz)};
                            int normal[3]={(int)(nr->x*16384),(int)(nr->y*16384),(int)(nr->z*16384)};
                            facing=face_front(vertex,face_eye,normal);
                        }else{
                            facing=(l0->x-q_eye[bi][0])*nr->x+(l0->y-q_eye[bi][1])*nr->y+
                                   (l0->z-q_eye[bi][2])*nr->z>=0;
                        }
                        if (!facing) {
                            g_flat_colour = -1;
                            continue;
                        }
                    }
                }
                vtx in[4];
                float prj[4][3];
                int ok = 1;
                unsigned all = 0x3f, any = 0;
                const float su = (float)mat->su * (1.0f / 256.0f), sv = (float)mat->sv * (1.0f / 256.0f);
                const int refl_profile = reflection_profile();
                for (int k = 0; k < nc; k++) {
                    const int vi = mm->idx[fi][k];
                    if (vi < 0 || vi >= MESH_MAX_VERT) { ok = 0; break; }
                    if (q_seen_at[vi] != q_stamp) {
                        const vec3 *l = &mm->vert[vi];
                        const float x = M[3][0] + l->x * M[0][0] + l->y * M[1][0] + l->z * M[2][0];
                        const float y = M[3][1] + l->x * M[0][1] + l->y * M[1][1] + l->z * M[2][1];
                        const float z = M[3][2] + l->x * M[0][2] + l->y * M[1][2] + l->z * M[2][2];
                        q_seen[vi].x = x; q_seen[vi].y = y; q_seen[vi].z = z;
                        q_out[vi] = rally_project_cached(x, y, z, q_prj[vi]);
                        q_seen_at[vi] = q_stamp;
                    }
                    const vtx *v = &q_seen[vi];
                    in[k].x = v->x; in[k].y = v->y; in[k].z = v->z;
                    in[k].u = (float)mm->uv[vi][0] * su;
                    in[k].v = (float)mm->uv[vi][1] * sv;
                    prj[k][0] = q_prj[vi][0]; prj[k][1] = q_prj[vi][1]; prj[k][2] = q_prj[vi][2];
                    all &= q_out[vi]; any |= q_out[vi];
                    if (mirror) {
                        /* A reflecting face (routine 160, see the long way below):
                           the same sum in view space, where the eye is at the
                           origin -- the corner's normal is turned as its block
                           is, and the reflected line read along the camera's
                           selected reflection axes. Once a corner. */
                        if (q_ref_at[vi] != q_stamp) {
                            const vec3 *nv = &mm->vnormal[vi];
                            if(part->fixed_transform){
                                const float normal[3]={nv->x,nv->y,nv->z};
                                rally_reflected_vertex(v->x,v->y,v->z,normal,M,q_ref[vi]);
                            }else{
                                const float nx = nv->x * M[0][0] + nv->y * M[1][0] + nv->z * M[2][0];
                                const float ny = nv->x * M[0][1] + nv->y * M[1][1] + nv->z * M[2][1];
                                const float nz = nv->x * M[0][2] + nv->y * M[1][2] + nv->z * M[2][2];
                                os_reflection_direction(v->x,v->y,v->z,nx,ny,nz,g_vcr,g_vsr,refl_profile,q_ref[vi]);
                            }
                            q_ref_at[vi] = q_stamp;
                        }
                        in[k].u = os_reflection_texel(q_ref[vi][0],env_u,mat->su,refl_profile);
                        in[k].v = os_reflection_texel(q_ref[vi][1],env_v,mat->sv,refl_profile);
                    }
                }
                if(ok && mm->face_radius){
                    float origin=M[3][2]+blk->ox*M[0][2]+blk->oy*M[1][2]+blk->oz*M[2][2];
                    if(lrintf(origin)<=blk->visibility_radius+8LL &&
                       rally_reject_near_face(in,nc,mm->face_radius[fi]))continue;
                }
                if (!ok || (all & 3) || (!(any & 1) && (all & 0x3c))) { g_flat_colour = -1; continue; }
                emit_face(in, prj, nc, any, mat, id);
                g_flat_colour = -1;
                continue;
            }

            /* a puff in 3Dfx, flat to the screen: the model's x along the picture's right, its y along the picture's up */
            vtx in[4];
            int ok = 1;
            for (int k = 0; k < nc; k++) {
                const int vi = mm->idx[fi][k];
                if (vi < 0) { ok = 0; break; }
                const vec3 *lv = &mm->vert[vi];
                const float rx = g_vs, ry = -g_vc, ux = -g_vsp * g_vc, uy = -g_vsp * g_vs, uz = g_vcp;
                const float sx = g_vcr * rx + g_vsr * ux, sy = g_vcr * ry + g_vsr * uy, sz = g_vsr * uz;
                const float tx = -g_vsr * rx + g_vcr * ux, ty = -g_vsr * ry + g_vcr * uy, tz = g_vcr * uz;
                const float p[3] = { so->x + lv->x * sx + lv->y * tx, so->y + lv->x * sy + lv->y * ty, so->z + lv->x * sz + lv->y * tz };
                to_view(p, &in[k]);
                in[k].u = (float)mm->uv[vi][0] * (float)mat->su / 256.0f;
                in[k].v = (float)mm->uv[vi][1] * (float)mat->sv / 256.0f;
            }
            if (!ok) continue;
            rally_draw_polygon(in, nc, mat, id);
            g_flat_colour = -1;
        }
    }
}

/* debugging overlay: the walls the car is held between (G key, OS_SHOWEDGES) */
int g_show_edges;
int g_guide_n;
float (*g_guide)[3];           /* points along the game's wall segments */

void draw_guides(void)
{
    for (int i = 0; i < g_guide_n; i++) {
        vtx v;
        to_view(g_guide[i], &v);
        if (v.z < g_near_z) continue;
        int x = (int)(FB_W * 0.5f + v.x * g_focal_x / (v.z + g_lens_back));
        int y = (int)(g_cy - v.y * g_focal_y / (v.z + g_lens_back));
        if (x < 1 || y < 1 || x >= FB_W - 1 || y >= FB_H - 1) continue;
        const uint8_t col = pal_near(0xffff00);
        fb[y * FB_W + x] = col;
        fb[y * FB_W + x + 1] = col;
        fb[(y + 1) * FB_W + x] = col;
        fb[(y + 1) * FB_W + x + 1] = col;
    }
}

void car_reflection_slide(reflection_slide *slide, const scene_object *object,
                                 car_pose *pose, const camera *cam, float rate)
{
    const float at[3] = { object->x, object->y, object->z };
    if (slide->have) {
        const float dx = at[0] - slide->last[0], dy = at[1] - slide->last[1], dz = at[2] - slide->last[2];
        const float cy = cosf(cam->yaw), sy = sinf(cam->yaw);
        const float cp = cosf(cam->pitch), sp = sinf(cam->pitch);
        const float horizontal = cy*dx + sy*dy;
        const float right = sy*dx - cy*dy, up = cp*dz - sp*horizontal;
        slide->sum[0] -= (right*cosf(cam->roll) + up*sinf(cam->roll)) * rate;
        slide->sum[1] -= (horizontal*cp + dz*sp) * rate;
    }
    memcpy(slide->last, at, sizeof at);
    slide->have = 1;
    pose->env_u = (float)((int)lrintf(slide->sum[0]) & 255);
    pose->env_scroll = (float)((int)lrintf(slide->sum[1]) & 255);
}

/* THE MOVING OBJECTS' STATE (engine/state.h): the cars, props and moving scenery of a race, as
   the last step left them, and which of them the camera is inside of. */
void draw_state_list(os_state *io)
{
    os_state_var(io, g_ncar);
    for (int i = 0; i < MAX_CARS; i++) scene_object_state_list(io, &g_car[i]);
    os_state_row(io, &g_hide, g_car, sizeof g_car[0], MAX_CARS);
    os_state_var(io, g_layer); os_state_var(io, g_show_edges); os_state_var(io, g_guide_n);
    os_state_var(io, soft_next);        /* (not what the faces are: where the next picture's first one goes) */
    glide_state_list(io);               /* (after the materials: reading those closes the card) */
}
