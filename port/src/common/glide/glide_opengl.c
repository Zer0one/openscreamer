/* Native offscreen OpenGL 4.1 adapter. GLSL implements the shared Glide state;
 * material decoding and scene sorting are the same as Metal's. No SDL/window
 * dependency: a private CGL context is acquired per call and the host context
 * is restored before returning (also on errors). */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <OpenGL/gl3ext.h>
#include "common/maths.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/glide/glide_gpu_internal.h"
#include "host/message.h"
#include "glide_gl_shaders.h"
_Static_assert(sizeof(os_glide_state)==448,"Glide state ABI");
_Static_assert(sizeof(os_glide_vertex)==48,"Glide vertex ABI");
#define TEX_SLOTS 128
#define BATCH_VERTICES 4096
struct gl_texture { GLuint id; unsigned refs; };
static void texture_release(struct gl_texture *t) {
    if(t && !--t->refs){glDeleteTextures(1,&t->id);free(t);}
}
struct deferred_gl {
    struct deferred_gl *next;
    os_glide_state state;
    unsigned count; int lines; struct gl_texture *texture;
    os_glide_vertex vertices[];
};
#define MAX_PENDING 128
struct footprint { float x[3], y[3]; };
struct os_glide_gl {
    int texture_barrier, snapshot_dirty;
    GLuint snapshot;
    unsigned pending_count;
    struct footprint pending[MAX_PENDING];
    CGLContextObj context;
    unsigned width,height;
    GLuint fbo[2],color[2],depth,white;
    struct gl_texture *textures[TEX_SLOTS];
    GLuint program,vao,vbo;
    GLint state_p,state_f;
    os_glide_state state;
    os_glide_vertex vertices[BATCH_VERTICES];
    unsigned count; int lines,recording;
    struct gl_texture *replay_texture;
    size_t deferred_bytes;
    struct deferred_gl *first,*last;
};
static int enter(os_glide_gl *g,CGLContextObj *old) {
    if(!g)return -1;
    *old=CGLGetCurrentContext();return CGLSetCurrentContext(g->context)==kCGLNoError?0:-1;
}
static int leave(CGLContextObj old) {
    GLenum err=glGetError();
    int bad=CGLSetCurrentContext(old)!=kCGLNoError;
    if(err)fprintf(stderr,"[glide-opengl] GL error 0x%x\n",err);
    return err||bad?-1:0;
}
static GLenum blend(unsigned n,int src) {
    switch(n) {
    case 0:return GL_ZERO;case 1:return GL_SRC_ALPHA;
    case 2:return src?GL_DST_COLOR:GL_SRC_COLOR;case 3:return GL_DST_ALPHA;
    case 4:return GL_ONE;case 5:return GL_ONE_MINUS_SRC_ALPHA;
    case 6:return src?GL_ONE_MINUS_DST_COLOR:GL_ONE_MINUS_SRC_COLOR;
    case 7:return GL_ONE_MINUS_DST_ALPHA;default:return GL_SRC_ALPHA_SATURATE;
    }
}
/* The rasterizer owns each shared edge once. A second triangle can read
 * the same framebuffer snapshot when its covered pixels are disjoint. */
static int separates_triangles(const struct footprint *a, const struct footprint *b)
{
    for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3, k = (i + 2) % 3;
        double nx = a->y[i] - a->y[j], ny = a->x[j] - a->x[i];
        double side = nx*(a->x[k]-a->x[i]) + ny*(a->y[k]-a->y[i]);
        if (side == 0) continue;
        if (side < 0) { nx = -nx; ny = -ny; }
        double guard = fabs(nx) + fabs(ny);
        int outside = 1, opposite = 1, shared = 0;
        for (int v = 0; v < 3; ++v) {
            double distance = nx*(b->x[v]-a->x[i]) + ny*(b->y[v]-a->y[i]);
            if (distance > -guard) outside = 0;
            if (distance > 0) opposite = 0;
            if (b->x[v] == a->x[i] && b->y[v] == a->y[i]) shared |= 1;
            if (b->x[v] == a->x[j] && b->y[v] == a->y[j]) shared |= 2;
        }
        if (outside || (shared == 3 && opposite)) return 1;
    }
    return 0;
}

