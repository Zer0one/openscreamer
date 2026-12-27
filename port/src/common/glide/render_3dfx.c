#include "common/glide/render_3dfx.h"
#include "common/glide/glide_gpu.h"
#include "common/glide/glide_material.h"
#include "engine/render_format.h"
#include "screamerrally/sr_draw_glide.h"
#include "screamer2/s2_draw_glide.h"
#include "common/maths.h"
#include <stdlib.h>
#include <string.h>

#define CACHE 128
struct os_3dfx {
    os_glide_gpu *gpu;
    unsigned width, height, clock;
    struct { const uint8_t *pixels; const uint16_t *palette; unsigned type, width, height, age,extent_u,extent_v; uint16_t bank_key; float texture_quality; int brighten;uint32_t key; uint64_t revision; } cache[CACHE];
    uint32_t decoded[256 * 256];
    const uint8_t *backdrop_pixels;
    int active,scene_depth,profile;
    int fog_distance, fog_coloured, table_coloured;
    float fog_near;
    float fog_table[64];
};
int os_3dfx_available(void) { return 1; }
os_3dfx *os_3dfx_open_backend(int backend, unsigned w, unsigned h, char *e, size_t n)
{
    os_3dfx *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->gpu = os_glide_gpu_open_backend(backend, w, h, e, n);
    if (!r->gpu) { free(r); return NULL; }
    r->width = w; r->height = h;
    return r;
}
os_3dfx *os_3dfx_open(unsigned w,unsigned h,char *e,size_t n)
{ return os_3dfx_open_backend(OS_BACKEND_DEFAULT,w,h,e,n); }
void os_3dfx_close(os_3dfx *r)
{ if (r) { os_glide_gpu_close(r->gpu); free(r); } }
/* STRT3FX 0x54e99 sets the weather colour before race camera setup.
 * The range setter keeps its table on a distance-cache hit. */
