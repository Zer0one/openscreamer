/* Adapted from POD native port, MIT; see third_party/pod_glide/LICENSE. */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* Native values only: no guest pointers, windows, HLE handles or Metal types. */
typedef struct os_glide_gpu os_glide_gpu;
#include "common/glide/glide_state_layout.h"
typedef struct { uint32_t p[GS_PARAMETER_COUNT]; float f[GS_FLOAT_COUNT]; } os_glide_state;
typedef struct {
 unsigned width,height,format; /* Glide P8=5, RGB565=10, ARGB4444=12 */
 int glow;uint32_t key;
} os_glide_texture_info;
/* Screen coordinates; iterated colors; projective TMU coordinates. All
 * attributes interpolate in screen space before division in the fragment. */
typedef struct { float x,y,ooz,oow,r,g,b,a,sow,tow,q,pad; } os_glide_vertex;
/* One caller serializes operations on a context. No frontend/window ownership.
 * Successful draw/upload calls copy caller data; it can be reused immediately.
 * Read/write/swap synchronize pending draws. Backend errors return -1; close
 * remains valid after an error. NULL open reports a bounded diagnostic string.
 * Buffer 0 is front, 1 is back; clear/draw target back. Pixels are packed BGRA8.
 * Texture slots are zero-based on upload, one-based in GS_TEXTURE (zero means
 * no texture). Mip levels are tightly concatenated BGRA from largest to smallest.
 * f[0..3] is constant RGBA, f[4..5] is the normalized texture-coordinate scale;
 * fog mode 2 is the generic linear approximation. Mode 3 uses the original
 * 64-byte table in f[8..71] and reciprocal-W lookup/interpolation.
 */
#include "common/glide/gpu_backend.h"
os_glide_gpu *os_glide_gpu_open_backend(int backend,unsigned width,unsigned height,char *error,size_t capacity);
os_glide_gpu *os_glide_gpu_open(unsigned width,unsigned height,char *error,size_t capacity);
int os_glide_gpu_clear(os_glide_gpu *gpu,uint32_t argb);
int os_glide_gpu_clear_depth(os_glide_gpu *gpu,uint32_t argb,float depth);
int os_glide_gpu_read(os_glide_gpu *gpu,void *bgra,size_t capacity);
int os_glide_gpu_read_buffer(os_glide_gpu *gpu,unsigned buffer,void *bgra,size_t capacity);
int os_glide_gpu_write_buffer(os_glide_gpu *gpu,unsigned buffer,const void *bgra,size_t capacity);
int os_glide_gpu_swap(os_glide_gpu *gpu);
int os_glide_gpu_texture(os_glide_gpu *gpu,unsigned slot,unsigned width,unsigned height,
                         unsigned levels,const uint32_t *bgra,size_t bytes);
int os_glide_gpu_draw(os_glide_gpu *gpu,const os_glide_state *state,
                      const os_glide_vertex *vertices,unsigned count,int lines);
/* Capture draws before the common CPU background is available. Capture copies
 * vertices/state and retains each bound texture version. Texture uploads stay
 * legal; color read/write/clear/swap reject an open capture. Submit seeds the
 * back buffer, clears depth and executes the draws in order. Bad submit inputs
 * leave capture open; cancel/close discard it. Native values only. */
int os_glide_gpu_defer_begin(os_glide_gpu *gpu);
int os_glide_gpu_defer_submit(os_glide_gpu *gpu,const void *bgra,size_t bytes);
int os_glide_gpu_defer_cancel(os_glide_gpu *gpu);
void os_glide_gpu_close(os_glide_gpu *gpu);