static void draw_with_destination(os_glide_gl *g)
{
    GLenum kind = g->lines ? GL_LINES : GL_TRIANGLES;
    unsigned step = g->lines ? 2 : 3, first = 0;
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g->texture_barrier ? g->color[1] : g->snapshot);
    for (unsigned i = 0; i < g->count; i += step) {
        struct footprint triangle;
        int sync = g->snapshot_dirty || g->lines || g->pending_count == MAX_PENDING;
        if (!g->lines) {
            for (unsigned k = 0; k < 3; ++k) {
                triangle.x[k] = g->vertices[i+k].x;
                triangle.y[k] = g->vertices[i+k].y;
            }
            for (unsigned k = 0; !sync && k < g->pending_count; ++k)
                sync = !separates_triangles(&triangle, &g->pending[k]) &&
                       !separates_triangles(&g->pending[k], &triangle);
        }
        if (sync) {
            if (i > first) glDrawArrays(kind, first, i-first);
            if (g->texture_barrier) glTextureBarrierNV();
            else glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, g->width, g->height);
            first = i;
            g->pending_count = 0;
            g->snapshot_dirty = g->lines;
        }
        if (!g->lines) g->pending[g->pending_count++] = triangle;
    }
    glDrawArrays(kind, first, g->count-first);
    glBindTexture(GL_TEXTURE_2D, g->white);
    glActiveTexture(GL_TEXTURE0);
}