void os_3dfx_rally_fog_target(os_3dfx *r,uint32_t colour)
{
    if(r && r->profile==OS_3DFX_PROFILE_RALLY)r->fog_coloured=(colour&0xffffff)!=0;
}
int os_3dfx_scene_depth(os_3dfx *r,int enabled)
{if(!r || r->active)return -1;r->scene_depth=enabled!=0;return 0;}
int os_3dfx_profile(os_3dfx*r,int profile)
{
 if(!r || r->active || profile<OS_3DFX_PROFILE_GENERIC || profile>OS_3DFX_PROFILE_S2)return -1;
 if(r->profile!=profile){
     memset(r->cache,0,sizeof r->cache);
     r->backdrop_pixels=NULL;
     r->fog_distance=0;
     r->fog_coloured=0;
     r->profile=profile;
 }
 return 0;
}
static int fog_table(os_3dfx *r,int distance,float near,int coloured)
{
    uint8_t table[64];
    if(!glide_fog_table(table,distance,coloured))return 0;
    for (unsigned i=0; i<64; ++i) r->fog_table[i]=table[i];
    r->fog_distance=distance;
    r->fog_near=near;
    r->table_coloured=coloured;
    return 1;
}
void os_3dfx_fog_get(const os_3dfx *r,os_3dfx_fog *fog)
{
    *fog=(os_3dfx_fog){0};
    if(r)*fog=(os_3dfx_fog){r->profile,r->fog_distance,r->fog_coloured,r->table_coloured,r->fog_near};
}
int os_3dfx_fog_set(os_3dfx *r,const os_3dfx_fog *fog)
{
    if(!r || os_3dfx_profile(r,fog->profile))return -1;
    if(fog->distance && !fog_table(r,fog->distance,fog->near,fog->table_coloured))return -1;
    r->fog_distance=fog->distance;
    r->fog_near=fog->near;
    r->table_coloured=fog->table_coloured;
    r->fog_coloured=fog->coloured;
    return 0;
}
int os_3dfx_begin(os_3dfx *r, const uint32_t *b, size_t n)
{
    if (!r || r->active || !b || n != (size_t)r->width * r->height * 4) return -1;
    if (os_glide_gpu_clear_depth(r->gpu, 0xff000000, 0) || os_glide_gpu_write_buffer(r->gpu, 1, b, n)) return -1;
    r->active = 1;
    return 0;
}
int os_3dfx_rally_backdrop(os_3dfx *r,const os_3dfx_backdrop *view,const uint8_t *bck,uint16_t ground)
{
    if(!r || !r->active || r->profile==OS_3DFX_PROFILE_GENERIC || !view)return -1;
    if(bck && r->backdrop_pixels!=bck){
        /* STRT3FX 0x54458 keeps the first 565 word of each pair. */
        for(unsigned i=0;i<256*256;i++)
            r->decoded[i]=os_rgb565(os_read16(bck+4*i));
        if(os_glide_gpu_texture(r->gpu,CACHE-1,256,256,1,r->decoded,sizeof r->decoded))return -1;
        r->backdrop_pixels=bck;
    }
    os_glide_state s={0};
    s.p[GS_WIDTH]=s.p[GS_RIGHT]=r->width;
    s.p[GS_HEIGHT]=s.p[GS_BOTTOM]=r->height;
    s.p[GS_TEXTURE]=CACHE;
    s.p[GS_TEX_FUNC]=1;
    s.p[GS_COLOR_FUNC]=3;
    s.p[GS_COLOR_FACTOR]=8;
    s.p[GS_COLOR_LOCAL]=s.p[GS_COLOR_OTHER]=1;
    s.p[GS_MIN_FILTER]=s.p[GS_MAG_FILTER]=1;
    s.p[GS_SRC_RGB]=s.p[GS_SRC_ALPHA]=4;
    s.f[4]=s.f[5]=1.f/256;
    s.f[GS_SST1_WRITE]=1;
    s.f[GS_RASTER_X]=(float)view->origin_x;
    s.f[GS_RASTER_Y]=(float)view->origin_y;
    os_glide_vertex vertices[6]={0};
    static const unsigned corner[6]={0,1,2,0,2,3};
    for(unsigned i=0;i<6;i++){
        int right=corner[i]==1 || corner[i]==2;
        int lower=corner[i]>=2;
        os_glide_vertex *v=vertices+i;
        v->x=(right?view->right:view->left)-view->origin_x;
        v->y=(lower?view->horizon:view->top)-view->origin_y;
        v->sow=right?view->u_right:view->u_left;
        v->tow=lower?view->v_bottom:view->v_top;
        v->oow=v->q=1;
        v->a=255;
    }
    if(bck && os_glide_gpu_draw(r->gpu,&s,vertices,6,0))return -1;
    if(view->horizon>=view->bottom)return 0;
    s.p[GS_TEXTURE]=0;
    s.p[GS_COLOR_OTHER]=2;
    /* Type 8 disables fog for its two draws. Type 9 retains the fog
     * register. At oow=1 its lookup always uses the zero first entry. */
    if(!bck && r->fog_coloured){
        s.p[GS_FOG_MODE]=3;
        s.p[GS_FOG_COLOR]=0xffb8b8b8;
    }
    s.f[0]=(ground>>11)*8/255.f;
    s.f[1]=((ground>>5)&63)*4/255.f;
    s.f[2]=(ground&31)*8/255.f;
    s.f[3]=1;
    for(unsigned i=0;i<6;i++)vertices[i].y=(corner[i]>=2?view->bottom:view->horizon)-view->origin_y;
    return os_glide_gpu_draw(r->gpu,&s,vertices,6,0);
}

