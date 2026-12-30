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

void draw_poly_view(const vtx *in, int n, const material *m, int id)
{
    if (g_rally_race_projection) { rally_draw_polygon(in, n, m, id); return; }
    vtx out[10];
    int no = 0;
    fade_for(in, n);
    for (int k = 0; k < n; k++) {
        const vtx *p = &in[k], *q = &in[k + 1 < n ? k + 1 : 0];
        int pin = p->z >= g_near_z, qin = q->z >= g_near_z;
        if (pin) out[no++] = *p;
        if (pin != qin) {
            float t = (g_near_z - p->z) / (q->z - p->z);
            vtx *o = &out[no++];
            o->x = p->x + (q->x - p->x) * t;
            o->y = p->y + (q->y - p->y) * t;
            o->z = g_near_z;
            o->u = p->u + (q->u - p->u) * t;
            o->v = p->v + (q->v - p->v) * t;
        }
    }
    /* the far plane (0x839af...), when the detail level has one */
    if (g_far_z > 0.0f && no >= 3) {
        vtx cut[12];
        int nc = 0;
        for (int k = 0; k < no; k++) {
            const vtx *p = &out[k], *q = &out[k + 1 < no ? k + 1 : 0];
            int pin = p->z < g_far_z, qin = q->z < g_far_z;
            if (pin) cut[nc++] = *p;
            if (pin != qin) {
                float t = (g_far_z - p->z) / (q->z - p->z);
                vtx *o = &cut[nc++];
                o->x = p->x + (q->x - p->x) * t;
                o->y = p->y + (q->y - p->y) * t;
                o->z = g_far_z;
                o->u = p->u + (q->u - p->u) * t;
                o->v = p->v + (q->v - p->v) * t;
            }
        }
        for (int k = 1; k + 1 < nc; k++)
            raster_tri(&cut[0], &cut[k], &cut[k + 1], m, id);
        return;
    }
    for (int k = 1; k + 1 < no; k++)
        raster_tri(&out[0], &out[k], &out[k + 1], m, id);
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
    if (any & 3) { draw_poly_view(in, nc, m, id); return; }
    vtx clipped[CLIP_CAPACITY];
    float screen[CLIP_CAPACITY][3];
    fade_for(in,nc);
    if (g_rally_race_projection) {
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
        if (glide ? !g_mirror_pass && id >= 0 && g_obj_painter[id].vehicle : 1)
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
    j.flat = g_flat_colour; j.sprite = g_obj_over; j.zbias = g_obj_zbias; j.fade = g_fade_row; j.ground_vy = g_obj_ground_vy; j.eye_h = g_obj_eye_h;
    j.tex_phase = g_tex_phase; j.env_phase = g_env_phase;
    /* The cars' shadow is one large face lying by the camera: the software programs step its texture
     * evenly along the screen (the column writers above), which holds the dark middle longer than
     * a true perspective does. */
    const int soft_shadow = (m->type == 288 || m->type == 208 || (m->type == 224 && g_have_smg)) && id >= 0 &&
                            g_obj_painter[id].shadow && os_game() != 1;
    if ((((m->type == 160 || ((m->type == 16 || m->type == 64) && g_rally_race_projection) ||
         (m->type == 256 && m->highcolor && id >= 0 && g_obj_painter[id].vehicle)) &&
        (os_game() == OS_GAME_RALLY || g_rally_paint_world)) || soft_shadow ||
        /* (lamps, beams and smoke go through the same column writers) */
        ((material_blends(m->type) || (m->type == 128 && os_game() == OS_GAME_SCREAMER)) && g_rally_paint_world)) && !os_renderer() &&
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
        /* The writer's edges are rounded to rows; the depth test needs the plane. */
        double widest = 0;
        face->inv_z = prj[0][2]; face->inv_z_x = face->inv_z_y = 0;
        for (int k = 2; k < nc; ++k) {
            double ax = (double)prj[k-1][0]-prj[0][0], ay = (double)prj[k-1][1]-prj[0][1], az = (double)prj[k-1][2]-prj[0][2];
            double bx = (double)prj[k][0]-prj[0][0], by = (double)prj[k][1]-prj[0][1], bz = (double)prj[k][2]-prj[0][2];
            double area = ax*by - ay*bx;
            if (fabs(area) <= widest) continue;
            widest = fabs(area);
            face->inv_z_x = (az*by - ay*bz)/area;
            face->inv_z_y = (ax*bz - az*bx)/area;
            face->inv_z = prj[0][2] - prj[0][0]*face->inv_z_x - prj[0][1]*face->inv_z_y;
        }
        j.soft_face = face;
        raster_list(&j);
        return;
    }
    if (g_rally_race_projection && g_rally_race_projection != RALLY_PROJECT_GLIDE) {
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

/* what is worked out once for a scene's pieces: which passes each has faces for, and the sines
   of its turn.  A scene loaded where another was (a room of Screamer 2's menu after another, in
   the same record) says so: draw_scene_forget */
static unsigned char g_piece_has[4096 + MAX_OBJS + 8];
static const scene *g_piece_scene;
static float *piece_cos, *piece_sin;
void draw_scene_forget(void)
{
    memset(g_piece_has, 0, sizeof g_piece_has);
    g_piece_scene = NULL;
}

void draw_object(const scene_object *so, int id, int pass,
                        const camera *cam)
{
    scene_object placed;
    const int piece = g_scene && id >= 0 && id < g_scene->count && so == &g_scene->obj[id];
    if ((os_renderer() || g_rally_paint_world || os_game() == 2) && so->shadow_owner) {
        if (!place_scene_shadow(&placed, so, cam)) return;
        /* (under the road by the original's sums, which paint it after the road: the depth test
           gets room for that, and the car's own pixels are left out in rally_raster_columns) */
        if (!os_renderer() && !g_rally_paint_world) placed.zbias = 1.04f;
        so = &placed;
    }
    const mesh *mm = so->m;
    const int authored_vehicle = mm && os_game() != OS_GAME_SCREAMER && mm->detail && mm->face_rows && !so->sprite && !piece;
    /* (a room of Rally's menu in 3Dfx: the race's whole numbers, for the same joints as STRT3FX) */
    const int room_piece = piece && os_renderer() && g_rally_menu_depth;
    const int ordered_faces = mm && mm->face_rows && !so->sprite && (authored_vehicle || g_rally_paint_world || room_piece ||
                              /* (S2_3DFX 0x838e5 takes the row by the eye's side as Rally's 0x81eb5 does) */
                              (piece && os_renderer() && os_game() == 2) || g_s2m_objects);
    if (authored_vehicle && pass == 1) return;
    g_tex_phase = (so->phase < 0) ? (g_anim_clock & 0x3fff) : so->phase >> 2;
    g_obj_zbias = (so->zbias > 0.0f) ? so->zbias : 1.0f;
    g_obj_sprite = so->sprite;
    g_obj_over = so->over;
    g_env_phase = so->pose ? so->pose->env : 0;
    float dx = so->x - cam->x, dy = so->y - cam->y, dz = so->z - cam->z;
    float lim = g_drawdist + so->radius;
    if (!g_rally_paint_world && dx*dx + dy*dy + dz*dz > lim * lim) return;
    /* nothing of this object in this pass (the see-through faces are few):
       found out once for each object, the first time it is near enough */
    unsigned char *const has = g_piece_has;              /* bit 0 known, 1 solid faces, 2 see-through ones */
    const int sorted = !g_rally_paint_world && piece && id >= 0 && id < (int)sizeof g_piece_has && mm;     /* (only the track's pieces: a car's number can go to another car) */
    if (sorted) {
        if (!has[id]) {
            unsigned char h = 1;
            for (int far = 0; far < (mm->detail ? 3 : 1); far++) {        /* (and its versions for a distance) */
                const mesh *version = far ? mm->detail + far - 1 : mm;
                for (int fi = 0; fi < version->nface; fi++) {
                    int mi = version->material[fi] / 16;
                    if (version->ncorner[fi] < 3 || mi < 0 || mi >= g_nmat) continue;
                    if (!g_mat[mi].page && g_mat[mi].type != 128) continue;
                    h |= material_blends(g_mat[mi].type) ? 4 : 2;
                }
            }
            has[id] = h;
        }
        if (!(has[id] & (pass == 1 ? 4 : 2))) {
            if (pass == 1) return;
            /* (pass 0 still notes the object's distance, below) */
        }
    }
    if (id >= 0 && id < (int)(sizeof g_obj_d2 / sizeof g_obj_d2[0])) {
        g_obj_d2[id] = dx*dx + dy*dy + dz*dz;
        g_obj_carpet[id] = (unsigned char)(mm && mm->carpet);
        g_obj_ground[id] = (unsigned char)g_ground_now;
        g_obj_painter[id].distance2 = g_obj_d2[id];
        g_obj_painter[id].vehicle = authored_vehicle;
        g_obj_painter[id].ordered = ordered_faces;
        g_obj_painter[id].group = id;
        g_obj_painter[id].shadow = so->shadow_owner != NULL;
        g_obj_painter[id].layered = so->pose != NULL || so->mat != NULL;
        if (so->shadow_owner) {
            /* Keep the decal adjacent to its owner. Sorting the displaced
             * origin alone can insert a road piece between shadow and car. */
            const scene_object *owner = so->shadow_owner;
            const float ox = owner->x - cam->x, oy = owner->y - cam->y, oz = owner->z - cam->z;
            g_obj_painter[id].distance2 = ox*ox + oy*oy + oz*oz;
            g_obj_painter[id].group = g_scene ? g_scene->count + (int)(owner - g_car) : id;
        }
        if (os_game() == 2 && (os_renderer() || !piece)) {
            /* Screamer 2 sorts its objects as Rally's program does (S2_3DFX 0x83c2b,
             * draw_order.h): by the distance less the model's own bias, what moves 300
             * nearer.  The software picture has a depth test instead and asks this order only
             * where smoke meets a car (raster_job). */
            const scene_object *at = so->shadow_owner ? so->shadow_owner : so;
            g_obj_painter[id].weight = scene_weight(scene_distance((int)at->x - (int)cam->x,
                (int)at->y - (int)cam->y, (int)at->z - (int)cam->z), at->m ? at->m->rally_scene_bias : 0, !piece);
        }
        if (os_renderer() && os_game() == 2) {
            /* equal ones as they were put in the list -- cell by cell, layer 1 before layer 0. */
            g_obj_painter[id].distance2 = -(float)g_obj_painter[id].weight;
            if (piece) g_obj_painter[id].group = so->cell * (2*SCENE_MAX_OBJ) + (1 - so->layer) * SCENE_MAX_OBJ + id;
            else g_obj_painter[id].group += INT32_MAX - SCENE_MAX_OBJ - 2*MAX_CARS;
        }
        if (os_renderer() && !piece && pass == 0 && getenv("OS_3DFXTRACE"))
            fprintf(stderr, "3dfx object %d: d2 %.1f, position %.1f %.1f %.1f, car %d, shadow %d\n",
                id, (double)g_obj_d2[id], (double)so->x, (double)so->y, (double)so->z,
                so->pose != NULL, so->shadow_owner != NULL);
    }
    /* wholly behind the camera? */
    float centre[3] = { so->x, so->y, so->z };
    vtx vc;
    to_view(centre, &vc);
    if (!g_rally_paint_world && vc.z < -so->radius) return;
    if (!g_rally_paint_world && g_far_z > 0.0f && vc.z - so->radius > g_far_z) return;      /* all of it beyond the far plane */
    g_obj_ground_vy = vc.y;
    if (so->over) {         /* (the smaller of the camera's height over its own road and over this one's foot) */
        g_obj_eye_h = cam->z - so->z < g_eye_h ? cam->z - so->z : g_eye_h;
        if (g_obj_eye_h < 60.0f) g_obj_eye_h = 60.0f;
    }
    /* ...or all of it off to the side of the picture: the picture's furthest
       corner is 1.61 times as far out as it is deep, whichever way it leans */
    {
        const float out = sqrtf(vc.x * vc.x + vc.y * vc.y) - so->radius, deep = vc.z + so->radius;
        if (!g_rally_paint_world && out > (deep + (g_rally_race_projection ? 128.f : g_lens_back)) * 1.7f) return;
    }
    if (sorted && pass == 0 && !(has[id] & 2)) return;

    /* the pieces of the track do not turn: their sines are worked out once */
    if (!g_rally_paint_world && g_piece_scene != g_scene && g_scene) {
        g_piece_scene = g_scene;
        free(piece_cos); free(piece_sin);
        piece_cos = malloc(sizeof(float) * (size_t)(g_scene->count + 1));
        piece_sin = malloc(sizeof(float) * (size_t)(g_scene->count + 1));
        for (int o = 0; o < g_scene->count; o++) { piece_cos[o] = cosf(g_scene->obj[o].yaw); piece_sin[o] = sinf(g_scene->obj[o].yaw); }
    }
    float c = piece && !g_rally_paint_world ? piece_cos[id] : cosf(so->yaw);
    float sn = piece && !g_rally_paint_world ? piece_sin[id] : sinf(so->yaw);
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
    const int fixed_plain=g_rally_paint_world && os_game()!=OS_GAME_SCREAMER && !os_renderer() && !piece && !so->pose && !so->mat && !mm->nframes;
    const int sprite = so->sprite && !fixed_plain;       /* (a puff of smoke in whole numbers is a model turned to the camera) */
    int plain_piece = !fixed_plain && !ordered_faces && !so->pose && !so->sprite && ((so->pitch == 0.0f && so->roll == 0.0f) || so->mat) && mm->nvert <= MESH_MAX_VERT;
    for (int i = 0; plain_piece && i < mm->nblock && !so->mat; i++) if (mm->block[i].has_vnormal) plain_piece = 0;
    if (plain_piece) {
        static vtx seen[MESH_MAX_VERT];
        static unsigned seen_at[MESH_MAX_VERT], stamp;
        static unsigned char seen_out[MESH_MAX_VERT];    /* which sides of the picture the corner is outside of */
        static float seen_prj[MESH_MAX_VERT][3];         /* where on the screen it is, and 1 / its depth */
        const float half_w = FB_W * 0.5f;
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
        const float side = FB_W * 0.5f / g_focal_x, top = g_cy / g_focal_y, bottom = ((float)g_vh - g_cy) / g_focal_y;
        const float far_z = g_far_z;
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
            if (!g_rally_paint_world && material_blends(mat->type) != (pass == 1)) continue;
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
                    if (g_rally_race_projection) {
                        seen_out[vi] = rally_project_cached(x, y, z, seen_prj[vi]);
                    } else {
                        const float deep = z + g_lens_back;
                        seen_out[vi] = (unsigned char)((z < g_near_z) | (far_z > 0.0f && z >= far_z) << 1 |
                                                       (x > deep * side) << 2 | (x < -deep * side) << 3 |
                                                       (y > deep * top) << 4 | (y < -deep * bottom) << 5);
                        if (z >= g_near_z) {
                            const float iz = 1.0f / (z + g_lens_back);
                            seen_prj[vi][0] = half_w + x * g_focal_x * iz;
                            seen_prj[vi][1] = g_cy - y * g_focal_y * iz;
                            seen_prj[vi][2] = iz;
                        }
                    }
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
            if(ok && g_rally_race_projection && mm->face_radius){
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

    /*
     * WHEELS THE BODYWORK COVERS.  On AUTO06 (the Bullet) the body comes down
     * over the rear wheels, and its two rear tyre blocks carry flag 0x200 --
     * the bit every body block has and no other tyre does (0x201 against 0x1).
     * Those wheels, tyre and hub, get no depth nudge: they are behind the body
     * and must stay there (Danik saw them through it).
     */
    unsigned covered = 0;
    if (so->pose)
        for (int i = 0; i < mm->nblock; i++) {
            if (mm->block[i].ox == 0.0f || !(mm->block[i].flags & 0x200)) continue;
            for (int j = 0; j < mm->nblock; j++)
                if (mm->block[j].ox * mm->block[i].ox > 0.0f &&
                    fabsf(mm->block[j].oz - mm->block[i].oz) < 8.0f) covered |= 1u << j;
        }
    static vtx q_seen[MESH_MAX_VERT];                 /* the quick way's corners in view space, and each block's turn and shift */
    static unsigned q_seen_at[MESH_MAX_VERT], q_stamp;
    static unsigned char q_out[MESH_MAX_VERT];
    static float q_prj[MESH_MAX_VERT][3];
    static float q_ref[MESH_MAX_VERT][2];             /* a reflecting corner's place in the reflected picture */
    static unsigned q_ref_at[MESH_MAX_VERT];
    static float q_m[32][4][3], q_eye[32][3];
    const float q_side = FB_W * 0.5f / g_focal_x, q_top = g_cy / g_focal_y, q_bottom = ((float)g_vh - g_cy) / g_focal_y;
    q_stamp++;
    /* a car's sines, once for all its faces */
    float pose_bpc = 1.0f, pose_bps = 0.0f, pose_brc = 1.0f, pose_brs = 0.0f;
    float pose_wcs = 1.0f, pose_wsn = 0.0f, pose_scs = 1.0f, pose_ssn = 0.0f;
    if (so->pose) {
        pose_bpc = cosf(so->pose->body_pitch); pose_bps = sinf(so->pose->body_pitch);
        pose_brc = cosf(so->pose->body_roll);  pose_brs = sinf(so->pose->body_roll);
        pose_wcs = cosf(so->pose->spin);       pose_wsn = sinf(so->pose->spin);
        pose_scs = cosf(so->pose->steer);      pose_ssn = sinf(so->pose->steer);
    }
    int fixed_actor=authored_vehicle && (os_game()==OS_GAME_RALLY || g_rally_paint_world) &&
                    ((so->pose && !so->mat) || so->rally_menu_angles);
    draw_rotation actor_axes,view_axes;
    int32_t relative[3];
    int fixed_scenery=(g_rally_paint_world || room_piece) && piece && ordered_faces && !mm->nframes;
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
        int index, first, stop, weight, wheel, body, fixed_transform;
        float wcs, wsn, scs, ssn, wup, bpc, bps, brc, brs;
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
        const int role = (so->pose && so->pose->per_wheel && bi < 16) ? so->pose->role[bi] : -1;
        const int wheel = role >= 0 ? (role & 0x30) != 0 : (so->pose && blk->ox != 0.0f);
        const int body = (so->pose && !wheel && (role < 0 || role == 1) &&
                          (so->pose->body_pitch != 0.0f || so->pose->body_roll != 0.0f ||
                           so->pose->body_drop != 0.0f));
        const float bpc = body ? pose_bpc : 1.0f, bps = body ? pose_bps : 0.0f;
        const float brc = body ? pose_brc : 1.0f, brs = body ? pose_brs : 0.0f;
        float wcs = 1.0f, wsn = 0.0f, scs = 1.0f, ssn = 0.0f, wup = 0.0f;
        if (wheel && so->pose->per_wheel) {
            /* SCREAMER 2 (0x16878): every wheel has its own turning and its own spring */
            const int w = role & 3;
            if (role & 0x10) { wcs = cosf(so->pose->wheel_spin[w]); wsn = sinf(so->pose->wheel_spin[w]); }
            if (w == 0 || w == 2) { scs = pose_scs; ssn = pose_ssn; }      /* (0x16878: wheels 0 and 2 steer) */
            wup = -so->pose->wheel_in[w];
        }
        else if (wheel) {
            /* Only the HUB DISC turns (block flags 0x800).  The tyre block is
               not a whole tyre: it is the lower half of the tread and the
               inner wall, the part that shows under the bodywork -- turn it
               and it swings up inside the body and the wheel is left a flat
               disc with nothing behind it (Danik saw exactly that). */
            if (blk->flags & 0x800) { wcs = pose_wcs; wsn = pose_wsn; }
            if (blk->oz < 0.0f) { scs = pose_scs; ssn = pose_ssn; }
        }

        int fixed_block=fixed_scenery || fixed_plain || (fixed_actor && (role>=0 || so->rally_menu_angles));
        int dos_matrix[12], local_eye[3];
        if(fixed_block){
            rally_block_view_axes(q_m[bi],dos_matrix,local_eye,so,blk,bi,role,&actor_axes,&view_axes,relative);
        }else if (!sprite) {
            static const float unit[4][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            /* A unit vector translated to a distant world position loses
             * low bits before subtraction. Rotate the three basis vectors
             * directly for the two sequels; only the origin is a point. */
            const int directions = os_game() == OS_GAME_SCREAMER2 || os_game() == OS_GAME_RALLY;
            float img[4][3];
            for (int a = 0; a < 4; a++) {
                const int vector = directions && a != 0;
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
                    q_m[bi][a][j] = directions ? img[a+1][j] : img[a+1][j] - img[0][j];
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
        if (primary->detail && (so->pose || authored_vehicle) && !sprite && os_game() != OS_GAME_SCREAMER) {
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
            weight = (int16_t)weight;
            if (bank) mm = primary->detail + bank - 1;
            blk = &mm->block[bi];
            if (!blk->fcount) continue;
            begin = blk->fbase;
            stop = begin + blk->fcount;
        }
        struct prepared_block *out = &blocks[block_count];
        *out = (struct prepared_block){mm, bi, begin, stop, weight, wheel, body, fixed_block,
                                       wcs, wsn, scs, ssn, wup, bpc, bps, brc, brs};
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
        const int bi=part->index, wheel=part->wheel, body=part->body;
        const float wcs=part->wcs, wsn=part->wsn, scs=part->scs, ssn=part->ssn, wup=part->wup;
        const float bpc=part->bpc, bps=part->bps, brc=part->brc, brs=part->brs;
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
            if (!g_rally_paint_world && !authored_vehicle && material_blends(mat->type) != (pass == 1)) continue;

            /*
             * The game has no depth buffer: it draws an object block by block in
             * a fixed order, so a wheel is simply painted over the bodywork it
             * sits in.  Here the body's wheel arch can lie a few units nearer
             * than the wheel and cut pieces out of it (Danik: "the car body draws
             * over them"), so the wheel blocks are counted a little nearer -- the
             * hub disc more than the tyre it sits on.  The far side's wheels are
             * hundreds of units further off and stay hidden.
             */
            g_obj_zbias = (so->zbias > 0.0f) ? so->zbias : 1.0f;
            if (!authored_vehicle && wheel && g_wheel_bias && !(covered & (1u << bi)))
                g_obj_zbias = (blk->flags & 0x800) ? 1.045f : 1.03f;
            /* ...and the other way round for the black panels inside the wheel
               arches (a car's flat-coloured block that is not a wheel): the game
               paints them first and the bodywork over them; they lie within a few
               units of the body's side and must lose to it */
            if (!authored_vehicle && so->pose && !wheel && mat->type == 128 && g_wheel_bias) g_obj_zbias = 0.96f;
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
                        if (g_rally_race_projection) {
                            q_out[vi] = rally_project_cached(x, y, z, q_prj[vi]);
                        } else {
                            const float deep = z + g_lens_back;
                            q_out[vi] = (unsigned char)((z < g_near_z) | (g_far_z > 0.0f && z >= g_far_z) << 1 |
                                                        (x > deep * q_side) << 2 | (x < -deep * q_side) << 3 |
                                                        (y > deep * q_top) << 4 | (y < -deep * q_bottom) << 5);
                            if (z >= g_near_z) {
                                const float iz = 1.0f / (z + g_lens_back);
                                q_prj[vi][0] = FB_W * 0.5f + x * g_focal_x * iz;
                                q_prj[vi][1] = g_cy - y * g_focal_y * iz;
                                q_prj[vi][2] = iz;
                            }
                        }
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
                if(ok && g_rally_race_projection && mm->face_radius){
                    float origin=M[3][2]+blk->ox*M[0][2]+blk->oy*M[1][2]+blk->oz*M[2][2];
                    if(lrintf(origin)<=blk->visibility_radius+8LL &&
                       rally_reject_near_face(in,nc,mm->face_radius[fi]))continue;
                }
                if (!ok || (all & 3) || (!(any & 1) && (all & 0x3c))) { g_flat_colour = -1; continue; }
                emit_face(in, prj, nc, any, mat, id);
                g_flat_colour = -1;
                continue;
            }

            float p[4][3], uv[4][2];
            int ok = 1;
            for (int k = 0; k < nc; k++) {
                int vi = mm->idx[fi][k];
                if (vi < 0) { ok = 0; break; }
                vec3 lv = mm->vert[vi];
                if (wheel) {
                    float x = lv.x - blk->ox, y = lv.y - blk->oy, z = lv.z - blk->oz;
                    float y2 = y * wcs - z * wsn, z2 = z * wcs + y * wsn;
                    lv.x = blk->ox + x * scs + z2 * ssn;
                    lv.y = blk->oy + y2 + wup;
                    lv.z = blk->oz + z2 * scs - x * ssn;
                }
                if (body) {
                    float y = lv.y * bpc - lv.z * bps, z = lv.z * bpc + lv.y * bps;
                    float x = lv.x * brc - y * brs;
                    lv.y = y * brc + lv.x * brs - so->pose->body_drop;
                    lv.x = x; lv.z = z;
                }
                if (sprite) {
                    /* flat to the screen: the model's x along the picture's
                       right, its y along the picture's up */
                    const float rx = g_vs, ry = -g_vc, ux = -g_vsp * g_vc, uy = -g_vsp * g_vs, uz = g_vcp;
                    const float sx = g_vcr * rx + g_vsr * ux, sy = g_vcr * ry + g_vsr * uy, sz = g_vsr * uz;
                    const float tx = -g_vsr * rx + g_vcr * ux, ty = -g_vsr * ry + g_vcr * uy, tz = g_vcr * uz;
                    p[k][0] = so->x + lv.x * sx + lv.y * tx;
                    p[k][1] = so->y + lv.x * sy + lv.y * ty;
                    p[k][2] = so->z + lv.x * sz + lv.y * tz;
                } else
                place(so, c, sn, &lv, p[k]);
                uv[k][0] = (float)mm->uv[vi][0] * (float)mat->su / 256.0f;
                uv[k][1] = (float)mm->uv[vi][1] * (float)mat->sv / 256.0f;
                if (mat->type == 160 && blk->has_vnormal) {
                    /*
                     * ROUTINE 160 IS A REFLECTION (0xc2230 makes its coordinates,
                     * 0xdb310 uses them in place of the file's).  For each corner:
                     * e = the direction from the eye to it, n = its own normal,
                     * r = 2 (e . n) n - e, and the texture is read at
                     *     127 + round(127 * reflected component) - accumulated slide
                     * so the picture slides over the bodywork as the car turns
                     * and as it moves (0.002 texels a unit, 0.03 in a tunnel).
                     */
                    vec3 nv = mm->vnormal[vi];
                    if (body) {
                        float y = nv.y * bpc - nv.z * bps, z = nv.z * bpc + nv.y * bps;
                        float x = nv.x * brc - y * brs;
                        nv.y = y * brc + nv.x * brs; nv.x = x; nv.z = z;
                    }
                    vec3 nt = tilt(so, &nv);
                    float nx = nt.x * c - nt.z * sn, ny = nt.x * sn + nt.z * c, nz = nt.y;
                    vtx point, normal;
                    to_view(p[k], &point);
                    view_direction(nx, ny, nz, &normal);
                    const int refl_profile = reflection_profile();
                    float direction[2];
                    os_reflection_direction(point.x,point.y,point.z,normal.x,normal.y,normal.z,
                                            g_vcr,g_vsr,refl_profile,direction);
                    uv[k][0] = os_reflection_texel(direction[0],so->pose?so->pose->env_u:0,mat->su,refl_profile);
                    uv[k][1] = os_reflection_texel(direction[1],so->pose?so->pose->env_scroll:0,mat->sv,refl_profile);
                }
            }
            if (!ok) continue;

            /*
             * Back-face culling with the face's STORED normal, the way the
             * engine does it (FUN_00083468): a face is drawn when
             * (corner - eye) . normal >= 0, i.e. the stored normal points
             * AWAY from the side you can see -- a road tile's reads
             * straight down.
             */
            if (g_cull && !sprite) {
                vec3 raw = mm->normal[fi];
                if (wheel) {
                    float y2 = raw.y * wcs - raw.z * wsn, z2 = raw.z * wcs + raw.y * wsn;
                    float x2 = raw.x * scs + z2 * ssn;
                    raw.z = z2 * scs - raw.x * ssn; raw.x = x2; raw.y = y2;
                }
                const vec3 tl = tilt(so, &raw), *nl = &tl;
                if (raw.x != 0.0f || raw.y != 0.0f || raw.z != 0.0f) {
                    float nx = nl->x * c - nl->z * sn;
                    float ny = nl->x * sn + nl->z * c;
                    float nz = nl->y;
                    float d = (p[0][0] - cam->x) * nx + (p[0][1] - cam->y) * ny
                            + (p[0][2] - cam->z) * nz;
                    if (d < 0.0f) continue;
                }
            }
            draw_poly(p, uv, nc, mat, id);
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
