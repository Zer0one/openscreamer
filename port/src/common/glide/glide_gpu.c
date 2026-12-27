/* Runtime dispatch. Selection belongs to the caller, never to GPU globals.
 * OS_GPU_METAL: the build has Metal too (the program on macOS), which is its default then; without
 * it (the Libretro core) OpenGL is.  OS_GPU_VULKAN: it has Vulkan (the core, whose frontend gives the
 * device).  The card on the CPU (glide_soft.c) is in every build. */
#include "common/glide/glide_gpu_internal.h"
#include <stdio.h>
#include <stdlib.h>
#ifndef OS_GPU_METAL
#define OS_GPU_METAL 0
#endif
#ifndef OS_GPU_VULKAN
#define OS_GPU_VULKAN 0
#endif
struct os_glide_gpu { int backend; void *context; };
#if OS_GPU_METAL
#define IF_METAL(it,other) (g->backend==OS_BACKEND_METAL ? (it) : (other))
#else
#define IF_METAL(it,other) (other)
#endif
#if OS_GPU_VULKAN
#define IF_VULKAN(it,other) (g->backend==OS_BACKEND_VULKAN ? (it) : (other))
#else
#define IF_VULKAN(it,other) (other)
#endif
#define CHOOSE(gl,soft,metal,vk) IF_METAL(metal,IF_VULKAN(vk,g->backend==OS_BACKEND_CPU ? (soft) : (gl)))
int os_gpu_backend_available(int backend)
{
    return backend == OS_BACKEND_DEFAULT || backend == OS_BACKEND_OPENGL || backend == OS_BACKEND_CPU || (OS_GPU_METAL && backend == OS_BACKEND_METAL) ||
           (OS_GPU_VULKAN && backend == OS_BACKEND_VULKAN);
}
const char *os_gpu_backend_name(int backend)
{ return backend == OS_BACKEND_CPU ? "CPU" : backend == OS_BACKEND_VULKAN ? "Vulkan" : backend == OS_BACKEND_OPENGL || !OS_GPU_METAL ? "OpenGL" : "Metal"; }
os_glide_gpu *os_glide_gpu_open_backend(int backend,unsigned w,unsigned h,char *error,size_t n)
{
    if (!os_gpu_backend_available(backend)) { if(error && n)snprintf(error,n,"unknown GPU backend");return NULL; }
    os_glide_gpu *g=calloc(1,sizeof *g);
    if(!g)return NULL;
    g->backend=backend!=OS_BACKEND_DEFAULT?backend:OS_GPU_METAL?OS_BACKEND_METAL:OS_BACKEND_OPENGL;
    g->context=CHOOSE((void *)os_glide_gl_open(w,h,error,n),(void *)os_glide_soft_open(w,h,error,n),(void *)os_glide_metal_open(w,h,error,n),(void *)os_glide_vk_open(w,h,error,n));
    if(!g->context){free(g);return NULL;}
    return g;
}
os_glide_gpu *os_glide_gpu_open(unsigned w,unsigned h,char *error,size_t n)
{ return os_glide_gpu_open_backend(OS_BACKEND_DEFAULT,w,h,error,n); }
#define DISPATCH(name,...) CHOOSE(os_glide_gl_##name(g->context,__VA_ARGS__),os_glide_soft_##name(g->context,__VA_ARGS__),os_glide_metal_##name(g->context,__VA_ARGS__),os_glide_vk_##name(g->context,__VA_ARGS__))
int os_glide_gpu_clear(os_glide_gpu *g,uint32_t c){return g?DISPATCH(clear,c):-1;}
int os_glide_gpu_clear_depth(os_glide_gpu *g,uint32_t c,float z){return g?DISPATCH(clear_depth,c,z):-1;}
int os_glide_gpu_read(os_glide_gpu *g,void *p,size_t n){return g?DISPATCH(read,p,n):-1;}
int os_glide_gpu_read_buffer(os_glide_gpu *g,unsigned b,void *p,size_t n){return g?DISPATCH(read_buffer,b,p,n):-1;}
int os_glide_gpu_write_buffer(os_glide_gpu *g,unsigned b,const void *p,size_t n){return g?DISPATCH(write_buffer,b,p,n):-1;}
int os_glide_gpu_texture(os_glide_gpu *g,unsigned t,unsigned w,unsigned h,unsigned l,const uint32_t *p,size_t n)
{return g?DISPATCH(texture,t,w,h,l,p,n):-1;}
int os_glide_gpu_draw(os_glide_gpu *g,const os_glide_state *s,const os_glide_vertex *v,unsigned n,int l)
{return g?DISPATCH(draw,s,v,n,l):-1;}
int os_glide_gpu_defer_submit(os_glide_gpu *g,const void *p,size_t n){return g?DISPATCH(defer_submit,p,n):-1;}
#define NOARG(name) int os_glide_gpu_##name(os_glide_gpu *g){return !g?-1:CHOOSE(os_glide_gl_##name(g->context),os_glide_soft_##name(g->context),os_glide_metal_##name(g->context),os_glide_vk_##name(g->context));}
NOARG(swap)
NOARG(defer_begin)
NOARG(defer_cancel)
void os_glide_gpu_close(os_glide_gpu *g)
{
    if(!g)return;
    CHOOSE(os_glide_gl_close(g->context),os_glide_soft_close(g->context),os_glide_metal_close(g->context),os_glide_vk_close(g->context));
    free(g);
}