static int texture(os_3dfx *r, const os_3dfx_material *m)
{
    unsigned at = 0;
    unsigned slots = r->profile!=OS_3DFX_PROFILE_GENERIC ? CACHE-1 : CACHE; /* the last one is the backdrop's */
    for (unsigned i = 0; i < slots; ++i) {
        if (r->cache[i].pixels == m->indices && r->cache[i].palette == m->palette &&
            r->cache[i].texture_quality==m->texture_quality && r->cache[i].type == m->type && r->cache[i].bank_key==m->bank_key && r->cache[i].revision == m->revision && r->cache[i].width == m->width && r->cache[i].height == m->height && r->cache[i].extent_u==m->extent_u && r->cache[i].extent_v==m->extent_v) {
            r->cache[i].age = ++r->clock; return (int)i + 1;
        }
        if (r->cache[i].age < r->cache[at].age) at = i;
    }
    unsigned upload_w=m->width,upload_h=m->height;int brighten=0;uint32_t key=0;
    if(r->profile!=OS_3DFX_PROFILE_GENERIC) {
        os_glide_texture_info info;
        unsigned u=m->extent_u?m->extent_u:m->width, v=m->extent_v?m->extent_v:m->height;
        int ok;
        if(r->profile==OS_3DFX_PROFILE_S2)
            ok=s2_glide_texture(m->bank_key,&info,r->decoded,256*256,m->indices,m->bytes,m->palette,m->type,u,v,1.f,m->blend_to);
        else
            ok=sr_glide_texture(&info,r->decoded,256*256,m->indices,m->bytes,m->palette,m->type,u,v,
                                  m->texture_quality>0 ? m->texture_quality : 1.f,m->blend_to);
        if(!ok)return -1;
        upload_w=info.width;upload_h=info.height;brighten=info.glow;key=info.key;
    } else {
    int blended = m->type == 224 || m->type == 256 || m->type == 288;
    unsigned first = 48;
    int has_strength = 0;brighten=m->type==288;
    if (brighten) for (unsigned y = 0; y < m->height; ++y) for (unsigned x = 0; x < m->width; ++x) {
        size_t o = (size_t)y * 256 + x;
        unsigned idx = o < m->bytes ? m->indices[o] : 0;
        if (idx) { has_strength = 1; if (idx < first || idx >= first + 16) brighten = 0; }
    }
    brighten = brighten && has_strength;
    for (unsigned y = 0; y < m->height; ++y) for (unsigned x = 0; x < m->width; ++x) {
        size_t o = (size_t)y * 256 + x;
        unsigned idx = o < m->bytes ? m->indices[o] : 0;
        uint32_t c = os_rgb565(m->palette[idx]);
        if ((m->type == 64 || blended) && !idx) c = 0;
        if (m->type == 224 && idx) c = (c & 0xffffff) | 0x80000000u;
        if (m->type == 256 && idx >= 240) c = (c & 0xffffff) | 0x80000000u;
        if (m->type == 288) {
            if (m->surface_owner>255)return -1;
    if (m->type == 288 && idx >= 80) {
                r->decoded[(size_t)y * m->width + x] = c; continue;
            }
            if (idx > 111) idx = 111;
            if (brighten) {
                unsigned k = idx >= first && idx < first + 16 ? (idx - first) * 255 / 15 : 0;
                c = 0xff000000u | k << 16 | k << 8 | k;
            } else c = (m->blend_to[idx] & 0xffffff) | (unsigned)(m->blend_amount[idx] * 255) << 24;
        }
        r->decoded[(size_t)y * m->width + x] = c;
    }
    }
    if (os_glide_gpu_texture(r->gpu, at, upload_w, upload_h, 1, r->decoded, (size_t)upload_w * upload_h * 4)) return -1;
    r->cache[at].brighten = brighten;
    r->cache[at].texture_quality=m->texture_quality;
    r->cache[at].bank_key=m->bank_key;r->cache[at].key=key;r->cache[at].extent_u=m->extent_u;r->cache[at].extent_v=m->extent_v;
    r->cache[at].revision = m->revision; r->cache[at].pixels = m->indices; r->cache[at].palette = m->palette;
    r->cache[at].type = m->type; r->cache[at].width = m->width; r->cache[at].height = m->height; r->cache[at].age = ++r->clock;
    return (int)at + 1;
}
int os_3dfx_draw(os_3dfx *r, const os_3dfx_material *m, const os_3dfx_vertex v[3], float near, float far, uint32_t fog)
{
    if (!r || !r->active || !m || !v || !m->width || m->width > 256 || !m->height || m->height > 256) return -1;
    if (m->type == 288 && (!m->indices || !m->blend_to || !m->blend_amount)) return -1;
    os_glide_state s = {0};
    s.f[GS_SURFACE_OWNER]=r->scene_depth?(float)m->surface_owner:0;
    s.p[GS_WIDTH] = r->width; s.p[GS_HEIGHT] = r->height;
    s.p[GS_RIGHT] = r->width; s.p[GS_BOTTOM] = r->height;
    /* The patch submits painter-ordered geometry: no grDepthBufferMode call.
     * 56acf disables culling (the engine has already selected visible faces). */
    s.p[GS_DEPTH_MODE] = r->scene_depth?1:0;
    if(r->scene_depth){s.p[GS_DEPTH_CMP]=6;s.p[GS_DEPTH_WRITE]=m->type!=224 && m->type!=256 && m->type!=288;}
    s.p[GS_COLOR_FUNC] = 3; s.p[GS_COLOR_FACTOR] = 8;
    s.p[GS_COLOR_LOCAL] = 1; s.p[GS_COLOR_OTHER] = m->indices ? 1 : 2;
    s.p[GS_TEX_FUNC] = 1;
    s.p[GS_SRC_RGB] = s.p[GS_SRC_ALPHA] = 4;
    s.p[GS_DST_RGB] = s.p[GS_DST_ALPHA] = 0;
    s.p[GS_CLAMP_S] = s.p[GS_CLAMP_T] = m->type != 160;
    /* CD21e/CE043: bilinear texture filtering in the patch's textured modes. */
    s.p[GS_MIN_FILTER] = s.p[GS_MAG_FILTER] = 1;
    s.f[0] = (m->flat_rgb >> 16 & 255) / 255.0f;
    s.f[1] = (m->flat_rgb >> 8 & 255) / 255.0f; s.f[2] = (m->flat_rgb & 255) / 255.0f; s.f[3] = 1;
    s.f[4] = 1.0f / m->width; s.f[5] = 1.0f / m->height;
    if (m->indices) {
        if (!m->palette) return -1;
        int slot = texture(r, m); if (slot < 0) return -1;
        s.p[GS_TEXTURE] = (unsigned)slot;
    }
    s.p[GS_KEY_MODE] = m->type == 64 ? 2 : 0;
    if (r->profile==OS_3DFX_PROFILE_GENERIC && s.p[GS_TEXTURE] && (m->type == 224 || m->type == 256 || m->type == 288)) {
        s.p[GS_ALPHA_SOURCE] = 2;
        s.p[GS_SRC_ALPHA] = 0; s.p[GS_DST_ALPHA] = 4; /* opaque output frame */
        if (r->cache[s.p[GS_TEXTURE] - 1].brighten) {
            s.p[GS_ALPHA_SOURCE] = 0; s.p[GS_SRC_RGB] = 2; s.p[GS_DST_RGB] = 4;
        } else { s.p[GS_SRC_RGB] = 1; s.p[GS_DST_RGB] = 5; }
    }
    if (far > near && m->type != 224 && m->type != 256 && m->type != 288) {
        s.p[GS_FOG_MODE] = 2; s.p[GS_FOG_COLOR] = fog;
        s.f[6] = near; s.f[7] = far;
    }
    if(r->profile!=OS_3DFX_PROFILE_GENERIC) {
        s.f[GS_SST1_WRITE] = 1.f;
        unsigned slot=s.p[GS_TEXTURE];int glow=slot?r->cache[slot-1].brighten:0;
        uint32_t key=slot?r->cache[slot-1].key:0;
        if(!glide_material_state(&s,m->type,glow,key))return -1;
        /* Rally races use the DOS painter list. The separate menu
         * compositor still requests depth for overlapping objects. */
        if(r->scene_depth){s.p[GS_DEPTH_MODE]=1;s.p[GS_DEPTH_CMP]=6;s.p[GS_DEPTH_WRITE]=m->type!=224 && m->type!=256 && m->type!=288;}
        s.f[4]=1.f/(m->extent_u?m->extent_u:m->width);s.f[5]=1.f/(m->extent_v?m->extent_v:m->height);
        if(!m->indices) {
            unsigned c=os_pack565(m->flat_rgb);s.p[GS_COLOR_OTHER]=2;
            s.f[0]=(c>>11)*8/255.f;s.f[1]=(c>>5&63)*4/255.f;s.f[2]=(c&31)*8/255.f;
        }
        int coloured = (fog & 0xffffff) != 0;
        if (far > near && (r->profile == OS_3DFX_PROFILE_RALLY || !(m->type==288 && glow))) {
            if (!isfinite(near) || !isfinite(far) || far < 1 || far > 10000000) return -1;
            int distance = -(int)far;
            int rally = r->profile == OS_3DFX_PROFILE_RALLY;
            /* 5528d..552bc keys the Rally table by both distances. A miss
             * observes the colour last programmed via 54e99. */
            if (distance != r->fog_distance || (rally ? near != r->fog_near : coloured != r->fog_coloured)) {
                if(!fog_table(r,distance,near,rally ? r->fog_coloured : coloured))return -1;
            }
            r->fog_coloured=coloured;
            if (!(m->type==288 && glow)) {
                s.p[GS_FOG_MODE]=3;
                s.p[GS_FOG_COLOR]=fog;
                memcpy(s.f+8,r->fog_table,sizeof r->fog_table);
            } else s.p[GS_FOG_MODE]=0;
        } else {
            s.p[GS_FOG_MODE]=0;
            if (r->profile == OS_3DFX_PROFILE_RALLY) {
                r->fog_distance=0;
                r->fog_coloured=coloured;
            }
        }
    }
    os_glide_vertex out[3] = {0};
    for (unsigned i = 0; i < 3; ++i) {
        if (!isfinite(v[i].x) || !isfinite(v[i].y) || !isfinite(v[i].u) || !isfinite(v[i].v) ||
            !isfinite(v[i].reciprocal_z) || v[i].reciprocal_z <= 0) return -1;
        out[i].x = v[i].x; out[i].y = v[i].y;
        out[i].oow = out[i].q = v[i].reciprocal_z;
        if(r->scene_depth)out[i].ooz=v[i].reciprocal_z*65535.f*(m->depth_bias>0?m->depth_bias:1.f);
        out[i].sow = v[i].u * out[i].q; out[i].tow = v[i].v * out[i].q;
        out[i].r = out[i].g = out[i].b = out[i].a = 255;
    }
    return os_glide_gpu_draw(r->gpu, &s, out, 3, 0);
}
/* GLIDE2X.OVL ordinal 63 constructs two triangles per line. A horizontal
 * major axis expands vertically by half a pixel; a vertical one expands
 * horizontally. Use the same SST-1 RGB565 write as the scene. */