static int batch(os_glide_gl *g) {
    if(!g->count)return 0;
    const os_glide_state *s=&g->state;
    if(s->p[GS_RIGHT]<=s->p[GS_LEFT]||s->p[GS_BOTTOM]<=s->p[GS_TOP]){g->count=0;return 0;}
    glBindFramebuffer(GL_FRAMEBUFFER,g->fbo[1]);
    glViewport(0,0,g->width,g->height);
    glEnable(GL_SCISSOR_TEST);
    glScissor(s->p[GS_LEFT],s->p[GS_TOP],s->p[GS_RIGHT]-s->p[GS_LEFT],s->p[GS_BOTTOM]-s->p[GS_TOP]);
    static const GLenum cmps[]={GL_NEVER,GL_LESS,GL_EQUAL,GL_LEQUAL,GL_GREATER,GL_NOTEQUAL,GL_GEQUAL,GL_ALWAYS};
    if(s->p[GS_DEPTH_MODE])glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
    glDepthFunc(cmps[s->p[GS_DEPTH_CMP]]);glDepthMask(s->p[GS_DEPTH_MODE]&&s->p[GS_DEPTH_WRITE]?GL_TRUE:GL_FALSE);
    unsigned owner=s->p[GS_DEPTH_MODE]?(unsigned)s->f[GS_SURFACE_OWNER]:0;
    glEnable(GL_STENCIL_TEST);glStencilMask(255);
    glStencilFunc(GL_ALWAYS,(GLint)owner,255);glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
    if (s->f[GS_SST1_WRITE]) glDisable(GL_BLEND); else glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(blend(s->p[GS_SRC_RGB],1),blend(s->p[GS_DST_RGB],0),blend(s->p[GS_SRC_ALPHA],1),blend(s->p[GS_DST_ALPHA],0));
    glUseProgram(g->program);
    glUniform1uiv(g->state_p,GS_PARAMETER_COUNT,s->p);glUniform1fv(g->state_f,GS_FLOAT_COUNT,s->f);
    struct gl_texture *bound=g->replay_texture?g->replay_texture:(s->p[GS_TEXTURE]?g->textures[s->p[GS_TEXTURE]-1]:NULL);
    GLuint tex=bound?bound->id:g->white;
    if(!tex)return -1;
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,tex);
    GLenum min=s->p[GS_MIN_FILTER]?GL_LINEAR:GL_NEAREST;
    if(s->p[GS_MIPMAP])min=s->p[GS_MIN_FILTER]?GL_LINEAR_MIPMAP_NEAREST:GL_NEAREST_MIPMAP_NEAREST;
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,min);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,s->p[GS_MAG_FILTER]?GL_LINEAR:GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,s->p[GS_CLAMP_S]?GL_CLAMP_TO_EDGE:GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,s->p[GS_CLAMP_T]?GL_CLAMP_TO_EDGE:GL_REPEAT);
    glBindVertexArray(g->vao);glBindBuffer(GL_ARRAY_BUFFER,g->vbo);
    glBufferData(GL_ARRAY_BUFFER,g->count*sizeof *g->vertices,g->vertices,GL_STREAM_DRAW);
    if(owner){
        int destination=s->f[GS_SST1_WRITE] && (s->p[GS_SRC_RGB]!=4 || s->p[GS_DST_RGB]!=0);
        GLenum kind=g->lines?GL_LINES:GL_TRIANGLES;unsigned step=g->lines?2:3;
        if(destination){glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,g->texture_barrier?g->color[1]:g->snapshot);}
        for(unsigned i=0;i<g->count;i+=step)for(unsigned pass=0;pass<2;pass++){
            if(destination){if(g->texture_barrier)glTextureBarrierNV();else glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,g->width,g->height);}
            glStencilFunc(pass?GL_NOTEQUAL:GL_EQUAL,(GLint)owner,255);
            glDepthFunc(pass?cmps[s->p[GS_DEPTH_CMP]]:GL_ALWAYS);
            glDrawArrays(kind,(GLint)i,(GLsizei)step);
        }
        if(destination){glBindTexture(GL_TEXTURE_2D,g->white);glActiveTexture(GL_TEXTURE0);}
        g->pending_count=0;g->snapshot_dirty=1;
    } else if (s->f[GS_SST1_WRITE] && (s->p[GS_SRC_RGB] != 4 || s->p[GS_DST_RGB] != 0)) {
        draw_with_destination(g);
    } else {
        glDrawArrays(g->lines ? GL_LINES : GL_TRIANGLES, 0, g->count);
        g->snapshot_dirty = 1;
    }
    g->count=0;
    return glGetError()==GL_NO_ERROR?0:-1;
}
static void discard(os_glide_gl *g) {
    while(g->first) {
        struct deferred_gl *d=g->first;g->first=d->next;
        texture_release(d->texture);free(d);
    }
    g->last=NULL;g->recording=0;g->deferred_bytes=0;
}
void os_glide_gl_close(os_glide_gl *g) {
    if(!g)return;
    CGLContextObj old=CGLGetCurrentContext();
    if(g->context && CGLSetCurrentContext(g->context)==kCGLNoError) {
        discard(g);g->count=0;
        glDeleteFramebuffers(2,g->fbo);glDeleteTextures(2,g->color);
        for(unsigned i=0;i<TEX_SLOTS;i++)texture_release(g->textures[i]);
        glDeleteTextures(1,&g->white);glDeleteTextures(1,&g->snapshot);
        glDeleteRenderbuffers(1,&g->depth);glDeleteBuffers(1,&g->vbo);glDeleteVertexArrays(1,&g->vao);
        if(g->program)glDeleteProgram(g->program);
        CGLSetCurrentContext(old==g->context?NULL:old);
    }
    if(g->context)CGLDestroyContext(g->context);free(g);
}
static GLuint shader(GLenum type,const char *source,char *error,size_t cap) {
    GLuint sh=glCreateShader(type);glShaderSource(sh,1,&source,NULL);glCompileShader(sh);
    GLint good=0;glGetShaderiv(sh,GL_COMPILE_STATUS,&good);
    if(!good) { if(error&&cap)glGetShaderInfoLog(sh,(GLsizei)cap,NULL,error);glDeleteShader(sh);return 0; }
    return sh;
}
os_glide_gl *os_glide_gl_open(unsigned w,unsigned h,char *error,size_t cap) {
    if(error&&cap)error[0]=0;
    if(!w||!h||w>4096||h>4096){if(error&&cap)snprintf(error,cap,"invalid dimensions");return NULL;}
    os_glide_gl *g=calloc(1,sizeof *g);if(!g)return NULL;
    CGLPixelFormatAttribute attrs[]={kCGLPFAOpenGLProfile,(CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,kCGLPFAAccelerated,(CGLPixelFormatAttribute)0};
    CGLPixelFormatObj pf=NULL;GLint np=0;
    CGLError e=CGLChoosePixelFormat(attrs,&pf,&np);
    if(e==kCGLNoError&&pf)e=CGLCreateContext(pf,NULL,&g->context);
    if(pf)CGLDestroyPixelFormat(pf);
    if(e!=kCGLNoError||!g->context){if(error&&cap)snprintf(error,cap,"CGL: %s",CGLErrorString(e));free(g);return NULL;}
    CGLContextObj old;
    if(enter(g,&old)){os_glide_gl_close(g);return NULL;}
    g->width=w;g->height=h;
    GLuint vs=shader(GL_VERTEX_SHADER,os_glide_gl_vertex,error,cap),fs=shader(GL_FRAGMENT_SHADER,os_glide_gl_fragment,error,cap);
    GLint linked=0;
    if(vs&&fs) {
        g->program=glCreateProgram();glAttachShader(g->program,vs);glAttachShader(g->program,fs);
        glBindAttribLocation(g->program,0,"position_depth");glBindAttribLocation(g->program,1,"color");glBindAttribLocation(g->program,2,"texture_q");
        glBindFragDataLocation(g->program,0,"result");glLinkProgram(g->program);glGetProgramiv(g->program,GL_LINK_STATUS,&linked);
        if(!linked&&error&&cap)glGetProgramInfoLog(g->program,(GLsizei)cap,NULL,error);
    }
    if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);
    int bad=!linked;
    if(!bad) {
        glUseProgram(g->program);g->state_p=glGetUniformLocation(g->program,"p[0]");g->state_f=glGetUniformLocation(g->program,"f[0]");
        glUniform1i(glGetUniformLocation(g->program,"tex"),0);
        glUniform1i(glGetUniformLocation(g->program,"lastPixel"),1);
        GLint count = 0; glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (GLint i=0; i<count; ++i)
            if (!strcmp((const char *)glGetStringi(GL_EXTENSIONS,i),"GL_NV_texture_barrier"))
                g->texture_barrier = 1;
        if (!g->texture_barrier) {
            glGenTextures(1,&g->snapshot);
            glBindTexture(GL_TEXTURE_2D,g->snapshot);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_BGRA,GL_UNSIGNED_BYTE,NULL);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        }
        glGenVertexArrays(1,&g->vao);glBindVertexArray(g->vao);glGenBuffers(1,&g->vbo);glBindBuffer(GL_ARRAY_BUFFER,g->vbo);
        for(unsigned a=0;a<3;a++){glEnableVertexAttribArray(a);glVertexAttribPointer(a,4,GL_FLOAT,GL_FALSE,sizeof(os_glide_vertex),(void *)(uintptr_t)(a*16));}
        glGenTextures(2,g->color);glGenFramebuffers(2,g->fbo);glGenRenderbuffers(1,&g->depth);
        glBindRenderbuffer(GL_RENDERBUFFER,g->depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH32F_STENCIL8,w,h);
        for(unsigned b=0;b<2;b++) {
            glBindTexture(GL_TEXTURE_2D,g->color[b]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_BGRA,GL_UNSIGNED_BYTE,NULL);
            glBindFramebuffer(GL_FRAMEBUFFER,g->fbo[b]);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,g->color[b],0);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,g->depth);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)bad=1;
        }
        glGenTextures(1,&g->white);glBindTexture(GL_TEXTURE_2D,g->white);uint32_t white=0xffffffff;
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_BGRA,GL_UNSIGNED_BYTE,&white);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,0);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,g->white);glActiveTexture(GL_TEXTURE0);
        glDisable(GL_DITHER);glDisable(GL_CULL_FACE);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ALIGNMENT,1);
        fprintf(stderr,"[glide-opengl] %ux%u, %s / %s\n",w,h,glGetString(GL_RENDERER),glGetString(GL_VERSION));
    }
    bad|=leave(old)!=0;
    if(bad){if(error&&cap&&!error[0])snprintf(error,cap,"OpenGL initialization failed");os_glide_gl_close(g);return NULL;}
    if(os_glide_gl_clear(g,0xff000000)||os_glide_gl_swap(g)||os_glide_gl_clear(g,0xff000000)){if(error&&cap)snprintf(error,cap,"OpenGL clear failed");os_glide_gl_close(g);return NULL;}
    return g;
}
int os_glide_gl_clear_depth(os_glide_gl *g,uint32_t c,float z) {
    if(!g||g->recording||!isfinite(z)||z<0||z>1)return -1;
    CGLContextObj old;if(enter(g,&old))return -1;
    int bad=batch(g);
    glBindFramebuffer(GL_FRAMEBUFFER,g->fbo[1]);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);
    glClearColor((c>>16&255)/255.f,(c>>8&255)/255.f,(c&255)/255.f,(c>>24)/255.f);glClearDepth(z);glStencilMask(255);glClearStencil(0);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);g->snapshot_dirty=1;
    return leave(old)||bad?-1:0;
}
int os_glide_gl_clear(os_glide_gl *g,uint32_t c){return os_glide_gl_clear_depth(g,c,1);}
int os_glide_gl_read_buffer(os_glide_gl *g,unsigned b,void *p,size_t n) {
    if(!g||g->recording||b>1||!p||n<(size_t)g->width*g->height*4)return -1;
    CGLContextObj old;if(enter(g,&old))return -1;int bad=batch(g);
    glBindFramebuffer(GL_FRAMEBUFFER,g->fbo[b]);glReadPixels(0,0,g->width,g->height,GL_BGRA,GL_UNSIGNED_BYTE,p);
    return leave(old)||bad?-1:0;
}
int os_glide_gl_read(os_glide_gl *g,void *p,size_t n){return os_glide_gl_read_buffer(g,1,p,n);}
int os_glide_gl_write_buffer(os_glide_gl *g,unsigned b,const void *p,size_t n) {
    if(!g||g->recording||b>1||!p||n<(size_t)g->width*g->height*4)return -1;
    CGLContextObj old;if(enter(g,&old))return -1;int bad=batch(g);
    if (b==1) g->snapshot_dirty=1;
    glBindTexture(GL_TEXTURE_2D,g->color[b]);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,g->width,g->height,GL_BGRA,GL_UNSIGNED_BYTE,p);
    return leave(old)||bad?-1:0;
}
int os_glide_gl_swap(os_glide_gl *g) {
    if(!g||g->recording)return -1;CGLContextObj old;if(enter(g,&old))return -1;int bad=batch(g);
    g->snapshot_dirty=1;
    GLuint t=g->color[0];g->color[0]=g->color[1];g->color[1]=t;t=g->fbo[0];g->fbo[0]=g->fbo[1];g->fbo[1]=t;
    return leave(old)||bad?-1:0;
}
int os_glide_gl_texture(os_glide_gl *g,unsigned slot,unsigned w,unsigned h,unsigned levels,const uint32_t *pixels,size_t bytes) {
    if(!g||slot>=TEX_SLOTS||!pixels||!w||!h||w>256||h>256||!levels||levels>9)return -1;
    unsigned maximum=1;for(unsigned edge=w>h?w:h;edge>1;edge/=2)maximum++;
    if(levels>maximum)return -1;
    size_t need=0;unsigned x=w,y=h;for(unsigned i=0;i<levels;i++){need+=(size_t)x*y*4;x=x>1?x/2:1;y=y>1?y/2:1;}
    if(bytes<need)return -1;
    CGLContextObj old;if(enter(g,&old))return -1;int bad=batch(g);
    struct gl_texture *t=calloc(1,sizeof *t);
    if(!t){leave(old);return -1;}
    t->refs=1;glGenTextures(1,&t->id);glBindTexture(GL_TEXTURE_2D,t->id);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,levels-1);
    const uint8_t *p=(const uint8_t *)pixels;x=w;y=h;
    for(unsigned i=0;i<levels;i++){glTexImage2D(GL_TEXTURE_2D,i,GL_RGBA8,x,y,0,GL_BGRA,GL_UNSIGNED_BYTE,p);p+=(size_t)x*y*4;x=x>1?x/2:1;y=y>1?y/2:1;}
    texture_release(g->textures[slot]);g->textures[slot]=t;
    return leave(old)||bad?-1:0;
}
int os_glide_gl_draw(os_glide_gl *g,const os_glide_state *s,const os_glide_vertex *v,unsigned n,int lines) {
    if(!g||!s||!v||!n||n>BATCH_VERTICES||n%(lines?2:3)||s->p[0]!=g->width||s->p[1]!=g->height||
       s->p[20]>g->width||s->p[21]>g->height||s->p[22]>g->width||s->p[23]>g->height||s->p[3]>7||s->p[15]>TEX_SLOTS||
       s->p[24]>1||s->p[25]>1||s->p[26]>1||s->p[27]>1)return -1;
    if(!isfinite(s->f[GS_SURFACE_OWNER]) || s->f[GS_SURFACE_OWNER]<0 || s->f[GS_SURFACE_OWNER]>255 || floorf(s->f[GS_SURFACE_OWNER])!=s->f[GS_SURFACE_OWNER])return -1;
    if(s->p[GS_TEXTURE]&&!g->textures[s->p[GS_TEXTURE]-1])return -1;
    for(unsigned i=16;i<20;i++)if(s->p[i]>7&&s->p[i]!=15)return -1;
    CGLContextObj old;if(enter(g,&old))return -1;int bad=0;
    if(g->recording) {
        size_t size=sizeof(struct deferred_gl)+n*sizeof *v;
        struct deferred_gl *d=size>32u*1024u*1024u-g->deferred_bytes?NULL:calloc(1,size);
        if(!d)bad=1;
        else {
            d->state=*s;d->count=n;d->lines=lines;memcpy(d->vertices,v,n*sizeof *v);
            /* Retain this version across cache-slot replacements, exactly as
             * the Metal adapter does. Storage is shared between captured draws. */
            if(s->p[GS_TEXTURE]) {
                d->texture=g->textures[s->p[GS_TEXTURE]-1];++d->texture->refs;
            }
            if(bad){texture_release(d->texture);free(d);}
            else {if(g->last)g->last->next=d;else g->first=d;g->last=d;g->deferred_bytes+=size;}
        }
    } else {
        if(g->count&&(g->lines!=lines||memcmp(&g->state,s,sizeof *s)||g->count+n>BATCH_VERTICES))bad=batch(g);
        if(!bad){g->state=*s;g->lines=lines;memcpy(g->vertices+g->count,v,n*sizeof *v);g->count+=n;}
    }
    return leave(old)||bad?-1:0;
}
int os_glide_gl_defer_begin(os_glide_gl *g) {
    if(!g||g->recording||g->first)return -1;CGLContextObj old;if(enter(g,&old))return -1;
    int bad=batch(g);if(!bad)g->recording=1;return leave(old)||bad?-1:0;
}
int os_glide_gl_defer_cancel(os_glide_gl *g) {
    if(!g||!g->recording)return -1;CGLContextObj old;if(enter(g,&old))return -1;discard(g);return leave(old);
}
int os_glide_gl_defer_submit(os_glide_gl *g,const void *p,size_t n) {
    if(!g||!g->recording||!p||n<(size_t)g->width*g->height*4)return -1;
    g->recording=0;int bad=os_glide_gl_clear_depth(g,0,1)||os_glide_gl_write_buffer(g,1,p,n);
    CGLContextObj old;if(enter(g,&old)){g->recording=1;return -1;}
    for(struct deferred_gl *d=g->first;!bad&&d;d=d->next) {
        if(g->count&&g->replay_texture!=d->texture)bad=batch(g);
        if(bad)break;g->replay_texture=d->texture;
        bad=os_glide_gl_draw(g,&d->state,d->vertices,d->count,d->lines);
    }
    if(!bad)bad=batch(g);g->count=0;g->replay_texture=0;discard(g);
    return leave(old)||bad?-1:0;
}
