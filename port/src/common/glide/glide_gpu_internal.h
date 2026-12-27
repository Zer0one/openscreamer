#pragma once
#include "common/glide/glide_gpu.h"
typedef struct os_glide_metal os_glide_metal;
os_glide_metal *os_glide_metal_open(unsigned width,unsigned height,char *error,size_t capacity);
int os_glide_metal_clear(os_glide_metal *gpu,uint32_t argb);
int os_glide_metal_clear_depth(os_glide_metal *gpu,uint32_t argb,float depth);
int os_glide_metal_read(os_glide_metal *gpu,void *bgra,size_t capacity);
int os_glide_metal_read_buffer(os_glide_metal *gpu,unsigned buffer,void *bgra,size_t capacity);
int os_glide_metal_write_buffer(os_glide_metal *gpu,unsigned buffer,const void *bgra,size_t capacity);
int os_glide_metal_swap(os_glide_metal *gpu);
int os_glide_metal_texture(os_glide_metal *gpu,unsigned slot,unsigned width,unsigned height,
                         unsigned levels,const uint32_t *bgra,size_t bytes);
int os_glide_metal_draw(os_glide_metal *gpu,const os_glide_state *state,
                      const os_glide_vertex *vertices,unsigned count,int lines);
int os_glide_metal_defer_begin(os_glide_metal *gpu);
int os_glide_metal_defer_submit(os_glide_metal *gpu,const void *bgra,size_t bytes);
int os_glide_metal_defer_cancel(os_glide_metal *gpu);
void os_glide_metal_close(os_glide_metal *gpu);
typedef struct os_glide_gl os_glide_gl;
os_glide_gl *os_glide_gl_open(unsigned width,unsigned height,char *error,size_t capacity);
int os_glide_gl_clear(os_glide_gl *gpu,uint32_t argb);
int os_glide_gl_clear_depth(os_glide_gl *gpu,uint32_t argb,float depth);
int os_glide_gl_read(os_glide_gl *gpu,void *bgra,size_t capacity);
int os_glide_gl_read_buffer(os_glide_gl *gpu,unsigned buffer,void *bgra,size_t capacity);
int os_glide_gl_write_buffer(os_glide_gl *gpu,unsigned buffer,const void *bgra,size_t capacity);
int os_glide_gl_swap(os_glide_gl *gpu);
int os_glide_gl_texture(os_glide_gl *gpu,unsigned slot,unsigned width,unsigned height,
                         unsigned levels,const uint32_t *bgra,size_t bytes);
int os_glide_gl_draw(os_glide_gl *gpu,const os_glide_state *state,
                      const os_glide_vertex *vertices,unsigned count,int lines);
int os_glide_gl_defer_begin(os_glide_gl *gpu);
int os_glide_gl_defer_submit(os_glide_gl *gpu,const void *bgra,size_t bytes);
int os_glide_gl_defer_cancel(os_glide_gl *gpu);
void os_glide_gl_close(os_glide_gl *gpu);
typedef struct os_glide_vk os_glide_vk;
os_glide_vk *os_glide_vk_open(unsigned width,unsigned height,char *error,size_t capacity);
int os_glide_vk_clear(os_glide_vk *gpu,uint32_t argb);
int os_glide_vk_clear_depth(os_glide_vk *gpu,uint32_t argb,float depth);
int os_glide_vk_read(os_glide_vk *gpu,void *bgra,size_t capacity);
int os_glide_vk_read_buffer(os_glide_vk *gpu,unsigned buffer,void *bgra,size_t capacity);
int os_glide_vk_write_buffer(os_glide_vk *gpu,unsigned buffer,const void *bgra,size_t capacity);
int os_glide_vk_swap(os_glide_vk *gpu);
int os_glide_vk_texture(os_glide_vk *gpu,unsigned slot,unsigned width,unsigned height,
                         unsigned levels,const uint32_t *bgra,size_t bytes);
int os_glide_vk_draw(os_glide_vk *gpu,const os_glide_state *state,
                      const os_glide_vertex *vertices,unsigned count,int lines);
int os_glide_vk_defer_begin(os_glide_vk *gpu);
int os_glide_vk_defer_submit(os_glide_vk *gpu,const void *bgra,size_t bytes);
int os_glide_vk_defer_cancel(os_glide_vk *gpu);
void os_glide_vk_close(os_glide_vk *gpu);
typedef struct os_glide_soft os_glide_soft;
os_glide_soft *os_glide_soft_open(unsigned width,unsigned height,char *error,size_t capacity);
int os_glide_soft_clear(os_glide_soft *card,uint32_t argb);
int os_glide_soft_clear_depth(os_glide_soft *card,uint32_t argb,float depth);
int os_glide_soft_read(os_glide_soft *card,void *bgra,size_t capacity);
int os_glide_soft_read_buffer(os_glide_soft *card,unsigned buffer,void *bgra,size_t capacity);
int os_glide_soft_write_buffer(os_glide_soft *card,unsigned buffer,const void *bgra,size_t capacity);
int os_glide_soft_swap(os_glide_soft *card);
int os_glide_soft_texture(os_glide_soft *card,unsigned slot,unsigned width,unsigned height,
                         unsigned levels,const uint32_t *bgra,size_t bytes);
int os_glide_soft_draw(os_glide_soft *card,const os_glide_state *state,
                      const os_glide_vertex *vertices,unsigned count,int lines);
int os_glide_soft_defer_begin(os_glide_soft *card);
int os_glide_soft_defer_submit(os_glide_soft *card,const void *bgra,size_t bytes);
int os_glide_soft_defer_cancel(os_glide_soft *card);
void os_glide_soft_close(os_glide_soft *card);