int os_3dfx_rally_needle(os_3dfx *r,const int points[4][2],uint32_t *out,size_t bytes)
{
    if(!r || r->active || !points || !out || bytes!=(size_t)r->width*r->height*4)return -1;
    os_glide_state s={0};
    s.p[GS_WIDTH]=s.p[GS_RIGHT]=r->width;
    s.p[GS_HEIGHT]=s.p[GS_BOTTOM]=r->height;
    s.p[GS_COLOR_FUNC]=1;
    s.p[GS_COLOR_LOCAL]=1;
    s.p[GS_SRC_RGB]=s.p[GS_SRC_ALPHA]=4;
    s.f[1]=8.f/255.f;
    s.f[2]=216.f/255.f;
    s.f[3]=1;
    s.f[GS_SST1_WRITE]=1;
    os_glide_vertex vertices[18];
    unsigned count=0;
    for(int i=0;i<3;i++){
        const int *a=points[i],*b=points[3];
        if(a[1]>b[1]){const int *swap=a;a=b;b=swap;}
        int dx=b[0]-a[0],dy=b[1]-a[1];
        if(!dx && !dy)continue;
        float offset_x=abs(dx)<dy?.5f:0.f;
        float offset_y=.5f-offset_x;
        const os_glide_vertex corners[]={
            {.x=a[0]-offset_x,.y=a[1]-offset_y,.q=1,.oow=1},
            {.x=b[0]-offset_x,.y=b[1]-offset_y,.q=1,.oow=1},
            {.x=b[0]+offset_x,.y=b[1]+offset_y,.q=1,.oow=1},
            {.x=a[0]+offset_x,.y=a[1]+offset_y,.q=1,.oow=1},
        };
        const unsigned order[]={0,1,2,0,3,2};
        for(unsigned v=0;v<6;v++)vertices[count++]=corners[order[v]];
    }
    if(os_glide_gpu_clear(r->gpu,0xff000000))return -1;
    if(count && os_glide_gpu_draw(r->gpu,&s,vertices,count,0))return -1;
    return os_glide_gpu_read(r->gpu,out,bytes);
}

/* STRT3FX 0xc0bcd submits two black triangles over the back buffer.
 * Their common right edge lies at width - 1 in Glide screen coordinates. */
static int rally_overlay(os_3dfx *r, uint32_t colour, unsigned alpha, int presentation)
{
    if (!r || !r->active || r->profile != OS_3DFX_PROFILE_RALLY) return -1;
    os_glide_state s = {0};
    s.p[GS_WIDTH] = s.p[GS_RIGHT] = r->width;
    s.p[GS_HEIGHT] = s.p[GS_BOTTOM] = r->height;
    int clear=presentation==2;
    s.p[GS_COLOR_FUNC]=1;
    s.p[GS_COLOR_LOCAL]=1;
    s.p[GS_SRC_RGB] = clear?4:1;
    s.p[GS_DST_RGB] = clear?0:5;
    s.p[GS_SRC_ALPHA] = 4;
    s.f[0] = ((colour >> 16) & 255) / 255.f;
    s.f[1] = ((colour >> 8) & 255) / 255.f;
    s.f[2] = (colour & 255) / 255.f;
    s.f[3] = alpha / 255.f;
    s.f[GS_SST1_WRITE] = 1;
    float right = (float)(r->width - 1), bottom = (float)r->height;
    if (clear) right=(float)r->width;
    else if (presentation) {
        /* STRT3FX 0x54c60..0x54cd8, in physical 640x480 coordinates. */
        right = 639.8f * (r->width / 640.f);
        bottom = 479.f * (r->height / 480.f);
    }
    os_glide_vertex vertices[] = {
        {.x=0, .y=0}, {.x=right, .y=0}, {.x=right, .y=bottom},
        {.x=0, .y=0}, {.x=right, .y=bottom}, {.x=0, .y=bottom}
    };
    for (unsigned i = 0; i < 6; ++i) vertices[i].q = vertices[i].oow = 1;
    return os_glide_gpu_draw(r->gpu, &s, vertices, 6, 0);
}
int os_3dfx_rally_menu_shade(os_3dfx *r)
{
    return rally_overlay(r,0,96,0);
}

int os_3dfx_rally_menu_clear_white(os_3dfx *r)
{
    /* 0xc0cfe expands the RGB565 clear value by shifting each channel. */
    return rally_overlay(r,0xf8fcf8,255,2);
}
int os_3dfx_rally_menu_fade(os_3dfx *r,int white,unsigned level)
{
    if (level>31) return -1;
    return rally_overlay(r,white?0xffffff:0,level<<3,1);
}
int os_3dfx_end(os_3dfx *r, uint32_t *out, size_t n)
{
    if (!r || !r->active || !out || n != (size_t)r->width * r->height * 4) return -1;
    int err = os_glide_gpu_read(r->gpu, out, n);
    r->active = 0;
    return err;
}
